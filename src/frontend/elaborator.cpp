/**
 * @file elaborator.cpp
 * @brief Elaborator 实现 — slang AST → xsim Prim 子图
 */
#include "frontend/elaborator.h"
#include "logger.h"
#include "netlist/module.h"
#include "prim/prim_arithmetic.h"
#include "prim/prim_bitwrite.h"
#include "prim/prim_compare.h"
#include "prim/prim_convert.h"
#include "prim/prim_display.h"
#include "prim/prim_fileio.h"
#include "prim/prim_logic.h"
#include "prim/prim_memory.h"
#include "prim/prim_mux.h"
#include "prim/prim_sequential.h"
#include "prim/prim_shift.h"
#include "prim/prim_time.h"
#include "value/logic.h"

// slang headers
#include <fstream>
#include <slang/ast/Compilation.h>
#include <slang/ast/Expression.h>
#include <slang/ast/Scope.h>
#include <slang/ast/Statement.h>
#include <slang/ast/Symbol.h>
#include <slang/ast/TimingControl.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/ConversionExpression.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/MiscExpressions.h>
#include <slang/ast/expressions/Operator.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/MemberSymbols.h>
#include <slang/ast/symbols/ParameterSymbols.h>
#include <slang/ast/symbols/PortSymbols.h>
#include <slang/ast/symbols/SpecifySymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/AllTypes.h>
#include <slang/ast/types/NetType.h>
#include <slang/text/SourceManager.h>

using namespace slang;

