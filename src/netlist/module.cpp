/**
 * @file module.cpp
 * @brief Module 实现 + 网表优化
 */
#include "netlist/module.h"
#include "output/netlist_dump.h"
#include "prim/prim_logic.h"
#include "prim/prim_arithmetic.h"
#include "prim/prim_compare.h"
#include "prim/prim_shift.h"
#include "prim/prim_mux.h"
#include "prim/prim_sequential.h"
#include "prim/prim_convert.h"
#include "prim/prim_display.h"
#include "prim/prim_time.h"
#include "prim/prim_memory.h"
#include "prim/prim_bitwrite.h"
#include "prim/prim_fileio.h"
#include "logger.h"

namespace xsim {

Module::Module(ZString name) : name_(std::move(name)) {}

Memory *Module::create_memory(const ZString &mem_name, u32 word_width, u32 depth) {
    auto m = ZUniquePtr<Memory>(new Memory(mem_name, word_width, depth, *this));
    Memory *ptr = m.get();
    memories_.push_back(std::move(m));
    return ptr;
}

Node *Module::create_node(ZString node_name, u32 width, NodeType ntype, VarType vtype) {
    auto n = ZUniquePtr<Node>(new Node(std::move(node_name), width, ntype, vtype));
    Node *ptr = n.get();
    nodes_.push_back(std::move(n));
    return ptr;
}

Node *Module::find_node(const ZString &node_name) const {
    for (auto &n : nodes_) {
        if (n->name() == node_name) return n.get();
    }
    return nullptr;
}

void Module::add_submodule(ZUniquePtr<Module> sub) {
    submodules_.push_back(std::move(sub));
}

void Module::add_port(const ZString &port_name, Node *node, PortDir dir) {
    ports_.push_back({port_name, node, dir});
}

const Port *Module::find_port(const ZString &port_name) const {
    for (auto &p : ports_) {
        if (p.name == port_name) return &p;
    }
    return nullptr;
}

// ============================================================================
// Interface
// ============================================================================

Interface *Module::create_interface(const ZString &name) {
    auto intf = ZUniquePtr<Interface>(new Interface(name));
    Interface *ptr = intf.get();
    interfaces_.push_back(std::move(intf));
    return ptr;
}

InterfaceInstance *Module::create_interface_instance(const ZString &inst_name,
                                                      Interface *type) {
    auto inst = ZUniquePtr<InterfaceInstance>(new InterfaceInstance(inst_name, type));
    InterfaceInstance *ptr = inst.get();
    interface_instances_.push_back(std::move(inst));
    return ptr;
}

InterfaceInstance *Module::find_interface_instance(const ZString &name) const {
    for (auto &inst : interface_instances_) {
        if (inst->name() == name) return inst.get();
    }
    return nullptr;
}

void Module::add_interface_port(const ZString &port_name, InterfaceInstance *intf,
                                 const ZString &modport, PortDir dir) {
    Port p;
    p.name = port_name;
    p.node = nullptr;
    p.direction = dir;
    p.intf = intf;
    p.modport = modport;
    ports_.push_back(std::move(p));
}

// ============================================================================
// 网表优化辅助
// ============================================================================

/// 从 nodes_ 中删除节点
static void erase_node(ZVector<ZUniquePtr<Node>> &nodes, Node *target) {
    for (auto it = nodes.begin(); it != nodes.end(); ++it) {
        if (it->get() == target) { nodes.erase(it); return; }
    }
}

/// 从 prims_ 中删除 prim
static void erase_prim(ZVector<ZUniquePtr<PrimBase>> &prims, PrimBase *target) {
    for (auto it = prims.begin(); it != prims.end(); ++it) {
        if (it->get() == target) { prims.erase(it); return; }
    }
}

// ============================================================================
// 优化主入口
// ============================================================================

int Module::optimize() {
    int removed = 0;

    // ---- Pass 0: 常数折叠 ----
    ZHashSet<Node *> constants;
    // 收集被初始事件修改的 node (initial a = expr; — 运行时会变)
    ZHashSet<Node *> init_targets;
    for (auto &ev : initial_events)
        if (ev.target) init_targets.insert(ev.target);
    for (auto &n : nodes_) {
        bool known = true;
        const SimValue &v = n->value();
        for (usize i = 0; i < v.num_words(); ++i)
            if (v.word_valX(i) != 0) { known = false; break; }
        if (known && n->driver_count() == 0 && !init_targets.count(n.get()))
            constants.insert(n.get());
    }

    int folded = 0;
    bool changed = true;
    ZVector<PrimBase *> to_erase;
    while (changed) {
        changed = false;
        for (auto &p : prims_) {
            auto *prim = p.get();
            // 跳过有状态/有副作用/时间依赖的原语
            if (dynamic_cast<PrimDff *>(prim) || dynamic_cast<PrimLatch *>(prim) ||
                dynamic_cast<PrimDisplay *>(prim) || dynamic_cast<PrimTime *>(prim) ||
                dynamic_cast<PrimRandom *>(prim) ||
                dynamic_cast<PrimAddressRead *>(prim) || dynamic_cast<PrimAddressWrite *>(prim) ||
                dynamic_cast<PrimBitWrite *>(prim))
                continue;

            Node *out = prim->output();
            if (!out || constants.count(out)) continue;

            // 跳过: 输入节点可能在运行时变化 (有驱动/有初始事件)
            bool may_change = false;
            for (usize i = 0; i < prim->input_count(); ++i) {
                Node *in = prim->input(i);
                if (!in) continue;
                if (in->driver_count() > 0) { may_change = true; break; }
                // 检查是否被初始事件 (如 initial a = expr;) 在运行时修改
                for (auto &ev : initial_events)
                    if (ev.target == in) { may_change = true; break; }
                if (may_change) break;
            }
            if (may_change) continue;

            bool all_const = true;
            for (usize i = 0; i < prim->input_count(); ++i) {
                Node *in = prim->input(i);
                if (in && !constants.count(in)) { all_const = false; break; }
            }
            if (!all_const) continue;

            // 求值 + 写入常量
            SimValue result = prim->eval(0);
            out->update_value(result);
            constants.insert(out);
            to_erase.push_back(prim);
            changed = true;
            folded++;
        }
    }

    // 清理已折叠的 prim
    for (auto *p : to_erase) {
        // 从 fanout 列表中移除此 prim
        for (auto &n : nodes_) {
            auto &fos = const_cast<ZVector<PrimBase *> &>(n->fanouts());
            for (auto it = fos.begin(); it != fos.end(); ++it)
                if (*it == p) { fos.erase(it); break; }
            auto &drs = const_cast<ZVector<PrimBase *> &>(n->drivers());
            for (auto it = drs.begin(); it != drs.end(); ++it)
                if (*it == p) { drs.erase(it); break; }
        }
        erase_prim(prims_, p);
    }
    if (folded > 0)
        ZLOG_RAW("    opt: {} prims constant-folded", folded);

    // ---- Pass 1: 收集可消除的 Buf (不在迭代中修改) ----
    struct Candidate { PrimBuf *buf; Node *in; Node *out; };
    ZVector<Candidate> candidates;

    for (auto &p : prims_) {
        auto *buf = dynamic_cast<PrimBuf *>(p.get());
        if (!buf) continue;
        if (buf->delay().rise || buf->delay().fall || buf->delay().turn_off || buf->use_nba)
            continue;

        Node *in = buf->input(0);
        Node *out = buf->output();
        if (!in || !out) continue;

        // 只消除 in 为 __tmp 且 out 为命名信号的 Buf
        if (in->name().find("__tmp") != 0) continue;
        if (out->name().find("__tmp") == 0) continue;

        candidates.push_back({buf, in, out});
    }

    // ---- 逐个消除 ----
    for (auto &c : candidates) {
        ZLOG_RAW("    opt: Buf {} → {} (keep {})", c.in->name(), c.out->name(), c.out->name());

        // 1. 找到驱动 __tmp 的 prim, 将其输出重定向到 out
        for (auto &p : prims_) {
            if (p->output() == c.in) {
                // 移除 old_node (in) 的 driver
                auto &drs = const_cast<ZVector<PrimBase *> &>(c.in->drivers());
                for (auto dit = drs.begin(); dit != drs.end(); ++dit)
                    if (*dit == p.get()) { drs.erase(dit); break; }
                // 重定向输出
                p->set_output(c.out);
            }
            // 检查输入中是否有引用 in (除了 Buf 自身)
            if (p.get() != c.buf) {
                for (usize i = 0; i < p->input_count(); ++i) {
                    if (p->input(i) == c.in) {
                        p->set_input(i, c.out);
                    }
                }
            }
        }

        // 2. 从 out 的 driver 中移除 Buf
        auto &out_drs = const_cast<ZVector<PrimBase *> &>(c.out->drivers());
        for (auto dit = out_drs.begin(); dit != out_drs.end(); ++dit)
            if (*dit == c.buf) { out_drs.erase(dit); break; }

        // 3. 清理: 移除 Buf prim 和 in (tmp node)
        erase_prim(prims_, c.buf);
        erase_node(nodes_, c.in);
        removed++;
    }

    // ---- 清理死 __tmp 节点 ----
    for (usize i = 0; i < nodes_.size(); ) {
        auto *n = nodes_[i].get();
        if (n->name().find("__tmp") == 0 && n->fanouts().empty() && n->driver_count() == 0) {
            ZLOG_RAW("    opt: dead tmp {}", n->name());
            nodes_.erase(nodes_.begin() + i);
        } else {
            ++i;
        }
    }

    // ---- 递归子模块 ----
    for (auto &sub : submodules_)
        removed += sub->optimize();

    ZLOG_RAW("  optimize: {} Bufs eliminated", removed);
    return removed;
}

// ============================================================================
// Prim 工厂 — 按 PrimType 创建对应子类 (clone 用)
// ============================================================================

static ZUniquePtr<PrimBase> create_prim_by_type(PrimType t) {
    switch (t) {
    // Logic
    case PrimType::kAnd:        return ZUniquePtr<PrimBase>(new PrimAnd());
    case PrimType::kOr:         return ZUniquePtr<PrimBase>(new PrimOr());
    case PrimType::kXor:        return ZUniquePtr<PrimBase>(new PrimXor());
    case PrimType::kNot:        return ZUniquePtr<PrimBase>(new PrimNot());
    case PrimType::kNand:       return ZUniquePtr<PrimBase>(new PrimNand());
    case PrimType::kNor:        return ZUniquePtr<PrimBase>(new PrimNor());
    case PrimType::kXnor:       return ZUniquePtr<PrimBase>(new PrimXnor());
    case PrimType::kBuf:        return ZUniquePtr<PrimBase>(new PrimBuf());
    case PrimType::kAndReduce:  return ZUniquePtr<PrimBase>(new PrimAndReduce());
    case PrimType::kOrReduce:   return ZUniquePtr<PrimBase>(new PrimOrReduce());
    case PrimType::kXorReduce:  return ZUniquePtr<PrimBase>(new PrimXorReduce());
    case PrimType::kNandReduce: return ZUniquePtr<PrimBase>(new PrimNandReduce());
    case PrimType::kNorReduce:  return ZUniquePtr<PrimBase>(new PrimNorReduce());
    case PrimType::kXnorReduce: return ZUniquePtr<PrimBase>(new PrimXnorReduce());
    case PrimType::kLogicalAnd: return ZUniquePtr<PrimBase>(new PrimLogicalAnd());
    case PrimType::kLogicalOr:  return ZUniquePtr<PrimBase>(new PrimLogicalOr());
    case PrimType::kLogicalNot: return ZUniquePtr<PrimBase>(new PrimLogicalNot());
    // Arithmetic
    case PrimType::kAdd: return ZUniquePtr<PrimBase>(new PrimAdd());
    case PrimType::kNegate: return ZUniquePtr<PrimBase>(new PrimNegate());
    case PrimType::kSub: return ZUniquePtr<PrimBase>(new PrimSub());
    case PrimType::kMul: return ZUniquePtr<PrimBase>(new PrimMul());
    case PrimType::kDiv: return ZUniquePtr<PrimBase>(new PrimDiv());
    case PrimType::kMod: return ZUniquePtr<PrimBase>(new PrimMod());
    // Compare
    case PrimType::kEq:      return ZUniquePtr<PrimBase>(new PrimEq());
    case PrimType::kNeq:     return ZUniquePtr<PrimBase>(new PrimNeq());
    case PrimType::kLt:      return ZUniquePtr<PrimBase>(new PrimLt());
    case PrimType::kGt:      return ZUniquePtr<PrimBase>(new PrimGt());
    case PrimType::kLte:     return ZUniquePtr<PrimBase>(new PrimLte());
    case PrimType::kGte:     return ZUniquePtr<PrimBase>(new PrimGte());
    case PrimType::kCaseEq:  return ZUniquePtr<PrimBase>(new PrimCaseEq());
    case PrimType::kCaseNeq: return ZUniquePtr<PrimBase>(new PrimCaseNeq());
    // Shift
    case PrimType::kShl:  return ZUniquePtr<PrimBase>(new PrimShl());
    case PrimType::kShr:  return ZUniquePtr<PrimBase>(new PrimShr());
    case PrimType::kAshr: return ZUniquePtr<PrimBase>(new PrimAshr());
    // Mux
    case PrimType::kMux: return ZUniquePtr<PrimBase>(new PrimMux());
    // Sequential
    case PrimType::kDff:   return ZUniquePtr<PrimBase>(new PrimDff());
    case PrimType::kLatch: return ZUniquePtr<PrimBase>(new PrimLatch());
    // Convert
    case PrimType::kRealtobits:       return ZUniquePtr<PrimBase>(new PrimRealtobits());
    case PrimType::kBitstoreal:       return ZUniquePtr<PrimBase>(new PrimBitstoreal());
    case PrimType::kShortrealtobits:  return ZUniquePtr<PrimBase>(new PrimShortrealtobits());
    case PrimType::kBitstoshortreal:  return ZUniquePtr<PrimBase>(new PrimBitstoshortreal());
    // Memory
    case PrimType::kAddressRead:  return ZUniquePtr<PrimBase>(new PrimAddressRead());
    case PrimType::kAddressWrite: return ZUniquePtr<PrimBase>(new PrimAddressWrite());
    // BitWrite
    case PrimType::kBitWrite: return ZUniquePtr<PrimBase>(new PrimBitWrite());
    // System
    case PrimType::kDisplay:  return ZUniquePtr<PrimBase>(new PrimDisplay());
    case PrimType::kTime:     return ZUniquePtr<PrimBase>(new PrimTime());
    case PrimType::kRandom:   return ZUniquePtr<PrimBase>(new PrimRandom());
    case PrimType::kFopen:    return ZUniquePtr<PrimBase>(new PrimFopen());
    case PrimType::kFdisplay: return ZUniquePtr<PrimBase>(new PrimFdisplay());
    case PrimType::kFclose:   return ZUniquePtr<PrimBase>(new PrimFclose());
    }
    ZASSERT(false);
    return nullptr;
}

/// 深拷贝一个 Prim (不含连接; 连接由调用者用 node_map 重建)
static ZUniquePtr<PrimBase> clone_prim(PrimBase *orig) {
    auto cp = create_prim_by_type(orig->prim_type());
    cp->use_nba = orig->use_nba;
    cp->skip_init_eval = orig->skip_init_eval;
    cp->set_delay(orig->delay());
    ZVector<u8> extra;
    orig->serialize_extra(extra);
    if (!extra.empty()) {
        const u8 *d = extra.data();
        u32 rem = static_cast<u32>(extra.size());
        cp->deserialize_extra(d, rem);
    }
    return cp;
}

// ============================================================================
// Module::clone — 深拷贝整棵 Module 树
// ============================================================================

ZUniquePtr<Module> Module::clone() const {
    auto m = ZUniquePtr<Module>(new Module(name_));

    // ---- 1. 克隆 Nodes ----
    ZHashMap<const Node *, Node *> node_map;
    for (auto &np : nodes_) {
        Node *cn = m->create_node(np->name(), np->width(),
                                  np->node_type(), np->var_type());
        cn->value() = np->value();  // SimValue 深拷贝
        node_map[np.get()] = cn;
    }

    // ---- 2. 克隆 Prims (不含连接) ----
    ZHashMap<const PrimBase *, PrimBase *> prim_map;
    for (auto &pp : prims_) {
        auto cp = clone_prim(pp.get());
        PrimBase *cp_ptr = cp.get();
        prim_map[pp.get()] = cp_ptr;
        m->add_prim(std::move(cp));
    }

    // ---- 3. 重建连接 (set_input/set_output 自动重建 driver/fanout) ----
    for (auto &pp : prims_) {
        PrimBase *orig = pp.get();
        PrimBase *cp = prim_map[orig];
        bool is_addr_write = (orig->prim_type() == PrimType::kAddressWrite);
        cp->reserve_inputs(orig->input_count());
        // 输入
        for (usize i = 0; i < orig->input_count(); ++i) {
            Node *oi = orig->input(i);
            if (oi) {
                auto it = node_map.find(oi);
                if (it != node_map.end()) {
                    // word 节点不加 fanout
                    if (is_addr_write && i >= 2)
                        cp->set_input_raw(i, it->second);
                    else
                        cp->set_input(i, it->second);
                }
            }
        }
        // 输出
        Node *oo = orig->output();
        if (oo) {
            auto it = node_map.find(oo);
            if (it != node_map.end()) cp->set_output(it->second);
        }
    }

    // ---- 4. 克隆 Memories ----
    for (auto &mp : memories_) {
        ZVector<Node *> cloned_words;
        cloned_words.reserve(mp->depth());
        for (u32 i = 0; i < mp->depth(); ++i)
            cloned_words.push_back(node_map[mp->word(i)]);
        auto cm = ZUniquePtr<Memory>(
            new Memory(mp->name(), mp->word_width(), std::move(cloned_words)));
        m->add_memory(std::move(cm));
    }

    // ---- 5. 克隆 Interfaces ----
    ZHashMap<const Interface *, Interface *> intf_map;
    for (auto &ip : interfaces_) {
        auto ci = ZUniquePtr<Interface>(new Interface(ip->name()));
        for (auto &[sn, sn_node] : ip->signals())
            ci->add_signal(sn, node_map[sn_node]);
        for (auto &[mp_name, mp] : ip->modports()) {
            Modport cmp;
            cmp.name = mp.name;
            cmp.directions = mp.directions;
            ci->add_modport(mp_name, std::move(cmp));
        }
        intf_map[ip.get()] = ci.get();
        m->add_interface(std::move(ci));
    }

    // ---- 6. 克隆 InterfaceInstances ----
    for (auto &iip : interface_instances_) {
        Interface *orig_type = iip->type();
        auto it = intf_map.find(orig_type);
        Interface *cloned_type = (it != intf_map.end()) ? it->second : orig_type;

        auto ci = ZUniquePtr<InterfaceInstance>(
            new InterfaceInstance(iip->name(), cloned_type));
        for (auto &[cn, cn_node] : iip->connections())
            ci->connect(cn, node_map[cn_node]);
        m->add_interface_instance(std::move(ci));
    }

    // ---- 7. 克隆 Ports ----
    for (auto &p : ports_) {
        if (p.is_interface()) {
            // interface port — 暂时不处理 interface 端口克隆
            // (interface 实例已经在上面克隆, 但 port 引用的是旧实例)
            m->add_port(p.name, nullptr, p.direction);
        } else if (p.node) {
            auto it = node_map.find(p.node);
            if (it != node_map.end())
                m->add_port(p.name, it->second, p.direction);
        }
    }

    // ---- 8. 克隆元数据 ----
    m->initial_events.reserve(initial_events.size());
    for (auto &ev : initial_events) {
        Module::TimedUpdate cev;
        cev.at = ev.at;
        cev.target = ev.target ? node_map[ev.target] : nullptr;
        cev.value = ev.value;  // SimValue 拷贝
        m->initial_events.push_back(std::move(cev));
    }
    m->initial_time_offset = initial_time_offset;

    for (auto &se : scheduled_evals_) {
        auto it = prim_map.find(se.prim);
        if (it != prim_map.end())
            m->schedule_eval_at(it->second, se.at);
    }
    for (auto &me : monitor_entries_) {
        ZVector<Node *> args;
        args.reserve(me.args.size());
        for (auto *a : me.args) args.push_back(node_map[a]);
        m->add_monitor(me.format, std::move(args));
    }
    for (auto &se : strobe_entries_) {
        ZVector<Node *> args;
        args.reserve(se.args.size());
        for (auto *a : se.args) args.push_back(node_map[a]);
        m->add_strobe(se.format, std::move(args));
    }
    for (auto *tp : time_prims_) {
        auto it = prim_map.find(tp);
        if (it != prim_map.end()) m->add_time_prim(it->second);
    }
    for (auto &dr : dumpvars_requests_)
        m->add_dumpvars(dr.level, dr.scope);
    for (auto &dt : dump_toggles_)
        m->add_dump_toggle(dt.at, dt.enable);
    m->set_dump_enabled(dump_enabled_);
    if (has_finish_) m->set_finish();
    for (auto *ft : finish_triggers_) {
        auto it = node_map.find(ft);
        if (it != node_map.end()) m->add_finish_trigger(it->second);
    }
    for (auto &dt : display_triggers_) {
        auto it = node_map.find(dt.trig);
        if (it == node_map.end()) continue;
        ZVector<Node *> cloned_args;
        cloned_args.reserve(dt.args.size());
        for (auto *a : dt.args) {
            auto ait = node_map.find(a);
            if (ait != node_map.end()) cloned_args.push_back(ait->second);
        }
        m->add_display_trigger(it->second, dt.format, std::move(cloned_args));
    }

    // ---- 9. 递归克隆子模块 ----
    for (auto &sub : submodules_)
        m->add_submodule(sub->clone());

    return m;
}

// ---- Checkpoint ----

void Module::save(const ZString &path) const {
    dump_netlist(*this, path);
}

ZUniquePtr<Module> Module::load(const ZString &path) {
    return load_netlist(path);
}

} // namespace xsim
