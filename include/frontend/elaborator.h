/**
 * @file elaborator.h
 * @brief Elaborator — slang AST → xsim 网表（信号/表达式/原语/过程块）
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 职责: 递归遍历 slang expression/statement AST，构建 Prim 子图。
 * 表达式构建返回输出 Node，调用方负责将其连接到目标。
 */
#pragma once

#include "adapt.h"

// 前向声明
namespace slang { class SourceManager; struct SourceRange; }
namespace slang::ast {
class Symbol;
class Expression;
class Statement;
class CallExpression;
class Scope;
class InstanceBodySymbol;
class InstanceSymbol;
class ContinuousAssignSymbol;
class PrimitiveInstanceSymbol;
class ProceduralBlockSymbol;
class GenerateBlockSymbol;
class GenerateBlockArraySymbol;
class SpecifyBlockSymbol;
enum class BinaryOperator : int;
enum class UnaryOperator : int;
}

namespace xsim {

class Module;
class Node;
class Memory;
class PrimBase;

/**
 * @brief slang → xsim 网表展开器
 *
 * 对每个模块的 body 遍历成员，将信号/端口/assign/门原语/过程块
 * 翻译为 xsim Node + Prim 实例。
 */
class Elaborator {
public:
    /// @param mod 目标模块
    /// @param sm slang SourceManager (用于错误报告)
    /// @param loaded 预编译模块映射 (module名 → Module*, checkpoint 加载用)
    /// @param time_scale_fs SV timescale 的 1 个单位 = 多少 fs (0 或 1 = 无缩放)
    explicit Elaborator(Module &mod, const slang::SourceManager *sm = nullptr,
                        const ZHashMap<ZString, Module *> *loaded = nullptr,
                        u64 time_scale_fs = 1);

    /// 展开模块 body 中所有成员
    void elaborate_body(const slang::ast::InstanceBodySymbol &body);

    /// 获取当前模块
    Module &get_module() { return mod_; }

    /// 构建表达式子图，返回输出 Node（公开供 walk_statement 调用）
    Node *build_expression(const slang::ast::Expression &expr);

    /// 查找已有信号 Node 或创建临时 Node（公开供 extract_dff_timing 调用）
    Node *find_or_create_node(const slang::ast::Symbol &sym);

    // ---- 子模块实例化 ----
    void build_submodule_instance(const slang::ast::InstanceSymbol &inst);
    void build_interface_instance(const slang::ast::InstanceSymbol &inst);

    // ---- generate / for 循环 ----
    void elaborate_scope(const slang::ast::Scope &scope);

    // ---- Memory 读写 ----
    /// 构建二叉树 Mux: addr 选择 words[0..N-1] 中的一个, 返回输出 Node
    Node *build_address_read(Node *addr, const ZVector<Node *> &words);
    /// 构建地址写入: 每个 word[i] = PrimMux(addr==i, wdata, words[i])
    void build_address_write(Node *addr, Node *wdata, const ZVector<Node *> &words);

    /// 创建指定宽度的临时节点
    Node *create_temp_node(u32 width);

    /// 从 slang 表达式提取时间值 (乘以 timescale 转换为 fs)
    Time to_fs(const slang::ast::Expression *e) const;

    /// @brief 获取 slang AST 节点的源位置字符串 "file:line"
    ZString loc_str(const slang::SourceRange &sr) const;

    /// @brief 报告不支持的语法并退出 (public: walk_statement 等 static 函数需要)
    [[noreturn]] void unsupported(const slang::SourceRange &sr, const ZString &msg) const;

private:
    Module &mod_;
    const slang::SourceManager *sm_ = nullptr;
    const ZHashMap<ZString, Module *> *loaded_modules_ = nullptr;
    u64 time_scale_fs_ = 1;  ///< SV timescale: 1 时间单位 = 多少 fs
    int tmp_cnt_ = 0;  ///< 临时节点计数器
    ZHashMap<ZString, Memory *> mem_map_;  ///< 名称 → Memory (unpacked array)

    // ---- 信号与端口 ----
    void build_signals(const slang::ast::InstanceBodySymbol &body);
    void build_ports(const slang::ast::InstanceBodySymbol &body);

    // ---- 连续赋值 ----
    void build_continuous_assign(const slang::ast::ContinuousAssignSymbol &ca);

    // ---- 门级原语 ----
    void build_gate_instance(const slang::ast::PrimitiveInstanceSymbol &gate);

    // ---- specify 块 ----
    void build_specify_block(const slang::ast::SpecifyBlockSymbol &spec);

    // ---- 过程块 ----
    void build_procedural(const slang::ast::ProceduralBlockSymbol &proc);

    // ---- 系统任务 ----
    void build_display(const slang::ast::CallExpression &call, bool newline,
                      Time when = 0);

    // ---- 表达式树 → Prim 子图 ----
    /// 二元表达式 → 对应 Prim
    Node *build_binary(const slang::ast::Expression &expr,
                       slang::ast::BinaryOperator op,
                       const slang::ast::Expression &lhs,
                       const slang::ast::Expression &rhs);

    /// 一元表达式 → 对应 Prim
    Node *build_unary(const slang::ast::Expression &expr,
                      slang::ast::UnaryOperator op,
                      const slang::ast::Expression &operand);

    /// 创建临时中间 Node（宽度与给定表达式匹配）
    Node *create_temp_node(const slang::ast::Expression &expr);
};

} // namespace xsim