namespace xsim {

// ============================================================================
// 工具函数
// ============================================================================

/// @brief 从常量 expression 中提取整数值，递归穿透 Conversion
/// slang TimeScale → fs 转换因子 (SV #N 中的 1 个单位 = 多少 fs)
static u64 timescale_to_fs(const slang::TimeScale *ts)
{
    if (!ts)
        return 1; // 无 timescale: 1 单位 = 1 fs
    // 基础单位 → fs
    u64 unit_fs = 1;
    switch (ts->base.unit)
    {
    case slang::TimeUnit::Seconds:
        unit_fs = 1'000'000'000'000'000ull;
        break;
    case slang::TimeUnit::Milliseconds:
        unit_fs = 1'000'000'000'000ull;
        break;
    case slang::TimeUnit::Microseconds:
        unit_fs = 1'000'000'000ull;
        break;
    case slang::TimeUnit::Nanoseconds:
        unit_fs = 1'000'000ull;
        break;
    case slang::TimeUnit::Picoseconds:
        unit_fs = 1'000ull;
        break;
    case slang::TimeUnit::Femtoseconds:
        unit_fs = 1;
        break;
    }
    u64 mag = 1;
    switch (ts->base.magnitude)
    {
    case slang::TimeScaleMagnitude::One:
        mag = 1;
        break;
    case slang::TimeScaleMagnitude::Ten:
        mag = 10;
        break;
    case slang::TimeScaleMagnitude::Hundred:
        mag = 100;
        break;
    }
    return unit_fs * mag;
}

static i64 extract_int(const ast::Expression *e)
{
    if (!e)
        return 0;
    if (e->kind == ast::ExpressionKind::IntegerLiteral)
        return static_cast<i64>(*e->as<ast::IntegerLiteral>().getValue().getRawPtr());
    if (e->kind == ast::ExpressionKind::Conversion)
        return extract_int(&e->as<ast::ConversionExpression>().operand());
    // 处理 i = i + N / i = i - N 模式 (for-loop step)
    if (e->kind == ast::ExpressionKind::BinaryOp)
    {
        auto &bo = e->as<ast::BinaryExpression>();
        i64 l = extract_int(&bo.left());
        i64 r = extract_int(&bo.right());
        if (l == 0 && r != 0)
            return r; // 变量 + N
        if (r == 0 && l != 0)
            return l; // N + 变量
        // 减法: 变量 - N, step = -N
        if (bo.op == ast::BinaryOperator::Subtract)
        {
            if (bo.left().kind == ast::ExpressionKind::NamedValue && r != 0)
                return -r;
        }
    }
    return 0;
}

Time Elaborator::to_fs(const ast::Expression *e) const
{
    i64 raw = extract_int(e);
    if (raw <= 0)
        return 0;
    return static_cast<Time>(raw) * time_scale_fs_;
}

// ============================================================================
// 构造
// ============================================================================

Elaborator::Elaborator(Module &mod, const slang::SourceManager *sm,
                       const ZHashMap<ZString, Module *> *loaded,
                       u64 time_scale_fs)
    : mod_(mod), sm_(sm), loaded_modules_(loaded), time_scale_fs_(time_scale_fs) {}

ZString Elaborator::loc_str(const slang::SourceRange &sr) const
{
    if (!sm_)
        return "<unknown location>";
    auto fname = sm_->getFileName(sr.start());
    auto line = sm_->getLineNumber(sr.start());
    if (fname.empty())
        return "line " + std::to_string(line);
    return ZString(fname) + ":" + std::to_string(line);
}

void Elaborator::unsupported(const slang::SourceRange &sr, const ZString &msg) const
{
    ZLOG_ERROR("{}: unsupported {}", loc_str(sr), msg);
}

// ============================================================================
// elaborate_body — 主入口
// ============================================================================

void Elaborator::elaborate_scope(const ast::Scope &scope)
{
    for (auto &member : scope.members())
    {
        switch (member.kind)
        {
        case ast::SymbolKind::Net:
        case ast::SymbolKind::Variable:
            break; // 信号在 build_signals 中统一处理
        case ast::SymbolKind::ContinuousAssign:
            build_continuous_assign(member.as<ast::ContinuousAssignSymbol>());
            break;
        case ast::SymbolKind::PrimitiveInstance:
            build_gate_instance(member.as<ast::PrimitiveInstanceSymbol>());
            break;
        case ast::SymbolKind::ProceduralBlock:
            build_procedural(member.as<ast::ProceduralBlockSymbol>());
            break;
        case ast::SymbolKind::Instance: {
            auto &inst = member.as<ast::InstanceSymbol>();
            if (inst.isInterface())
                build_interface_instance(inst);
            else
                build_submodule_instance(inst);
            break;
        }
        case ast::SymbolKind::GenerateBlock:
            ZLOG_RAW("    generate block: {}", member.name);
            elaborate_scope(member.as<ast::GenerateBlockSymbol>());
            break;
        case ast::SymbolKind::GenerateBlockArray:
            ZLOG_RAW("    generate array: {} ({} entries)", member.name,
                     member.as<ast::GenerateBlockArraySymbol>().entries.size());
            for (auto *entry : member.as<ast::GenerateBlockArraySymbol>().entries)
            {
                ZLOG_RAW("      entry: {}", entry->name);
                elaborate_scope(*entry);
            }
            break;
        case ast::SymbolKind::SpecifyBlock:
            build_specify_block(member.as<ast::SpecifyBlockSymbol>());
            break;
        default:
            break;
        }
    }
}

void Elaborator::elaborate_body(const ast::InstanceBodySymbol &body)
{
    ZLOG_RAW("  Elaborating: {}", mod_.name());

    build_signals(body);
    build_ports(body);

    // 遍历 body members + 递归 generate blocks
    elaborate_scope(body);
}

// ============================================================================
// 信号声明: Net / Variable → Node
// ============================================================================

static VarType map_var_type(const ast::Type &type)
{
    if (type.isFloating())
    {
        if (type.getBitWidth() == 64)
            return VarType::kReal;
        return VarType::kShortReal;
    }
    if (type.isSigned())
        return VarType::kLogicSigned;
    return VarType::kLogic;
}

static u32 get_type_width(const ast::Type &type)
{
    return static_cast<u32>(type.getBitWidth());
}

void Elaborator::build_signals(const ast::InstanceBodySymbol &body)
{
    for (auto &member : body.members())
    {
        if (member.kind == ast::SymbolKind::Net)
        {
            auto &net = member.as<ast::NetSymbol>();
            const auto &type = net.getType();
            if (type.kind == ast::SymbolKind::FixedSizeUnpackedArrayType)
            {
                auto &arr = type.as<ast::FixedSizeUnpackedArrayType>();
                u32 word_width = static_cast<u32>(arr.elementType.getBitWidth());
                u32 depth = static_cast<u32>(arr.range.width());
                auto *mem = mod_.create_memory(ZString(net.name), word_width, depth);
                mem_map_[ZString(net.name)] = mem;
                ZLOG_RAW("    memory: {} [{}:{}] x {} bits",
                         net.name, arr.range.upper(), arr.range.lower(), word_width);
            } else
            {
                u32 w = get_type_width(type);
                auto *node = mod_.create_node(ZString(net.name), w, NodeType::kWire,
                                              map_var_type(type));
                // Wire initializer = continuous assignment (e.g. wire x = a + b;)
                if (auto *init = net.getInitializer())
                {
                    Node *src = build_expression(*init);
                    if (src)
                    {
                        auto *buf = mod_.create_prim<PrimBuf>();
                        buf->set_input(0, src);
                        buf->set_output(node);
                    }
                }
            }
        } else if (member.kind == ast::SymbolKind::Variable)
        {
            auto &var = member.as<ast::VariableSymbol>();
            const auto &type = var.getType();
            if (type.kind == ast::SymbolKind::FixedSizeUnpackedArrayType)
            {
                auto &arr = type.as<ast::FixedSizeUnpackedArrayType>();
                u32 word_width = static_cast<u32>(arr.elementType.getBitWidth());
                u32 depth = static_cast<u32>(arr.range.width());
                auto *mem = mod_.create_memory(ZString(var.name), word_width, depth);
                mem_map_[ZString(var.name)] = mem;
                ZLOG_RAW("    memory: {} [{}:{}] x {} bits",
                         var.name, arr.range.upper(), arr.range.lower(), word_width);
            } else
            {
                u32 w = get_type_width(type);
                auto *node = mod_.create_node(ZString(var.name), w, NodeType::kReg,
                                              map_var_type(type));
                // Reg initializer = set initial value (e.g. reg [7:0] x = 42;)
                if (auto *init = var.getInitializer())
                {
                    if (init->kind == ast::ExpressionKind::IntegerLiteral)
                    {
                        SimValue sv(w);
                        sv.set_all(0, 0);
                        auto &lit = init->as<ast::IntegerLiteral>();
                        if (w <= 64)
                        {
                            sv.val = static_cast<u64>(*lit.getValue().getRawPtr()) & ((1ull << w) - 1);
                        }
                        node->value() = sv;
                    }
                }
            }
        }
    }
}

// ============================================================================
// 端口映射
// ============================================================================

void Elaborator::build_ports(const ast::InstanceBodySymbol &body)
{
    for (auto *port_sym : body.getPortList())
    {
        if (!port_sym || port_sym->kind != ast::SymbolKind::Port)
            continue;
        auto &port = port_sym->as<ast::PortSymbol>();

        PortDir dir = PortDir::kInput;
        if (port.direction == ast::ArgumentDirection::Out)
            dir = PortDir::kOutput;
        else if (port.direction == ast::ArgumentDirection::InOut)
            dir = PortDir::kInout;

        auto *internal = mod_.find_node(ZString(port.internalSymbol->name));
        if (internal)
        {
            mod_.add_port(ZString(port.name), internal, dir);
        }
    }
}

// ============================================================================
// 子模块实例化
// ============================================================================

void Elaborator::build_submodule_instance(const ast::InstanceSymbol &inst)
{
    // 获取被实例化的模块名
    ZString def_name(inst.body.getDefinition().name);

    // ---- 检查是否有预编译 checkpoint ----
    if (loaded_modules_)
    {
        auto it = loaded_modules_->find(def_name);
        if (it != loaded_modules_->end())
        {
            ZLOG_RAW("    submodule: {} (loaded from checkpoint)", inst.name);

            auto cloned = it->second->clone();
            Module *sub_ptr = cloned.get();

            // 端口连接 (复用现有逻辑)
            auto conns = inst.getPortConnections();
            for (auto *conn : conns)
            {
                if (!conn)
                    continue;
                auto *expr = conn->getExpression();
                if (!expr)
                    continue;
                Node *parent_node = build_expression(*expr);
                Node *sub_node = sub_ptr->find_node(ZString(conn->port.name));
                if (!parent_node || !sub_node)
                    continue;

                auto *buf = mod_.create_prim<PrimBuf>();
                bool is_output = false;
                if (conn->port.kind == ast::SymbolKind::Port)
                    is_output = (conn->port.as<ast::PortSymbol>().direction ==
                                 ast::ArgumentDirection::Out);
                if (is_output)
                {
                    buf->set_input(0, sub_node);
                    buf->set_output(parent_node);
                } else
                {
                    buf->set_input(0, parent_node);
                    buf->set_output(sub_node);
                }
            }

            mod_.add_submodule(std::move(cloned));
            return;
        }
    }

    // ---- 正常展开 ----
    ZLOG_RAW("    submodule: {}", inst.name);

    // 创建子模块
    auto sub_mod = ZUniquePtr<Module>(new Module(ZString(inst.name)));
    Module *sub_ptr = sub_mod.get();

    // 递归展开子模块体
    Elaborator sub_elab(*sub_ptr, sm_, loaded_modules_);
    sub_elab.elaborate_body(inst.body);

    // 端口连接: 根据方向确定 Buf 方向
    auto conns = inst.getPortConnections();
    for (auto *conn : conns)
    {
        if (!conn)
            continue;
        auto *expr = conn->getExpression();
        if (!expr)
            continue;
        Node *parent_node = build_expression(*expr);
        Node *sub_node = sub_ptr->find_node(ZString(conn->port.name));
        if (!parent_node || !sub_node)
            continue;

        auto *buf = mod_.create_prim<PrimBuf>();
        bool is_output = false;
        if (conn->port.kind == ast::SymbolKind::Port)
            is_output = (conn->port.as<ast::PortSymbol>().direction == ast::ArgumentDirection::Out);
        if (is_output)
        {
            buf->set_input(0, sub_node);
            buf->set_output(parent_node);
        } else
        {
            buf->set_input(0, parent_node);
            buf->set_output(sub_node);
        }
    }

    mod_.add_submodule(std::move(sub_mod));
}

// ============================================================================
// Interface 实例化: bus_if intf(clk)
// ============================================================================

void Elaborator::build_interface_instance(const ast::InstanceSymbol &inst)
{
    ZLOG_RAW("    interface instance: {}", inst.name);

    // 创建 Interface 类型 (处理 body 中的信号)
    auto *iface = mod_.create_interface(ZString(inst.name));

    // 遍历 interface body 收集信号
    for (auto &member : inst.body.members())
    {
        if (member.kind == ast::SymbolKind::Net)
        {
            auto &net = member.as<ast::NetSymbol>();
            u32 w = get_type_width(net.getType());
            Node *sig = mod_.create_node(ZString(net.name), w, NodeType::kWire);
            iface->add_signal(ZString(net.name), sig);
        } else if (member.kind == ast::SymbolKind::Variable)
        {
            auto &var = member.as<ast::VariableSymbol>();
            u32 w = get_type_width(var.getType());
            Node *sig = mod_.create_node(ZString(var.name), w, NodeType::kReg);
            iface->add_signal(ZString(var.name), sig);
        } else if (member.kind == ast::SymbolKind::Modport)
        {
            auto &mp = member.as<ast::ModportSymbol>();
            Modport m;
            m.name = mp.name;
            for (auto &mp_member : mp.members())
            {
                if (mp_member.kind == ast::SymbolKind::ModportPort)
                {
                    auto &mpp = mp_member.as<ast::ModportPortSymbol>();
                    PortDir dir = PortDir::kInput;
                    if (mpp.direction == ast::ArgumentDirection::Out)
                        dir = PortDir::kOutput;
                    else if (mpp.direction == ast::ArgumentDirection::InOut)
                        dir = PortDir::kInout;
                    m.directions[ZString(mpp.name)] = dir;
                }
            }
            iface->add_modport(ZString(mp.name), std::move(m));
        }
    }

    // 创建 InterfaceInstance
    auto *inst_ptr = mod_.create_interface_instance(ZString(inst.name), iface);

    // 连接 interface 端口 (如 intf.clk ← external_clk_node)
    auto conns = inst.getPortConnections();
    for (auto *conn : conns)
    {
        if (!conn)
            continue;
        auto *expr = conn->getExpression();
        if (!expr)
            continue;
        Node *ext_node = build_expression(*expr);
        if (ext_node)
        {
            inst_ptr->connect(ZString(conn->port.name), ext_node);
            ZLOG_RAW("      {} . {} ← {}", inst.name, conn->port.name, ext_node->name());
        }
    }
}

// ============================================================================
// specify 块路径延迟
// ============================================================================

void Elaborator::build_specify_block(const ast::SpecifyBlockSymbol &spec)
{
    ZLOG_RAW("    specify block");
    for (auto &member : spec.members())
    {
        if (member.kind != ast::SymbolKind::TimingPath)
            continue;
        auto &tp = member.as<ast::TimingPathSymbol>();

        auto delays = tp.getDelays();
        auto outputs = tp.getOutputs();
        if (delays.empty() || outputs.empty())
            continue;

        // 提取延迟值 (取第一个值: uniform delay)
        Time dly_val = 0;
        if (!delays.empty() && delays[0])
        {
            dly_val = to_fs(delays[0]);
        }

        if (dly_val == 0)
            continue;

        // 对每个输出端口: 找到驱动它的 Buf, 设置延迟
        for (auto *out_expr : outputs)
        {
            if (!out_expr || out_expr->kind != ast::ExpressionKind::NamedValue)
                continue;
            ZString out_name(out_expr->as<ast::NamedValueExpression>().symbol.name);
            Node *out_node = mod_.find_node(out_name);
            if (!out_node)
                continue;

            // 找到驱动输出的 Buf
            for (auto *drv : out_node->drivers())
            {
                auto *buf = dynamic_cast<PrimBuf *>(drv);
                if (buf)
                {
                    buf->set_delay(PrimDelay::uniform(dly_val));
                    ZLOG_RAW("      path delay: {} -> {} = {}",
                             tp.getInputs().empty() ? "?" : ZString(tp.getInputs()[0]->as<ast::NamedValueExpression>().symbol.name),
                             out_name, dly_val);
                    break;
                }
            }
        }
    }
}

// ============================================================================
// 连续赋值: assign lhs = rhs
// ============================================================================

void Elaborator::build_continuous_assign(const ast::ContinuousAssignSymbol &ca)
{
    auto &assign_expr = ca.getAssignment();
    if (assign_expr.kind != ast::ExpressionKind::Assignment)
        return;

    auto &assign = assign_expr.as<ast::AssignmentExpression>();
    Node *lhs_node = build_expression(assign.left());
    Node *rhs_node = build_expression(assign.right());

    if (lhs_node && rhs_node)
    {
        auto *buf = mod_.create_prim<PrimBuf>();
        buf->set_input(0, rhs_node);
        buf->set_output(lhs_node);

        // 提取 assign 延迟: assign #5 y = expr 或 assign #(3,5) y = expr
        if (auto *tc = ca.getDelay())
        {
            if (tc->kind == ast::TimingControlKind::Delay)
            {
                auto &dc = tc->as<ast::DelayControl>();
                Time d = to_fs(&dc.expr);
                if (d > 0)
                {
                    buf->set_delay(PrimDelay::uniform(d));
                    ZLOG_RAW("    assign #{}: {} = <expr>", d, lhs_node->name());
                }
            } else if (tc->kind == ast::TimingControlKind::Delay3)
            {
                auto &d3 = tc->as<ast::Delay3Control>();
                PrimDelay pd;
                pd.rise = to_fs(&d3.expr1);
                if (d3.expr2)
                    pd.fall = to_fs(d3.expr2);
                if (d3.expr3)
                    pd.turn_off = to_fs(d3.expr3);
                buf->set_delay(pd);
                ZLOG_RAW("    assign #({},{},{}): {} = <expr>",
                         pd.rise, pd.fall, pd.turn_off, lhs_node->name());
            }
        } else
        {
            ZLOG_RAW("    assign: {} = <expr>", lhs_node->name());
        }
    }
}

// ============================================================================
// 门级原语实例
// ============================================================================

void Elaborator::build_gate_instance(const ast::PrimitiveInstanceSymbol &gate)
{
    auto &ptype = gate.primitiveType;
    ZString gname(gate.name);

    // 门类型名称
    ZString gate_type(ptype.name);

    // 获取端口连接: 输入 first, 输出 last
    auto ports = gate.getPortConnections();
    if (ports.empty())
        return;

    // 最后一个端口是输出
    Node *out_node = nullptr;
    if (ports.back())
    {
        out_node = build_expression(*ports.back());
    }

    if (!out_node)
        return;

    PrimBase *prim = nullptr;

    if (gate_type == "and")
    {
        auto *p = mod_.create_prim<PrimAnd>();
        for (usize i = 0; i + 1 < ports.size(); ++i)
            if (ports[i])
                p->set_input(i, build_expression(*ports[i]));
        p->set_output(out_node);
        prim = p;
    } else if (gate_type == "nand")
    {
        auto *p = mod_.create_prim<PrimNand>();
        for (usize i = 0; i + 1 < ports.size(); ++i)
            if (ports[i])
                p->set_input(i, build_expression(*ports[i]));
        p->set_output(out_node);
        prim = p;
    } else if (gate_type == "or")
    {
        auto *p = mod_.create_prim<PrimOr>();
        for (usize i = 0; i + 1 < ports.size(); ++i)
            if (ports[i])
                p->set_input(i, build_expression(*ports[i]));
        p->set_output(out_node);
        prim = p;
    } else if (gate_type == "nor")
    {
        auto *p = mod_.create_prim<PrimNor>();
        for (usize i = 0; i + 1 < ports.size(); ++i)
            if (ports[i])
                p->set_input(i, build_expression(*ports[i]));
        p->set_output(out_node);
        prim = p;
    } else if (gate_type == "xor")
    {
        auto *p = mod_.create_prim<PrimXor>();
        for (usize i = 0; i + 1 < ports.size(); ++i)
            if (ports[i])
                p->set_input(i, build_expression(*ports[i]));
        p->set_output(out_node);
        prim = p;
    } else if (gate_type == "xnor")
    {
        auto *p = mod_.create_prim<PrimXnor>();
        for (usize i = 0; i + 1 < ports.size(); ++i)
            if (ports[i])
                p->set_input(i, build_expression(*ports[i]));
        p->set_output(out_node);
        prim = p;
    } else if (gate_type == "not")
    {
        auto *p = mod_.create_prim<PrimNot>();
        if (ports.size() >= 2 && ports[0])
            p->set_input(0, build_expression(*ports[0]));
        p->set_output(out_node);
        prim = p;
    } else if (gate_type == "buf")
    {
        auto *p = mod_.create_prim<PrimBuf>();
        if (ports.size() >= 2 && ports[0])
            p->set_input(0, build_expression(*ports[0]));
        p->set_output(out_node);
        prim = p;
    }

    if (prim)
    {
        ZLOG_RAW("    gate {}: {} inputs -> {}", gate_type, ports.size() - 1, out_node->name());
    }
}

// ============================================================================
// 过程块
// ============================================================================

/// 从语句体中提取 (target_node, value_node) 赋值对 (穿透嵌套 if/else/case)
static ZHashMap<Node *, Node *> collect_assigns(const ast::Statement &s, Elaborator &elab)
{
    ZHashMap<Node *, Node *> assigns;
    auto collect = [&](const ast::Statement &st, auto &self) -> void {
        if (st.kind == ast::StatementKind::ExpressionStatement)
        {
            auto &es = st.as<ast::ExpressionStatement>();
            if (es.expr.kind == ast::ExpressionKind::Assignment)
            {
                auto &a = es.expr.as<ast::AssignmentExpression>();
                Node *lhs = elab.build_expression(a.left());
                Node *rhs = elab.build_expression(a.right());
                if (lhs && rhs)
                    assigns[lhs] = rhs;
            }
        } else if (st.kind == ast::StatementKind::Block)
        {
            self(st.as<ast::BlockStatement>().body, self);
        } else if (st.kind == ast::StatementKind::List)
        {
            for (auto *c : st.as<ast::StatementList>().list)
                if (c)
                    self(*c, self);
        } else if (st.kind == ast::StatementKind::Conditional)
        {
            auto &cs = st.as<ast::ConditionalStatement>();
            // 收集所有分支的赋值 (用于嵌套 if/else)
            self(cs.ifTrue, self);
            if (cs.ifFalse)
                self(*cs.ifFalse, self);
        } else if (st.kind == ast::StatementKind::Case)
        {
            auto &cs = st.as<ast::CaseStatement>();
            for (auto &item : cs.items)
                if (item.stmt)
                    self(*item.stmt, self);
            if (cs.defaultCase)
                self(*cs.defaultCase, self);
        }
    };
    collect(s, collect);
    return assigns;
}

/// 递归遍历语句体
static void walk_statement(const ast::Statement &stmt, Elaborator &elab)
{
    switch (stmt.kind)
    {
    case ast::StatementKind::Block:
        walk_statement(stmt.as<ast::BlockStatement>().body, elab);
        break;
    case ast::StatementKind::List:
        for (auto *s : stmt.as<ast::StatementList>().list)
            if (s)
                walk_statement(*s, elab);
        break;
    case ast::StatementKind::VariableDeclaration:
        // for (int i=...) 中的局部变量 — 跳过 (循环已处理)
        break;
    case ast::StatementKind::ExpressionStatement:
        elab.build_expression(stmt.as<ast::ExpressionStatement>().expr);
        break;
    case ast::StatementKind::Timed:
        walk_statement(stmt.as<ast::TimedStatement>().stmt, elab);
        break;
    case ast::StatementKind::Conditional: {
        auto &cs = stmt.as<ast::ConditionalStatement>();
        if (cs.conditions.empty() || !cs.ifFalse)
        {
            // 无 else 或无条件: 直接递归
            elab.build_expression(*cs.conditions[0].expr);
            walk_statement(cs.ifTrue, elab);
            break;
        }
        // if/else: 收集两侧赋值 → 构建 Mux
        auto if_true_as = collect_assigns(cs.ifTrue, elab);
        auto if_false_as = collect_assigns(*cs.ifFalse, elab);
        Node *cond = elab.build_expression(*cs.conditions[0].expr);

        for (auto &[lhs, rhs_true] : if_true_as)
        {
            auto it = if_false_as.find(lhs);
            if (it != if_false_as.end())
            {
                auto *mux = elab.get_module().create_prim<PrimMux>();
                mux->set_input(0, cond);
                mux->set_input(1, rhs_true);
                mux->set_input(2, it->second);
                mux->set_output(lhs);
            }
        }
        break;
    }
    case ast::StatementKind::ForeverLoop: {
        // forever #N clk = ~clk → 自激时钟电路
        auto &fv = stmt.as<ast::ForeverLoopStatement>();
        if (fv.body.kind == ast::StatementKind::Timed)
        {
            auto &ts = fv.body.as<ast::TimedStatement>();
            if (ts.timing.kind == ast::TimingControlKind::Delay &&
                ts.stmt.kind == ast::StatementKind::ExpressionStatement)
            {
                auto &es = ts.stmt.as<ast::ExpressionStatement>();
                if (es.expr.kind == ast::ExpressionKind::Assignment)
                {
                    auto &a = es.expr.as<ast::AssignmentExpression>();
                    Time dly = elab.to_fs(
                        &ts.timing.as<ast::DelayControl>().expr);
                    Node *lhs = elab.build_expression(a.left());
                    Node *rhs = elab.build_expression(a.right());
                    if (lhs && rhs && dly > 0)
                    {
                        auto *buf = elab.get_module().create_prim<PrimBuf>();
                        buf->set_input(0, rhs);
                        buf->set_output(lhs);
                        buf->set_delay(PrimDelay::uniform(dly));
                        ZLOG_RAW("    forever #{} clock: {}", dly, lhs->name());
                        break;
                    }
                }
            }
        }
        ZLOG_RAW("    [warn] unsupported forever pattern (use: forever #N sig = ~sig)");
        break;
    }
    case ast::StatementKind::RepeatLoop: {
        auto &rl = stmt.as<ast::RepeatLoopStatement>();
        i64 count = extract_int(&rl.count);
        ZLOG_RAW("    repeat: {}", count);
        for (i64 i = 0; i < count; ++i)
            walk_statement(rl.body, elab);
        break;
    }
    case ast::StatementKind::ForLoop: {
        auto &fl = stmt.as<ast::ForLoopStatement>();
        i64 start = 0, stop = 0, step = 1;

        if (!fl.initializers.empty() && fl.initializers[0]->kind == ast::ExpressionKind::Assignment)
        {
            start = extract_int(&fl.initializers[0]->as<ast::AssignmentExpression>().right());
        }
        if (fl.stopExpr && fl.stopExpr->kind == ast::ExpressionKind::BinaryOp)
        {
            stop = extract_int(&fl.stopExpr->as<ast::BinaryExpression>().right());
        }
        if (!fl.steps.empty() && fl.steps[0]->kind == ast::ExpressionKind::Assignment)
        {
            step = extract_int(&fl.steps[0]->as<ast::AssignmentExpression>().right());
        }
        ZLOG_RAW("    for: start={} stop={} step={}", start, stop, step);

        Node *ivar = nullptr;
        if (!fl.loopVars.empty())
            ivar = elab.find_or_create_node(*fl.loopVars[0]);
        else if (!fl.initializers.empty() && fl.initializers[0]->kind == ast::ExpressionKind::Assignment)
            ivar = elab.build_expression(fl.initializers[0]->as<ast::AssignmentExpression>().left());

        for (i64 i = start; i < stop; i += step)
        {
            if (ivar)
            {
                ivar->value().set_all(0, 0);
                ivar->value().val = static_cast<u64>(i);
            }
            walk_statement(fl.body, elab);
        }
        break;
    }
    case ast::StatementKind::Case: {
        auto &cs = stmt.as<ast::CaseStatement>();
        Node *sel = elab.build_expression(cs.expr);

        // 从内到外构建 Mux 链
        // 先处理 default: 收集 default 赋值
        ZHashMap<Node *, Node *> def_assigns;
        if (cs.defaultCase)
            def_assigns = collect_assigns(*cs.defaultCase, elab);

        // 从最后一项到第一项构建 Mux 链
        for (int i = static_cast<int>(cs.items.size()) - 1; i >= 0; --i)
        {
            auto &item = cs.items[i];
            if (!item.stmt || item.expressions.empty())
                continue;
            auto item_as = collect_assigns(*item.stmt, elab);

            // 构建匹配条件
            Node *match_val = elab.build_expression(*item.expressions[0]);
            Node *eq_out = elab.get_module().create_node("__case_eq", 1);

            if (cs.condition != ast::CaseStatementCondition::Normal && match_val)
            {
                // casez/casex: 对 match 中的 Z/X 位做 don't-care masking
                const SimValue &mv = match_val->value();
                SimValue mask_val(mv.width());
                mask_val.set_all(0, 0);
                for (usize wi = 0; wi < mv.num_words(); ++wi)
                {
                    if (cs.condition == ast::CaseStatementCondition::WildcardJustZ)
                        mask_val.word_val_ref(wi) = mv.word_val(wi) | ~mv.word_valX(wi); // non-Z
                    else                                                                 // WildcardXOrZ: casex
                        mask_val.word_val_ref(wi) = ~mv.word_valX(wi);                   // non-X/Z
                }
                auto *mask_node = elab.create_temp_node(mv.width());
                mask_node->update_value(mask_val);

                auto *and_sel = elab.get_module().create_prim<PrimAnd>();
                auto *tmp_sel = elab.create_temp_node(mv.width());
                and_sel->set_input(0, sel);
                and_sel->set_input(1, mask_node);
                and_sel->set_output(tmp_sel);

                auto *and_mat = elab.get_module().create_prim<PrimAnd>();
                auto *tmp_mat = elab.create_temp_node(mv.width());
                and_mat->set_input(0, match_val);
                and_mat->set_input(1, mask_node);
                and_mat->set_output(tmp_mat);

                auto *eq = elab.get_module().create_prim<PrimEq>();
                eq->set_input(0, tmp_sel);
                eq->set_input(1, tmp_mat);
                eq->set_output(eq_out);
            } else
            {
                auto *eq = elab.get_module().create_prim<PrimEq>();
                eq->set_input(0, sel);
                eq->set_input(1, match_val);
                eq->set_output(eq_out);
            }

            for (auto &[lhs, rhs] : item_as)
            {
                auto it = def_assigns.find(lhs);
                Node *false_val = (it != def_assigns.end()) ? it->second : nullptr;
                if (!false_val)
                    continue;

                auto *mux = elab.get_module().create_prim<PrimMux>();
                mux->set_input(0, eq_out);
                mux->set_input(1, rhs);
                mux->set_input(2, false_val);
                mux->set_output(lhs);

                // 当前 Mux 输出成为下一级的 false 值
                def_assigns[lhs] = lhs;
            }
        }
        break;
    }
    default:
        elab.unsupported(stmt.sourceRange,
                         "statement kind=" + std::to_string(static_cast<int>(stmt.kind)));
    }
}

/// 从时序控制中提取 {clk_node, edge, async_rst_node, async_rst_edge}
struct DffTiming {
    Node *clk = nullptr;
    EdgeType clk_edge = EdgeType::kPosedge;
    Node *async_rst = nullptr; // 异步复位信号 (nullptr=无)
    EdgeType rst_edge = EdgeType::kNegedge;
};

static DffTiming extract_dff_timing(const ast::TimingControl &tc, Elaborator &elab)
{
    DffTiming dt;
    if (tc.kind == ast::TimingControlKind::SignalEvent)
    {
        auto &sec = tc.as<ast::SignalEventControl>();
        if (sec.expr.kind == ast::ExpressionKind::NamedValue)
            dt.clk = elab.find_or_create_node(
                sec.expr.as<ast::NamedValueExpression>().symbol);
        dt.clk_edge = (sec.edge == ast::EdgeKind::NegEdge) ? EdgeType::kNegedge
                                                           : EdgeType::kPosedge;
    } else if (tc.kind == ast::TimingControlKind::EventList)
    {
        auto &el = tc.as<ast::EventListControl>();
        for (auto *ev : el.events)
        {
            if (!ev || ev->kind != ast::TimingControlKind::SignalEvent)
                continue;
            auto &sec = ev->as<ast::SignalEventControl>();
            Node *n = nullptr;
            if (sec.expr.kind == ast::ExpressionKind::NamedValue)
                n = elab.find_or_create_node(
                    sec.expr.as<ast::NamedValueExpression>().symbol);
            if (!n)
                continue;
            auto e = (sec.edge == ast::EdgeKind::NegEdge) ? EdgeType::kNegedge
                                                          : EdgeType::kPosedge;
            // 第一个事件 → clk, 后续的边沿事件 → async_rst
            if (!dt.clk)
            {
                dt.clk = n;
                dt.clk_edge = e;
            } else if (!dt.async_rst)
            {
                dt.async_rst = n;
                dt.rst_edge = e;
            }
        }
    }
    return dt;
}

/// 在语句体中寻找 if/else 的赋值对 → {reset_body, default_body}
struct IfElseBodies {
    const ast::Statement *if_true = nullptr;  // if 分支体
    const ast::Statement *if_false = nullptr; // else 分支体
};

static IfElseBodies find_if_else(const ast::Statement &s)
{
    IfElseBodies result;
    // 穿透一层 Block/List
    const ast::Statement *inner = &s;
    if (inner->kind == ast::StatementKind::Block)
        inner = &inner->as<ast::BlockStatement>().body;
    if (inner->kind == ast::StatementKind::List)
    {
        auto &list = inner->as<ast::StatementList>().list;
        if (list.size() == 1)
            inner = list[0];
    }
    if (inner->kind != ast::StatementKind::Conditional)
        return result;
    auto &cs = inner->as<ast::ConditionalStatement>();
    if (cs.conditions.empty())
        return result;
    result.if_true = &cs.ifTrue;
    result.if_false = cs.ifFalse;
    return result;
}

static void load_memory_hex(const ZString &path, Memory &mem);

void Elaborator::build_procedural(const ast::ProceduralBlockSymbol &proc)
{
    auto kind = proc.procedureKind;
    ZLOG_RAW("    proc: {}",
             kind == ast::ProceduralBlockKind::AlwaysComb ? "always_comb" : kind == ast::ProceduralBlockKind::AlwaysFF ? "always_ff"
                                                                        : kind == ast::ProceduralBlockKind::Always     ? "always"
                                                                        : kind == ast::ProceduralBlockKind::Initial    ? "initial"
                                                                                                                       : "other");

    auto &body = proc.getBody();

    if (kind == ast::ProceduralBlockKind::Initial)
    {
        // 检测是否含 #N (TimedStatement)
        bool has_delay = false;
        auto check_delay = [&](const ast::Statement &s, auto &self) -> bool {
            if (s.kind == ast::StatementKind::Timed)
                return true;
            if (s.kind == ast::StatementKind::Block)
                return self(s.as<ast::BlockStatement>().body, self);
            if (s.kind == ast::StatementKind::List)
            {
                for (auto *st : s.as<ast::StatementList>().list)
                    if (st && self(*st, self))
                        return true;
            }
            if (s.kind == ast::StatementKind::Conditional)
            {
                auto &cs = s.as<ast::ConditionalStatement>();
                if (self(cs.ifTrue, self))
                    return true;
                if (cs.ifFalse && self(*cs.ifFalse, self))
                    return true;
            }
            return false;
        };
        has_delay = check_delay(body, check_delay);

        if (has_delay)
        {
            // 含 #N: 记录定时更新
            Time offset = 0;
            auto record = [&](const ast::Statement &s, auto &self) -> void {
                if (s.kind == ast::StatementKind::ExpressionStatement)
                {
                    auto &es = s.as<ast::ExpressionStatement>();
                    if (es.expr.kind == ast::ExpressionKind::Assignment)
                    {
                        auto &a = es.expr.as<ast::AssignmentExpression>();

                        // Memory 写: 走 build_expression (创建 PrimAddressWrite)
                        if (a.left().kind == ast::ExpressionKind::ElementSelect)
                        {
                            auto &l_es = a.left().as<ast::ElementSelectExpression>();
                            if (l_es.value().kind == ast::ExpressionKind::NamedValue)
                            {
                                auto &nv = l_es.value().as<ast::NamedValueExpression>();
                                if (mem_map_.count(ZString(nv.symbol.name)))
                                {
                                    build_expression(es.expr);
                                    return;
                                }
                            }
                        }

                        Node *tgt = build_expression(a.left());
                        Node *rhs = build_expression(a.right());
                        if (tgt && rhs)
                        {
                            SimValue sv(tgt->width());
                            sv.set_all(0, 0);
                            if (tgt->width() <= 64)
                            {
                                sv.val = rhs->value().word_val(0) & ((1ull << tgt->width()) - 1);
                            }
                            mod_.initial_events.push_back({offset, tgt, sv});
                        }
                    } else if (es.expr.kind == ast::ExpressionKind::Call)
                    {
                        // $display / $write — 通过 build_expression 创建 PrimDisplay
                        // 对于 Call 表达式, build_expression 会调用 build_display (when=0)
                        // 对于定时 $display: 需要传 offset
                        auto &call = es.expr.as<ast::CallExpression>();
                        if (call.isSystemCall())
                        {
                            auto name = call.getSubroutineName();
                            if (name == "$display")
                                build_display(call, true, offset);
                            else if (name == "$write")
                                build_display(call, false, offset);
                            else if (name == "$dumpon")
                            {
                                if (offset == 0)
                                    mod_.set_dump_enabled(true);
                                else
                                    mod_.add_dump_toggle(offset, true);
                            } else if (name == "$dumpoff")
                            {
                                if (offset == 0)
                                    mod_.set_dump_enabled(false);
                                else
                                    mod_.add_dump_toggle(offset, false);
                            } else
                                build_expression(es.expr);
                        }
                    }
                } else if (s.kind == ast::StatementKind::Block)
                {
                    self(s.as<ast::BlockStatement>().body, self);
                } else if (s.kind == ast::StatementKind::List)
                {
                    for (auto *st : s.as<ast::StatementList>().list)
                        if (st)
                            self(*st, self);
                } else if (s.kind == ast::StatementKind::Timed)
                {
                    auto &ts = s.as<ast::TimedStatement>();
                    if (ts.timing.kind == ast::TimingControlKind::Delay)
                    {
                        auto &dc = ts.timing.as<ast::DelayControl>();
                        offset += to_fs(&dc.expr);
                    }
                    self(ts.stmt, self);
                } else if (s.kind == ast::StatementKind::ForeverLoop)
                {
                    // forever #N: 记录初始值, 然后由反馈电路驱动
                    auto &fv = s.as<ast::ForeverLoopStatement>();
                    if (fv.body.kind == ast::StatementKind::Timed)
                    {
                        auto &ts = fv.body.as<ast::TimedStatement>();
                        if (ts.timing.kind == ast::TimingControlKind::Delay &&
                            ts.stmt.kind == ast::StatementKind::ExpressionStatement)
                        {
                            auto &es = ts.stmt.as<ast::ExpressionStatement>();
                            if (es.expr.kind == ast::ExpressionKind::Assignment)
                            {
                                auto &a = es.expr.as<ast::AssignmentExpression>();
                                Node *lhs = build_expression(a.left());
                                Node *rhs = build_expression(a.right());
                                Time dly = to_fs(
                                    &ts.timing.as<ast::DelayControl>().expr);
                                if (lhs && rhs && dly > 0)
                                {
                                    auto *buf = mod_.create_prim<PrimBuf>();
                                    buf->set_input(0, rhs);
                                    buf->set_output(lhs);
                                    buf->set_delay(PrimDelay::uniform(dly));
                                    ZLOG_RAW("    forever #{} clock: {}", dly, lhs->name());
                                    return;
                                }
                            }
                        }
                    }
                    ZLOG_RAW("    [warn] unsupported forever pattern");
                    return;
                } else if (s.kind == ast::StatementKind::RepeatLoop)
                {
                    auto &rl = s.as<ast::RepeatLoopStatement>();
                    i64 cnt = extract_int(&rl.count);
                    for (i64 i = 0; i < cnt; ++i)
                        self(rl.body, self);
                }
            };
            record(body, record);
            if (mod_.has_finish())
            {
                mod_.initial_events.push_back({offset + 1, nullptr, SimValue()});
            }
            return;
        } else
        {
            // 无 #N: 直接用 Prims (time=0)
            walk_statement(body, *this);
            return;
        }
    }

    // AlwaysFF 或 Always + 边沿敏感 (always @(posedge clk ...))
    // 对于 Always, body 可能是 Timed, 也可能被 Block/List 包了一层
    const ast::Statement *timed_body = &body;
    if (kind == ast::ProceduralBlockKind::Always)
    {
        while (timed_body->kind == ast::StatementKind::Block)
            timed_body = &timed_body->as<ast::BlockStatement>().body;
        if (timed_body->kind == ast::StatementKind::List)
        {
            auto &list = timed_body->as<ast::StatementList>().list;
            if (list.size() == 1)
                timed_body = list[0];
        }
    }
    bool is_edge_always = (kind == ast::ProceduralBlockKind::AlwaysFF) ||
                          (kind == ast::ProceduralBlockKind::Always &&
                           timed_body->kind == ast::StatementKind::Timed);
    if (is_edge_always && timed_body->kind == ast::StatementKind::Timed)
    {
        auto &ts = timed_body->as<ast::TimedStatement>();
        auto dt = extract_dff_timing(ts.timing, *this);

        if (dt.clk)
        {
            // 分析语句体: 是否 if/else 模式
            auto branches = find_if_else(ts.stmt);

            if (branches.if_true && branches.if_false)
            {
                ZLOG_RAW("      DFF with if/else pattern");
            }

            // 为每条赋值创建 DFF (支持穿透 Block/List/if/else)
            // cond_ctx: 当前条件路径的 AND 链 (用于 edge-triggered 系统调用)
            auto build_dff_assign = [&](const ast::Statement &s, auto &self,
                                        Node *cond_ctx = nullptr) -> void {
                if (s.kind == ast::StatementKind::ExpressionStatement)
                {
                    auto &es = s.as<ast::ExpressionStatement>();
                    if (es.expr.kind == ast::ExpressionKind::Assignment)
                    {
                        auto &assign = es.expr.as<ast::AssignmentExpression>();
                        Node *lhs = build_expression(assign.left());
                        Node *rhs = build_expression(assign.right());
                        if (lhs && rhs)
                        {
                            auto *dff = mod_.create_prim<PrimDff>(dt.clk_edge);
                            dff->use_nba = true;
                            dff->set_clk(dt.clk);
                            dff->set_d(rhs);
                            dff->set_output(lhs);
                            if (dt.async_rst)
                                dff->set_rst(dt.async_rst, dt.rst_edge);
                        }
                    } else if (es.expr.kind == ast::ExpressionKind::Call)
                    {
                        // 系统调用 ($finish/$display) 在 edge-triggered 块中
                        auto &call = es.expr.as<ast::CallExpression>();
                        if (call.isSystemCall())
                        {
                            auto name = call.getSubroutineName();
                            if (name == "$finish")
                            {
                                // 创建 DFF 捕获条件 (或常量 1 = 首次 edge 触发)
                                Node *cond = cond_ctx;
                                if (!cond)
                                {
                                    cond = create_temp_node(1);
                                    SimValue sv(1);
                                    sv.set_all(1, 0);
                                    cond->value() = sv;
                                }
                                auto *dff = mod_.create_prim<PrimDff>(dt.clk_edge);
                                Node *trig = create_temp_node(1);
                                dff->set_clk(dt.clk);
                                dff->set_d(cond);
                                dff->set_output(trig);
                                dff->use_nba = true;
                                mod_.add_finish_trigger(trig);
                                ZLOG_RAW("      edge-triggered $finish");
                            } else if (name == "$display" || name == "$write")
                            {
                                // 创建 DFF 门控: 条件边沿触发 display
                                Node *cond = cond_ctx;
                                if (!cond)
                                {
                                    cond = create_temp_node(1);
                                    SimValue sv(1);
                                    sv.set_all(1, 0);
                                    cond->value() = sv;
                                }
                                auto *dff = mod_.create_prim<PrimDff>(dt.clk_edge);
                                Node *trig = create_temp_node(1);
                                dff->set_clk(dt.clk);
                                dff->set_d(cond);
                                dff->set_output(trig);
                                dff->use_nba = true;
                                // 提取 display 参数
                                ZString fmt;
                                ZVector<Node *> arg_nodes;
                                auto mon_args = call.arguments();
                                if (!mon_args.empty() && mon_args[0]->kind == ast::ExpressionKind::StringLiteral)
                                {
                                    fmt = mon_args[0]->as<ast::StringLiteral>().getValue();
                                    for (usize i = 1; i < mon_args.size(); ++i)
                                    {
                                        Node *n = build_expression(*mon_args[i]);
                                        if (n)
                                            arg_nodes.push_back(n);
                                    }
                                }
                                mod_.add_display_trigger(trig, std::move(fmt), std::move(arg_nodes));
                                ZLOG_RAW("      edge-triggered $display");
                            }
                        }
                    }
                } else if (s.kind == ast::StatementKind::Block)
                {
                    self(s.as<ast::BlockStatement>().body, self, cond_ctx);
                } else if (s.kind == ast::StatementKind::List)
                {
                    for (auto *st : s.as<ast::StatementList>().list)
                        if (st)
                            self(*st, self, cond_ctx);
                } else if (s.kind == ast::StatementKind::Conditional)
                {
                    auto &cs2 = s.as<ast::ConditionalStatement>();
                    // 构建分支条件
                    Node *branch_cond = nullptr;
                    if (!cs2.conditions.empty())
                        branch_cond = build_expression(*cs2.conditions[0].expr);
                    // AND 到父条件上下文
                    Node *combined = cond_ctx;
                    if (cond_ctx && branch_cond)
                    {
                        combined = create_temp_node(1);
                        auto *and_prim = mod_.create_prim<PrimAnd>();
                        and_prim->set_input(0, cond_ctx);
                        and_prim->set_input(1, branch_cond);
                        and_prim->set_output(combined);
                    } else if (branch_cond)
                    {
                        combined = branch_cond;
                    }
                    self(cs2.ifTrue, self, combined);
                    if (cs2.ifFalse)
                        self(*cs2.ifFalse, self, cond_ctx);
                } else if (s.kind == ast::StatementKind::Case)
                {
                    // case in edge-triggered block: 每个 item 创建 DFF + MUX 链
                    auto &cs = s.as<ast::CaseStatement>();
                    Node *sel = build_expression(cs.expr);
                    // default: 收集 lhs → DFF_temp 映射
                    ZHashMap<Node *, Node *> def_map;
                    auto create_dff_for_stmt = [&](const ast::Statement &stmt,
                                                   ZHashMap<Node *, Node *> &mapping,
                                                   auto &self_ref) -> void {
                        if (stmt.kind == ast::StatementKind::Block)
                            self_ref(stmt.as<ast::BlockStatement>().body, mapping, self_ref);
                        else if (stmt.kind == ast::StatementKind::List)
                        {
                            for (auto *st : stmt.as<ast::StatementList>().list)
                                if (st)
                                    self_ref(*st, mapping, self_ref);
                        } else if (stmt.kind == ast::StatementKind::ExpressionStatement)
                        {
                            auto &es = stmt.as<ast::ExpressionStatement>();
                            if (es.expr.kind == ast::ExpressionKind::Assignment)
                            {
                                auto &a = es.expr.as<ast::AssignmentExpression>();
                                Node *lhs = build_expression(a.left());
                                Node *rhs = build_expression(a.right());
                                if (lhs && rhs)
                                {
                                    Node *dff_out = create_temp_node(lhs->width());
                                    auto *dff = mod_.create_prim<PrimDff>(dt.clk_edge);
                                    dff->use_nba = true;
                                    dff->set_clk(dt.clk);
                                    dff->set_d(rhs);
                                    dff->set_output(dff_out);
                                    if (dt.async_rst)
                                        dff->set_rst(dt.async_rst, dt.rst_edge);
                                    mapping[lhs] = dff_out;
                                }
                            }
                        }
                    };
                    // Process default
                    if (cs.defaultCase)
                        create_dff_for_stmt(*cs.defaultCase, def_map, create_dff_for_stmt);
                    // Process items in reverse, building MUX chain
                    for (int i = static_cast<int>(cs.items.size()) - 1; i >= 0; --i)
                    {
                        auto &item = cs.items[i];
                        if (!item.stmt || item.expressions.empty())
                            continue;
                        ZHashMap<Node *, Node *> item_map;
                        create_dff_for_stmt(*item.stmt, item_map, create_dff_for_stmt);
                        // Build match condition
                        Node *match_val = build_expression(*item.expressions[0]);
                        Node *eq_out = create_temp_node(1);
                        if (cs.condition != ast::CaseStatementCondition::Normal && match_val)
                        {
                            // casez/casex: masked compare
                            const SimValue &mv = match_val->value();
                            SimValue mask_val(mv.width());
                            mask_val.set_all(0, 0);
                            for (usize wi = 0; wi < mv.num_words(); ++wi)
                            {
                                if (cs.condition == ast::CaseStatementCondition::WildcardJustZ)
                                    mask_val.word_val_ref(wi) = mv.word_val(wi) | ~mv.word_valX(wi);
                                else
                                    mask_val.word_val_ref(wi) = ~mv.word_valX(wi);
                            }
                            auto *mask_node = create_temp_node(mv.width());
                            mask_node->update_value(mask_val);
                            auto *and_sel = mod_.create_prim<PrimAnd>();
                            auto *tmp_sel = create_temp_node(mv.width());
                            and_sel->set_input(0, sel);
                            and_sel->set_input(1, mask_node);
                            and_sel->set_output(tmp_sel);
                            auto *and_mat = mod_.create_prim<PrimAnd>();
                            auto *tmp_mat = create_temp_node(mv.width());
                            and_mat->set_input(0, match_val);
                            and_mat->set_input(1, mask_node);
                            and_mat->set_output(tmp_mat);
                            auto *eq = mod_.create_prim<PrimEq>();
                            eq->set_input(0, tmp_sel);
                            eq->set_input(1, tmp_mat);
                            eq->set_output(eq_out);
                        } else
                        {
                            auto *eq = mod_.create_prim<PrimEq>();
                            eq->set_input(0, sel);
                            eq->set_input(1, match_val);
                            eq->set_output(eq_out);
                        }
                        // MUX: item's DFF out vs default/previous
                        for (auto &[lhs, rhs_dff] : item_map)
                        {
                            auto it = def_map.find(lhs);
                            Node *false_val = (it != def_map.end()) ? it->second : nullptr;
                            if (!false_val)
                                continue;
                            auto *mux = mod_.create_prim<PrimMux>();
                            mux->set_input(0, eq_out);
                            mux->set_input(1, rhs_dff);
                            mux->set_input(2, false_val);
                            mux->set_output(lhs);
                            def_map[lhs] = lhs; // MUX output becomes new "default"
                        }
                    }
                } else if (s.kind == ast::StatementKind::Timed)
                {
                    // always @(posedge clk) #N q <= d → 提取 #N 延迟
                    auto &inner_ts = s.as<ast::TimedStatement>();
                    Time dly = 0;
                    if (inner_ts.timing.kind == ast::TimingControlKind::Delay)
                    {
                        auto &dc = inner_ts.timing.as<ast::DelayControl>();
                        dly = to_fs(&dc.expr);
                    }
                    // 递归处理 Timed 内部的赋值
                    auto build_dff_delayed = [&](const ast::Statement &s2, auto &self2) -> void {
                        if (s2.kind == ast::StatementKind::ExpressionStatement)
                        {
                            auto &es2 = s2.as<ast::ExpressionStatement>();
                            if (es2.expr.kind == ast::ExpressionKind::Assignment)
                            {
                                auto &a2 = es2.expr.as<ast::AssignmentExpression>();
                                Node *lhs = build_expression(a2.left());
                                Node *rhs = build_expression(a2.right());
                                if (lhs && rhs)
                                {
                                    auto *dff = mod_.create_prim<PrimDff>(dt.clk_edge);
                                    dff->use_nba = true;
                                    dff->set_clk(dt.clk);
                                    dff->set_d(rhs);
                                    dff->set_output(lhs);
                                    if (dt.async_rst)
                                        dff->set_rst(dt.async_rst, dt.rst_edge);
                                    if (dly > 0)
                                        dff->set_delay(PrimDelay::uniform(dly));
                                }
                            }
                        }
                    };
                    build_dff_delayed(inner_ts.stmt, build_dff_delayed);
                }
            };
            build_dff_assign(ts.stmt, build_dff_assign);
            return;
        }
    }

    walk_statement(body, *this);
}

// ============================================================================
// 表达式树 → Prim 子图
// ============================================================================

Node *Elaborator::build_expression(const slang::ast::Expression &expr)
{
    switch (expr.kind)
    {
    case ast::ExpressionKind::NamedValue: {
        auto &nv = expr.as<ast::NamedValueExpression>();
        return find_or_create_node(nv.symbol);
    }
    case ast::ExpressionKind::HierarchicalValue: {
        // 层次引用 (如 intf.data) → 尝试 InterfaceInstance 解析
        auto &hv = expr.as<ast::HierarchicalValueExpression>();
        // 尝试通过 InterfaceInstance 解析
        ZString full_name(hv.symbol.name);
        auto dot_pos = full_name.find('.');
        if (dot_pos != ZString::npos)
        {
            ZString iface_name = full_name.substr(0, dot_pos);
            ZString sig_name = full_name.substr(dot_pos + 1);
            auto *inst = mod_.find_interface_instance(iface_name);
            if (inst)
            {
                Node *resolved = inst->resolve(sig_name);
                if (resolved)
                    return resolved;
            }
        }
        // 回退: 当作普通信号
        return find_or_create_node(hv.symbol);
    }
    case ast::ExpressionKind::MemberAccess: {
        // intf.signal → InterfaceInstance 解析
        auto &ma = expr.as<ast::MemberAccessExpression>();
        ZString iface_name;
        if (ma.value().kind == ast::ExpressionKind::NamedValue)
            iface_name = ma.value().as<ast::NamedValueExpression>().symbol.name;
        else if (ma.value().kind == ast::ExpressionKind::HierarchicalValue)
            iface_name = ma.value().as<ast::HierarchicalValueExpression>().symbol.name;

        if (!iface_name.empty())
        {
            ZString sig_name(ma.member.name);
            auto *inst = mod_.find_interface_instance(iface_name);
            if (inst)
            {
                Node *resolved = inst->resolve(sig_name);
                if (resolved)
                    return resolved;
            }
            ZLOG_RAW("    [warn] interface member not found: {}.{}", iface_name, sig_name);
        }
        return create_temp_node(expr);
    }
    case ast::ExpressionKind::BinaryOp: {
        auto &bin = expr.as<ast::BinaryExpression>();
        return build_binary(expr, bin.op, bin.left(), bin.right());
    }
    case ast::ExpressionKind::UnaryOp: {
        auto &un = expr.as<ast::UnaryExpression>();
        return build_unary(expr, un.op, un.operand());
    }
    case ast::ExpressionKind::Assignment: {
        auto &assign = expr.as<ast::AssignmentExpression>();

        // Memory 写: mem[addr] = val
        if (assign.left().kind == ast::ExpressionKind::ElementSelect)
        {
            auto &es = assign.left().as<ast::ElementSelectExpression>();
            if (es.value().kind == ast::ExpressionKind::NamedValue)
            {
                auto &nv = es.value().as<ast::NamedValueExpression>();
                auto mit = mem_map_.find(ZString(nv.symbol.name));
                if (mit != mem_map_.end())
                {
                    Node *addr = build_expression(es.selector());
                    Node *wdata = build_expression(assign.right());
                    if (addr && wdata)
                    {
                        build_address_write(addr, wdata, mit->second->words());
                        ZLOG_RAW("    mem write: {}[addr] = <expr>", nv.symbol.name);
                    }
                    return create_temp_node(expr);
                }
            }
        }

        // 检测 LHS 是否是 bit-select: y[i] 或 y[msb:lsb]
        bool is_bit_lhs = false;
        u32 bit_msb = 0, bit_lsb = 0;
        Node *base_node = nullptr;

        if (assign.left().kind == ast::ExpressionKind::ElementSelect)
        {
            auto &es = assign.left().as<ast::ElementSelectExpression>();
            base_node = build_expression(es.value());
            if (es.selector().kind == ast::ExpressionKind::IntegerLiteral)
            {
                u32 idx = static_cast<u32>(*es.selector().as<ast::IntegerLiteral>().getValue().getRawPtr());
                bit_msb = bit_lsb = idx;
                is_bit_lhs = true; // 仅常量索引走 PrimBitWrite 快路径
            }
            // 动态索引: is_bit_lhs=false → 降级到普通赋值 (TODO: read-modify-write 链)
        } else if (assign.left().kind == ast::ExpressionKind::RangeSelect)
        {
            auto &rs = assign.left().as<ast::RangeSelectExpression>();
            base_node = build_expression(rs.value());
            if (rs.left().kind == ast::ExpressionKind::IntegerLiteral &&
                rs.right().kind == ast::ExpressionKind::IntegerLiteral)
            {
                bit_msb = static_cast<u32>(*rs.left().as<ast::IntegerLiteral>().getValue().getRawPtr());
                bit_lsb = static_cast<u32>(*rs.right().as<ast::IntegerLiteral>().getValue().getRawPtr());
                is_bit_lhs = true;
            }
        }

        if (is_bit_lhs && base_node)
        {
            // LHS bit-select → PrimBitWrite 原位替换
            Node *rhs = build_expression(assign.right());
            if (rhs)
            {
                auto *bw = mod_.create_prim<PrimBitWrite>();
                bw->set_range(bit_msb, bit_lsb);
                bw->set_input(0, rhs);     // new bits
                bw->set_output(base_node); // write back
            }
            return base_node;
        }

        // 普通赋值: lhs = rhs → Buf
        Node *lhs = build_expression(assign.left());
        Node *rhs = build_expression(assign.right());
        if (lhs && rhs)
        {
            auto *buf = mod_.create_prim<PrimBuf>();
            buf->set_input(0, rhs);
            buf->set_output(lhs);
        }
        return lhs;
    }
    case ast::ExpressionKind::Call: {
        auto &call = expr.as<ast::CallExpression>();
        if (call.isSystemCall())
        {
            auto name = call.getSubroutineName();
            // 构建所有参数表达式
            for (auto *arg : call.arguments())
                if (arg)
                    build_expression(*arg);
            if (name == "$finish" || name == "$stop")
            {
                ZLOG_RAW("    $finish");
                mod_.set_finish();
            } else if (name == "$display" || name == "$write")
            {
                build_display(call, name == "$display");
            } else if (name == "$monitor")
            {
                auto mon_args = call.arguments();
                if (!mon_args.empty() && mon_args[0]->kind == ast::ExpressionKind::StringLiteral)
                {
                    ZString fmt(mon_args[0]->as<ast::StringLiteral>().getValue());
                    ZVector<Node *> arg_nodes;
                    for (usize i = 1; i < mon_args.size(); ++i)
                    {
                        Node *n = build_expression(*mon_args[i]);
                        if (n)
                            arg_nodes.push_back(n);
                    }
                    mod_.add_monitor(std::move(fmt), std::move(arg_nodes));
                    ZLOG_RAW("    $monitor({})", mon_args.size());
                }
            } else if (name == "$strobe")
            {
                auto s_args = call.arguments();
                if (!s_args.empty() && s_args[0]->kind == ast::ExpressionKind::StringLiteral)
                {
                    ZString fmt(s_args[0]->as<ast::StringLiteral>().getValue());
                    ZVector<Node *> arg_nodes;
                    for (usize i = 1; i < s_args.size(); ++i)
                    {
                        Node *n = build_expression(*s_args[i]);
                        if (n)
                            arg_nodes.push_back(n);
                    }
                    mod_.add_strobe(std::move(fmt), std::move(arg_nodes));
                    ZLOG_RAW("    $strobe({})", s_args.size());
                }
            } else if (name == "$time")
            {
                // $time: 创建 PrimTime, 注册到 time_prims 以便按时步更新
                auto *pt = mod_.create_prim<PrimTime>();
                auto *out = create_temp_node(64);
                pt->set_output(out);
                mod_.add_time_prim(pt);
                return out;
            } else if (name == "$random")
            {
                auto *pr = mod_.create_prim<PrimRandom>();
                auto *out = create_temp_node(32);
                pr->set_output(out);
                return out;
            } else if (name == "$fopen")
            {
                auto *fo = mod_.create_prim<PrimFopen>();
                auto fo_args = call.arguments();
                if (!fo_args.empty() && fo_args[0]->kind == ast::ExpressionKind::StringLiteral)
                {
                    fo->set_filename(ZString(fo_args[0]->as<ast::StringLiteral>().getValue()));
                }
                auto *out = create_temp_node(32);
                fo->set_output(out);
                return out;
            } else if (name == "$fclose")
            {
                auto *fc = mod_.create_prim<PrimFclose>();
                auto fc_args = call.arguments();
                if (!fc_args.empty())
                {
                    Node *n = build_expression(*fc_args[0]);
                    if (n)
                        fc->set_input(0, n);
                }
                auto *out = create_temp_node(1);
                fc->set_output(out);
                return out;
            } else if (name == "$fdisplay" || name == "$fwrite")
            {
                auto *fd = mod_.create_prim<PrimFdisplay>();
                auto fd_args = call.arguments();
                if (fd_args.size() >= 2)
                {
                    // args[0] = fd, args[1] = format, args[2+] = display args
                    Node *fd_node = build_expression(*fd_args[0]);
                    if (fd_node)
                        fd->set_input(0, fd_node);
                    if (fd_args[1]->kind == ast::ExpressionKind::StringLiteral)
                    {
                        fd->set_format(ZString(fd_args[1]->as<ast::StringLiteral>().getValue()));
                        for (usize i = 2; i < fd_args.size(); ++i)
                        {
                            Node *n = build_expression(*fd_args[i]);
                            if (n)
                                fd->set_input(i - 1, n);
                        }
                    }
                }
                auto *out = create_temp_node(1);
                fd->set_output(out);
                return out;
            } else if (name == "$dumpvars")
            {
                auto dv_args = call.arguments();
                int level = 0;
                ZString scope;
                if (!dv_args.empty() && dv_args[0]->kind == ast::ExpressionKind::IntegerLiteral)
                    level = static_cast<int>(*dv_args[0]->as<ast::IntegerLiteral>().getValue().getRawPtr());
                if (dv_args.size() >= 2 && dv_args[1])
                {
                    if (dv_args[1]->kind == ast::ExpressionKind::NamedValue)
                        scope = dv_args[1]->as<ast::NamedValueExpression>().symbol.name;
                    else if (dv_args[1]->kind == ast::ExpressionKind::HierarchicalValue)
                        scope = dv_args[1]->as<ast::HierarchicalValueExpression>().symbol.name;
                }
                mod_.add_dumpvars(level, scope);
                ZLOG_RAW("    $dumpvars({}, {})", level, scope.empty() ? "this" : scope);
            } else if (name == "$dumpon")
            {
                mod_.set_dump_enabled(true);
                ZLOG_RAW("    $dumpon");
            } else if (name == "$dumpoff")
            {
                mod_.set_dump_enabled(false);
                ZLOG_RAW("    $dumpoff");
            } else if (name == "$readmemh" || name == "$readmemb")
            {
                // $readmemh("file.hex", mem) — 初始化内存
                auto args = call.arguments();
                if (args.size() >= 2 && args[1]->kind == ast::ExpressionKind::NamedValue)
                {
                    ZString mem_name(args[1]->as<ast::NamedValueExpression>().symbol.name);
                    ZLOG_RAW("    $readmemh: {}", mem_name);
                    // 在 Module 中查找 Memory
                    for (auto &m : mod_.memories())
                    {
                        if (m->name() == mem_name)
                        {
                            // 从文件加载初始值
                            if (args[0]->kind == ast::ExpressionKind::StringLiteral)
                            {
                                ZString file = ZString(args[0]->as<ast::StringLiteral>().getValue());
                                load_memory_hex(file, *m);
                            }
                            break;
                        }
                    }
                }
            }
        }
        return create_temp_node(expr);
    }
    case ast::ExpressionKind::EmptyArgument:
        // 未连接的端口 — 返回阻抗节点 (Z)
        return create_temp_node(expr);
    case ast::ExpressionKind::StringLiteral:
    case ast::ExpressionKind::RealLiteral:
        return create_temp_node(expr);
    case ast::ExpressionKind::Conversion:
        // 类型转换: 穿透到 operand
        return build_expression(expr.as<ast::ConversionExpression>().operand());
    case ast::ExpressionKind::IntegerLiteral: {
        auto &lit = expr.as<ast::IntegerLiteral>();
        u32 w = get_type_width(*expr.type);
        auto *n = create_temp_node(expr);
        n->value().set_all(0, 0);
        if (w <= 64)
        {
            auto sv = lit.getValue();
            n->value().val = *sv.getRawPtr();
        }
        return n;
    }
    case ast::ExpressionKind::ConditionalOp: {
        // cond ? a : b → PrimMux(cond, a, b)
        auto &cond = expr.as<ast::ConditionalExpression>();
        if (cond.conditions.empty())
            return create_temp_node(expr);
        Node *c = build_expression(*cond.conditions[0].expr);
        Node *a = build_expression(cond.left());
        Node *b = build_expression(cond.right());
        Node *out = create_temp_node(expr);
        auto *mux = mod_.create_prim<PrimMux>();
        mux->set_input(0, c);
        mux->set_input(1, a);
        mux->set_input(2, b);
        mux->set_output(out);
        return out;
    }
    case ast::ExpressionKind::Concatenation: {
        // {a, b, c} → PrimBitWrite 链: 在 base 上逐段写入
        // base 初始化为 0，从左往右将各 operand 写入对应 bit 范围
        auto &cat = expr.as<ast::ConcatenationExpression>();
        auto ops = cat.operands();
        if (ops.empty())
            return create_temp_node(expr);
        // 计算总宽度
        u32 total_w = 0;
        for (auto *op : ops)
        {
            if (op->type)
                total_w += get_type_width(*op->type);
        }
        if (total_w == 0)
            total_w = 1;
        // 创建 base 节点并初始化为 0
        auto *base = create_temp_node(total_w);
        SimValue sv0(total_w);
        sv0.set_all(0, 0);
        base->value() = sv0;
        // 从左往右逐段 PrimBitWrite
        u32 offset = total_w;
        for (auto *op : ops)
        {
            Node *seg = build_expression(*op);
            u32 seg_w = seg ? seg->width() : 0;
            if (seg && seg_w > 0)
            {
                offset -= seg_w;
                auto *bw = mod_.create_prim<PrimBitWrite>();
                bw->set_range(offset + seg_w - 1, offset);
                bw->set_input(0, seg);
                bw->set_output(base);
            }
        }
        // 最终输出通过 Buf 连接 (让 Buf 消除可优化)
        auto *out = create_temp_node(expr);
        auto *buf = mod_.create_prim<PrimBuf>();
        buf->set_input(0, base);
        buf->set_output(out);
        return out;
    }
    case ast::ExpressionKind::RangeSelect: {
        // a[msb:lsb] → PrimShr(val, lsb) 运行时移位 + 宽度截断
        auto &rs = expr.as<ast::RangeSelectExpression>();
        Node *val = build_expression(rs.value());
        Node *lsb_node = build_expression(rs.right());
        if (val && lsb_node)
        {
            auto *shr = mod_.create_prim<PrimShr>();
            shr->set_input(0, val);
            shr->set_input(1, lsb_node);
            auto *out = create_temp_node(expr); // width from expression type
            shr->set_output(out);
            return out;
        }
        return create_temp_node(expr);
    }
    case ast::ExpressionKind::ElementSelect: {
        // a[idx] → 单 bit 选择 或 Memory 读
        auto &es = expr.as<ast::ElementSelectExpression>();

        // Memory 读: mem[addr]
        if (es.value().kind == ast::ExpressionKind::NamedValue)
        {
            auto &nv = es.value().as<ast::NamedValueExpression>();
            auto mit = mem_map_.find(ZString(nv.symbol.name));
            if (mit != mem_map_.end())
            {
                Node *addr = build_expression(es.selector());
                if (addr)
                    return build_address_read(addr, mit->second->words());
            }
        }

        Node *val = build_expression(es.value());

        // 单 bit 动态索引: PrimShr(val, idx) → 1-bit 输出
        Node *idx_node = build_expression(es.selector());
        if (val && idx_node)
        {
            auto *shr = mod_.create_prim<PrimShr>();
            shr->set_input(0, val);
            shr->set_input(1, idx_node);
            auto *out = create_temp_node(expr); // width=1 from expression type
            shr->set_output(out);
            return out;
        }
        return create_temp_node(expr);
    }
    case ast::ExpressionKind::Replication: {
        // {N{expr}} → 重复拼接
        auto &rep = expr.as<ast::ReplicationExpression>();
        u32 count = 1;
        if (rep.count().kind == ast::ExpressionKind::IntegerLiteral)
        {
            count = static_cast<u32>(*rep.count().as<ast::IntegerLiteral>().getValue().getRawPtr());
        }
        Node *inner = build_expression(rep.concat());
        if (!inner)
            return create_temp_node(expr);
        SimValue result = inner->value();
        for (u32 i = 1; i < count; ++i)
            result = concat(inner->value(), result);
        auto *out = create_temp_node(expr);
        out->update_value(result);
        return out;
    }
    default:
        unsupported(expr.sourceRange,
                    "expression kind=" + std::to_string(static_cast<int>(expr.kind)));
    }
}

// ============================================================================
// 二元表达式映射
// ============================================================================

Node *Elaborator::build_binary(const ast::Expression &expr,
                               ast::BinaryOperator op,
                               const ast::Expression &lhs,
                               const ast::Expression &rhs)
{
    Node *a = build_expression(lhs);
    Node *b = build_expression(rhs);
    if (!a || !b)
        return nullptr;

    Node *out = create_temp_node(expr);
    PrimBase *prim = nullptr;

    using ast::BinaryOperator;
    switch (op)
    {
    case BinaryOperator::Add:
        prim = mod_.create_prim<PrimAdd>();
        break;
    case BinaryOperator::Subtract:
        prim = mod_.create_prim<PrimSub>();
        break;
    case BinaryOperator::Multiply:
        prim = mod_.create_prim<PrimMul>();
        break;
    case BinaryOperator::Divide:
        prim = mod_.create_prim<PrimDiv>();
        break;
    case BinaryOperator::Mod:
        prim = mod_.create_prim<PrimMod>();
        break;
    case BinaryOperator::BinaryAnd:
        prim = mod_.create_prim<PrimAnd>();
        break;
    case BinaryOperator::BinaryOr:
        prim = mod_.create_prim<PrimOr>();
        break;
    case BinaryOperator::BinaryXor:
        prim = mod_.create_prim<PrimXor>();
        break;
    case BinaryOperator::BinaryXnor:
        prim = mod_.create_prim<PrimXnor>();
        break;
    case BinaryOperator::Equality:
        prim = mod_.create_prim<PrimEq>();
        break;
    case BinaryOperator::Inequality:
        prim = mod_.create_prim<PrimNeq>();
        break;
    case BinaryOperator::CaseEquality:
        prim = mod_.create_prim<PrimCaseEq>();
        break;
    case BinaryOperator::CaseInequality:
        prim = mod_.create_prim<PrimCaseNeq>();
        break;
    case BinaryOperator::LessThan:
        prim = mod_.create_prim<PrimLt>();
        break;
    case BinaryOperator::GreaterThan:
        prim = mod_.create_prim<PrimGt>();
        break;
    case BinaryOperator::LessThanEqual:
        prim = mod_.create_prim<PrimLte>();
        break;
    case BinaryOperator::GreaterThanEqual:
        prim = mod_.create_prim<PrimGte>();
        break;
    case BinaryOperator::LogicalAnd:
        prim = mod_.create_prim<PrimLogicalAnd>();
        break;
    case BinaryOperator::LogicalOr:
        prim = mod_.create_prim<PrimLogicalOr>();
        break;
    case BinaryOperator::LogicalShiftLeft:
        prim = mod_.create_prim<PrimShl>();
        break;
    case BinaryOperator::LogicalShiftRight:
        prim = mod_.create_prim<PrimShr>();
        break;
    case BinaryOperator::ArithmeticShiftLeft:
        prim = mod_.create_prim<PrimShl>();
        break;
    case BinaryOperator::ArithmeticShiftRight:
        prim = mod_.create_prim<PrimAshr>();
        break;
    default:
        unsupported(expr.sourceRange,
                    "binary operator code=" + std::to_string(static_cast<int>(op)));
    }

    if (prim)
    {
        prim->set_input(0, a);
        prim->set_input(1, b);
        prim->set_output(out);
    }
    return out;
}

// ============================================================================
// 一元表达式映射
// ============================================================================

Node *Elaborator::build_unary(const ast::Expression &expr,
                              ast::UnaryOperator op,
                              const ast::Expression &operand)
{
    Node *a = build_expression(operand);
    if (!a)
        return nullptr;

    Node *out = create_temp_node(expr);
    PrimBase *prim = nullptr;

    using ast::UnaryOperator;
    switch (op)
    {
    case UnaryOperator::BitwiseNot:
        prim = mod_.create_prim<PrimNot>();
        break;
    case UnaryOperator::BitwiseAnd:
        prim = mod_.create_prim<PrimAndReduce>();
        break;
    case UnaryOperator::BitwiseOr:
        prim = mod_.create_prim<PrimOrReduce>();
        break;
    case UnaryOperator::BitwiseXor:
        prim = mod_.create_prim<PrimXorReduce>();
        break;
    case UnaryOperator::BitwiseNand:
        prim = mod_.create_prim<PrimNandReduce>();
        break;
    case UnaryOperator::BitwiseNor:
        prim = mod_.create_prim<PrimNorReduce>();
        break;
    case UnaryOperator::BitwiseXnor:
        prim = mod_.create_prim<PrimXnorReduce>();
        break;
    case UnaryOperator::Plus:
        prim = mod_.create_prim<PrimBuf>();
        break; // +a ≡ a
    case UnaryOperator::Minus:
        prim = mod_.create_prim<PrimNegate>();
        break;
    case UnaryOperator::LogicalNot:
        prim = mod_.create_prim<PrimLogicalNot>();
        break;
    default:
        unsupported(expr.sourceRange,
                    "unary operator code=" + std::to_string(static_cast<int>(op)));
    }

    if (prim)
    {
        if (prim)
        {
            prim->set_input(0, a);
            prim->set_output(out);
        }
    }
    return out;
}

// ============================================================================
// 节点查找/创建
// ============================================================================

Node *Elaborator::find_or_create_node(const ast::Symbol &sym)
{
    // Memory (unpacked array) → 无单 Node，返回 nullptr
    auto mit = mem_map_.find(ZString(sym.name));
    if (mit != mem_map_.end())
        return nullptr;

    // 在模块中查找对应信号
    Node *n = mod_.find_node(ZString(sym.name));
    if (n)
        return n;

    // 如果没找到（如隐式 wire），创建
    NodeType nt = NodeType::kWire;
    VarType vt = VarType::kLogic;
    u32 w = 1;

    if (sym.kind == ast::SymbolKind::Variable)
    {
        auto &var = sym.as<ast::VariableSymbol>();
        nt = NodeType::kReg;
        vt = map_var_type(var.getType());
        w = get_type_width(var.getType());
    } else if (sym.kind == ast::SymbolKind::Net)
    {
        vt = map_var_type(sym.as<ast::NetSymbol>().getType());
        w = get_type_width(sym.as<ast::NetSymbol>().getType());
    }

    return mod_.create_node(ZString(sym.name), w, nt, vt);
}

Node *Elaborator::create_temp_node(const ast::Expression &expr)
{
    u32 w = 1;
    if (expr.type)
        w = get_type_width(*expr.type);
    // 使用唯一名称
    static int tmp_cnt = 0;
    ZString name = "__tmp" + std::to_string(++tmp_cnt);
    return mod_.create_node(std::move(name), w, NodeType::kWire, VarType::kLogic);
}

// ============================================================================
// $readmemh 文件解析
// ============================================================================

static void load_memory_hex(const ZString &path, Memory &mem)
{
    std::ifstream file(path);
    if (!file.is_open())
    {
        ZLOG_RAW("    [warn] cannot open {}", path);
        return;
    }
    ZString line;
    usize idx = 0;
    while (std::getline(file, line))
    {
        // 跳过空白和注释
        while (!line.empty() && (line[0] == ' ' || line[0] == '\t'))
            line.erase(0, 1);
        if (line.empty() || line[0] == '/' || line[0] == '#')
            continue;

        // @addr → 设置地址
        if (line[0] == '@')
        {
            idx = std::stoul(line.substr(1), nullptr, 16);
            continue;
        }

        // 解析 hex 值 (忽略中间的 _)
        ZString hex;
        for (char c : line)
        {
            if (c == '_' || c == ' ' || c == '\t')
                continue;
            if (c == '/')
                break; // 行内注释
            hex += c;
        }
        if (hex.empty())
            continue;

        u64 val = std::stoull(hex, nullptr, 16);
        if (idx < mem.depth())
        {
            Node *w = mem.word(idx);
            w->value().set_all(0, 0);
            if (mem.word_width() <= 64)
                w->value().val = val & ((1ull << mem.word_width()) - 1);
        }
        ++idx;
    }
    ZLOG_RAW("    readmemh: {} words loaded", idx);
}

// ============================================================================
// $display / $write
// ============================================================================

void Elaborator::build_display(const ast::CallExpression &call, bool newline,
                               Time when)
{
    auto mon_args = call.arguments();
    ZString fmt;
    ZVector<Node *> arg_nodes;

    // 先构建所有参数 (可能创建 PrimTime 等源 prim, 确保它们在 PrimDisplay 之前)
    if (!mon_args.empty() && mon_args[0]->kind == ast::ExpressionKind::StringLiteral)
    {
        fmt = mon_args[0]->as<ast::StringLiteral>().getValue();
        for (usize i = 1; i < mon_args.size(); ++i)
        {
            Node *n = build_expression(*mon_args[i]);
            if (n)
                arg_nodes.push_back(n);
        }
    }

    // 再创建 PrimDisplay
    auto *dp = mod_.create_prim<PrimDisplay>();
    dp->set_newline(newline);
    dp->set_format(std::move(fmt));
    for (usize i = 0; i < arg_nodes.size(); ++i)
        dp->set_input(i, arg_nodes[i]);

    Node *dummy = create_temp_node(1);
    dp->set_output(dummy);

    if (when > 0)
    {
        dp->skip_init_eval = true;
        mod_.schedule_eval_at(dp, when);
    }
    ZLOG_RAW("    $display({})", mon_args.size());
}

// ============================================================================
// Memory 地址读写
// ============================================================================

// O(1) 地址索引: PrimAddressRead 直接用 addr 值做索引
Node *Elaborator::build_address_read(Node *addr, const ZVector<Node *> &words)
{
    if (words.empty())
        return nullptr;
    if (words.size() == 1)
        return words[0];
    auto *mux = mod_.create_prim<PrimAddressRead>();
    mux->reserve_inputs(words.size() + 1);
    mux->set_input(0, addr);
    for (usize i = 0; i < words.size(); ++i)
        mux->set_input(i + 1, words[i]);
    Node *out = create_temp_node(words[0]->width());
    mux->set_output(out);
    return out;
}

// O(1): 单个 PrimAddressWrite, 内部 addr 解码, 只更新匹配的 word
void Elaborator::build_address_write(Node *addr, Node *wdata, const ZVector<Node *> &words)
{
    auto *mw = mod_.create_prim<PrimAddressWrite>();
    mw->set_input(0, addr);
    mw->set_input(1, wdata);
    mw->set_words(words);
    mw->set_output(words[0]); // dummy output
}

Node *Elaborator::create_temp_node(u32 width)
{
    return mod_.create_node("__tmp" + std::to_string(++tmp_cnt_), width);
}

} // namespace xsim
