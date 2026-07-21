/**
 * @file netlist_dump.cpp
 * @brief 网表 checkpoint 实现 — 二进制序列化/反序列化 Module 树
 */

#include "output/netlist_dump.h"
#include "logger.h"

// Include all prim headers for factory function
#include "prim/prim_logic.h"
#include "prim/prim_arithmetic.h"
#include "prim/prim_compare.h"
#include "prim/prim_shift.h"
#include "prim/prim_mux.h"
#include "prim/prim_sequential.h"
#include "prim/prim_convert.h"
#include "prim/prim_memory.h"
#include "prim/prim_bitwrite.h"
#include "prim/prim_display.h"
#include "prim/prim_time.h"
#include "prim/prim_fileio.h"

#include <cstdio>
#include <cstring>

namespace xsim {

// ============================================================================
// 文件格式常量
// ============================================================================

static constexpr u64 kMagic = 0x0054454E4D495358ull; // "XSIMNET\0" LE
static constexpr u32 kVersion = 1;
static constexpr u32 kOutputNone = 0xFFFFFFFFu;       // 哨兵: 无输出节点

// ============================================================================
// 二进制写入辅助
// ============================================================================

static void w_u8(ZVector<u8> &b, u8 v) { b.push_back(v); }
static void w_u16(ZVector<u8> &b, u16 v) {
    b.insert(b.end(), reinterpret_cast<const u8 *>(&v),
             reinterpret_cast<const u8 *>(&v) + 2);
}
static void w_u32(ZVector<u8> &b, u32 v) {
    b.insert(b.end(), reinterpret_cast<const u8 *>(&v),
             reinterpret_cast<const u8 *>(&v) + 4);
}
static void w_u64(ZVector<u8> &b, u64 v) {
    b.insert(b.end(), reinterpret_cast<const u8 *>(&v),
             reinterpret_cast<const u8 *>(&v) + 8);
}
static void w_bytes(ZVector<u8> &b, const u8 *data, usize len) {
    b.insert(b.end(), data, data + len);
}

// ============================================================================
// 二进制读取辅助
// ============================================================================

static u8 r_u8(const u8 *&d, u32 &rem) {
    ZASSERT(rem >= 1);
    rem -= 1;
    return *d++;
}
static u16 r_u16(const u8 *&d, u32 &rem) {
    ZASSERT(rem >= 2);
    rem -= 2;
    u16 v = *reinterpret_cast<const u16 *>(d);
    d += 2;
    return v;
}
static u32 r_u32(const u8 *&d, u32 &rem) {
    ZASSERT(rem >= 4);
    rem -= 4;
    u32 v = *reinterpret_cast<const u32 *>(d);
    d += 4;
    return v;
}
static u64 r_u64(const u8 *&d, u32 &rem) {
    ZASSERT(rem >= 8);
    rem -= 8;
    u64 v = *reinterpret_cast<const u64 *>(d);
    d += 8;
    return v;
}

// ============================================================================
// Prim 工厂函数
// ============================================================================

static ZUniquePtr<PrimBase> create_prim(PrimType t) {
    switch (t) {
    // Logic (11)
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
    // Arithmetic (6)
    case PrimType::kAdd:    return ZUniquePtr<PrimBase>(new PrimAdd());
    case PrimType::kNegate: return ZUniquePtr<PrimBase>(new PrimNegate());
    case PrimType::kSub: return ZUniquePtr<PrimBase>(new PrimSub());
    case PrimType::kMul: return ZUniquePtr<PrimBase>(new PrimMul());
    case PrimType::kDiv: return ZUniquePtr<PrimBase>(new PrimDiv());
    case PrimType::kMod: return ZUniquePtr<PrimBase>(new PrimMod());
    // Compare (8)
    case PrimType::kEq:      return ZUniquePtr<PrimBase>(new PrimEq());
    case PrimType::kNeq:     return ZUniquePtr<PrimBase>(new PrimNeq());
    case PrimType::kLt:      return ZUniquePtr<PrimBase>(new PrimLt());
    case PrimType::kGt:      return ZUniquePtr<PrimBase>(new PrimGt());
    case PrimType::kLte:     return ZUniquePtr<PrimBase>(new PrimLte());
    case PrimType::kGte:     return ZUniquePtr<PrimBase>(new PrimGte());
    case PrimType::kCaseEq:  return ZUniquePtr<PrimBase>(new PrimCaseEq());
    case PrimType::kCaseNeq: return ZUniquePtr<PrimBase>(new PrimCaseNeq());
    // Shift (3)
    case PrimType::kShl:  return ZUniquePtr<PrimBase>(new PrimShl());
    case PrimType::kShr:  return ZUniquePtr<PrimBase>(new PrimShr());
    case PrimType::kAshr: return ZUniquePtr<PrimBase>(new PrimAshr());
    // Mux (1)
    case PrimType::kMux: return ZUniquePtr<PrimBase>(new PrimMux());
    // Sequential (2)
    case PrimType::kDff:   return ZUniquePtr<PrimBase>(new PrimDff());
    case PrimType::kLatch: return ZUniquePtr<PrimBase>(new PrimLatch());
    // Convert (4)
    case PrimType::kRealtobits:       return ZUniquePtr<PrimBase>(new PrimRealtobits());
    case PrimType::kBitstoreal:       return ZUniquePtr<PrimBase>(new PrimBitstoreal());
    case PrimType::kShortrealtobits:  return ZUniquePtr<PrimBase>(new PrimShortrealtobits());
    case PrimType::kBitstoshortreal:  return ZUniquePtr<PrimBase>(new PrimBitstoshortreal());
    // Memory (2)
    case PrimType::kAddressRead:  return ZUniquePtr<PrimBase>(new PrimAddressRead());
    case PrimType::kAddressWrite: return ZUniquePtr<PrimBase>(new PrimAddressWrite());
    // BitWrite (1)
    case PrimType::kBitWrite: return ZUniquePtr<PrimBase>(new PrimBitWrite());
    // System (6)
    case PrimType::kDisplay:  return ZUniquePtr<PrimBase>(new PrimDisplay());
    case PrimType::kTime:     return ZUniquePtr<PrimBase>(new PrimTime());
    case PrimType::kRandom:   return ZUniquePtr<PrimBase>(new PrimRandom());
    case PrimType::kFopen:    return ZUniquePtr<PrimBase>(new PrimFopen());
    case PrimType::kFdisplay: return ZUniquePtr<PrimBase>(new PrimFdisplay());
    case PrimType::kFclose:   return ZUniquePtr<PrimBase>(new PrimFclose());
    }
    ZASSERT(false && "unknown PrimType");
    return nullptr;
}

// ============================================================================
// NetlistWriter — 遍历 Module 树, 写入二进制
// ============================================================================

class NetlistWriter {
public:
    explicit NetlistWriter(const Module &top);

    /// 执行写入到文件
    bool write_to_file(const ZString &path);

private:
    void collect_module(const Module &mod);
    void collect_all_strings(const Module &mod);
    void build_string_table();

    void write_header();
    void write_string_table();
    void write_nodes(const Module &mod);
    void write_prims(const Module &mod);
    void write_memories(const Module &mod);
    void write_interfaces(const Module &mod);
    void write_interface_instances(const Module &mod);
    void write_module_meta(const Module &mod);
    void write_module_full(const Module &mod);
    bool write_file(const ZString &path);

    u32 intern(const ZString &s);
    u32 lookup(const ZString &s) const;
    u32 node_id(const Node *n) const;
    u32 prim_id(const PrimBase *p) const;

    void write_sv(const SimValue &sv);

    const Module &top_;
    ZVector<u8> buf_;
    ZHashMap<ZString, u32> str_to_idx_;
    ZVector<ZString> strings_;

    ZHashMap<const Node *, u32> node_to_id_;
    ZVector<const Node *> nodes_;     // id → node

    ZHashMap<const PrimBase *, u32> prim_to_id_;
    ZVector<const PrimBase *> prims_;   // id → prim

    ZHashMap<const Interface *, u32> intf_to_id_;
    ZVector<const Interface *> intfs_;

    // Per-module tracking (to separate node/prim ownership)
    struct ModInfo {
        u32 node_begin;   // first node id owned by this module
        u32 node_end;     // one past last node id
        u32 prim_begin;
        u32 prim_end;
        u32 intf_begin;
        u32 intf_end;
        u32 intf_inst_begin;
        u32 intf_inst_end;
    };
    ZHashMap<const Module *, ModInfo> mod_info_;
};

NetlistWriter::NetlistWriter(const Module &top) : top_(top) {
    collect_module(top);
    collect_all_strings(top);
    build_string_table();
}

void NetlistWriter::collect_module(const Module &mod) {
    ModInfo info = {};
    info.node_begin = static_cast<u32>(nodes_.size());
    info.prim_begin = static_cast<u32>(prims_.size());
    info.intf_begin = static_cast<u32>(intfs_.size());

    // Collect nodes
    for (auto &np : mod.nodes()) {
        node_to_id_[np.get()] = static_cast<u32>(nodes_.size());
        nodes_.push_back(np.get());
    }
    info.node_end = static_cast<u32>(nodes_.size());

    // Collect prims
    for (auto &pp : mod.prims()) {
        prim_to_id_[pp.get()] = static_cast<u32>(prims_.size());
        prims_.push_back(pp.get());
    }
    info.prim_end = static_cast<u32>(prims_.size());

    // Collect interfaces
    for (auto &intf : mod.interfaces()) {
        intf_to_id_[intf.get()] = static_cast<u32>(intfs_.size());
        intfs_.push_back(intf.get());
    }
    info.intf_end = static_cast<u32>(intfs_.size());
    // interface instance count tracked separately
    info.intf_inst_begin = 0;
    info.intf_inst_end = 0;

    mod_info_[&mod] = info;

    // Recurse
    for (auto &sub : mod.submodules()) {
        collect_module(*sub);
    }
}

void NetlistWriter::collect_all_strings(const Module &mod) {
    // Module name
    intern(mod.name());
    // Port names
    for (auto &p : mod.ports()) intern(p.name);
    // Memory names
    for (auto &mp : mod.memories()) intern(mp->name());
    // Monitor/strobe entries
    for (auto &me : mod.monitor_entries()) {
        intern(me.format);
    }
    for (auto &se : mod.strobe_entries()) {
        intern(se.format);
    }
    // Dumpvars scope
    for (auto &dr : mod.dumpvars_requests()) {
        intern(dr.scope);
    }
    // Interface names
    for (auto &ip : mod.interfaces()) {
        intern(ip->name());
        for (auto &[sig_name, _] : ip->signals()) intern(sig_name);
        for (auto &[mp_name, mp] : ip->modports()) {
            intern(mp_name);
            for (auto &[dir_name, _] : mp.directions) intern(dir_name);
        }
    }
    // Interface instance names
    for (auto &iip : mod.interface_instances()) {
        intern(iip->name());
        for (auto &[conn_name, _] : iip->connections()) intern(conn_name);
    }
    // Node names (in this module's range)
    auto it = mod_info_.find(&mod);
    if (it != mod_info_.end()) {
        for (u32 i = it->second.node_begin; i < it->second.node_end; ++i)
            intern(nodes_[i]->name());
    }
    // Recurse
    for (auto &sub : mod.submodules())
        collect_all_strings(*sub);
}

void NetlistWriter::build_string_table() {
    // All strings already collected via collect_all_strings
    // No-op: the table is built incrementally by lookup()
}

u32 NetlistWriter::lookup(const ZString &s) const {
    auto it = str_to_idx_.find(s);
    ZASSERT(it != str_to_idx_.end());
    return it->second;
}

u32 NetlistWriter::intern(const ZString &s) {
    auto it = str_to_idx_.find(s);
    if (it != str_to_idx_.end()) return it->second;
    u32 idx = static_cast<u32>(strings_.size());
    str_to_idx_[s] = idx;
    strings_.push_back(s);
    return idx;
}

u32 NetlistWriter::node_id(const Node *n) const {
    if (!n) return kOutputNone;
    auto it = node_to_id_.find(n);
    ZASSERT(it != node_to_id_.end());
    return it->second;
}

u32 NetlistWriter::prim_id(const PrimBase *p) const {
    if (!p) return kOutputNone;
    auto it = prim_to_id_.find(p);
    ZASSERT(it != prim_to_id_.end());
    return it->second;
}

void NetlistWriter::write_sv(const SimValue &sv) {
    write_simvalue(buf_, sv);
}

// ---- Writer: sections ----

void NetlistWriter::write_header() {
    w_u64(buf_, kMagic);
    w_u32(buf_, kVersion);
    u32 flags = 0;
#ifdef XSIM_VALUE_2
    flags |= 1;
#endif
    w_u32(buf_, flags);
}

void NetlistWriter::write_string_table() {
    w_u32(buf_, static_cast<u32>(strings_.size()));
    for (auto &s : strings_) {
        w_u16(buf_, static_cast<u16>(s.size()));
        w_bytes(buf_, reinterpret_cast<const u8 *>(s.data()), s.size());
    }
}

void NetlistWriter::write_nodes(const Module &mod) {
    auto &info = mod_info_[&mod];
    u32 count = info.node_end - info.node_begin;
    w_u32(buf_, count);

    for (u32 i = info.node_begin; i < info.node_end; ++i) {
        const Node *n = nodes_[i];
        w_u32(buf_, lookup(n->name()));
        w_u32(buf_, n->width());
        w_u8(buf_, static_cast<u8>(n->node_type()));
        w_u8(buf_, static_cast<u8>(n->var_type()));
        write_sv(n->value());
    }

}

void NetlistWriter::write_prims(const Module &mod) {
    auto &info = mod_info_[&mod];
    u32 count = info.prim_end - info.prim_begin;
    w_u32(buf_, count);

    for (u32 i = info.prim_begin; i < info.prim_end; ++i) {
        const PrimBase *p = prims_[i];

        // PrimType
        w_u16(buf_, static_cast<u16>(p->prim_type()));

        // Inputs
        u16 ic = static_cast<u16>(p->input_count());
        w_u16(buf_, ic);
        for (u16 j = 0; j < ic; ++j)
            w_u32(buf_, node_id(p->input(j)));

        // Output
        w_u32(buf_, node_id(p->output()));

        // Delay
        w_u64(buf_, p->delay().rise);
        w_u64(buf_, p->delay().fall);
        w_u64(buf_, p->delay().turn_off);

        // Flags
        u8 flags = 0;
        if (p->use_nba) flags |= 1;
        if (p->skip_init_eval) flags |= 2;
        w_u8(buf_, flags);

        // Extra state
        ZVector<u8> extra;
        const_cast<PrimBase *>(p)->serialize_extra(extra);
        w_u16(buf_, static_cast<u16>(extra.size()));
        if (!extra.empty())
            w_bytes(buf_, extra.data(), extra.size());
    }

}

void NetlistWriter::write_memories(const Module &mod) {
    u32 count = static_cast<u32>(mod.memories().size());
    w_u32(buf_, count);

    for (auto &mp : mod.memories()) {
        w_u32(buf_, lookup(mp->name()));
        w_u32(buf_, mp->word_width());
        u32 depth = mp->depth();
        w_u32(buf_, depth);
        for (u32 i = 0; i < depth; ++i)
            w_u32(buf_, node_id(mp->word(i)));
    }

}

void NetlistWriter::write_interfaces(const Module &mod) {
    u32 count = static_cast<u32>(mod.interfaces().size());
    w_u32(buf_, count);

    for (auto &ip : mod.interfaces()) {
        const Interface *intf = ip.get();
        w_u32(buf_, lookup(intf->name()));

        // Signals
        w_u32(buf_, static_cast<u32>(intf->signals().size()));
        for (auto &[sig_name, sig_node] : intf->signals()) {
            w_u32(buf_, lookup(sig_name));
            w_u32(buf_, node_id(sig_node));
        }

        // Modports
        w_u32(buf_, static_cast<u32>(intf->modports().size()));
        for (auto &[mp_name, mp] : intf->modports()) {
            w_u32(buf_, lookup(mp_name));
            w_u32(buf_, static_cast<u32>(mp.directions.size()));
            for (auto &[dir_name, dir] : mp.directions) {
                w_u32(buf_, lookup(dir_name));
                w_u8(buf_, static_cast<u8>(dir));
            }
        }
    }

}

void NetlistWriter::write_interface_instances(const Module &mod) {
    u32 count = static_cast<u32>(mod.interface_instances().size());
    w_u32(buf_, count);

    for (auto &iip : mod.interface_instances()) {
        const InterfaceInstance *inst = iip.get();
        w_u32(buf_, lookup(inst->name()));

        // Interface type: find its index
        auto it = intf_to_id_.find(inst->type());
        ZASSERT(it != intf_to_id_.end());
        w_u32(buf_, it->second);

        // Connections
        w_u32(buf_, static_cast<u32>(inst->connections().size()));
        for (auto &[conn_name, conn_node] : inst->connections()) {
            w_u32(buf_, lookup(conn_name));
            w_u32(buf_, node_id(conn_node));
        }
    }

}

void NetlistWriter::write_module_meta(const Module &mod) {
    // Name already written by write_module_full

    // Ports
    w_u32(buf_, static_cast<u32>(mod.ports().size()));
    for (auto &p : mod.ports()) {
        w_u32(buf_, lookup(p.name));
        w_u32(buf_, node_id(p.node));
        w_u8(buf_, static_cast<u8>(p.direction));
    }

    // Initial events
    w_u32(buf_, static_cast<u32>(mod.initial_events.size()));
    for (auto &ev : mod.initial_events) {
        w_u64(buf_, ev.at);
        w_u32(buf_, node_id(ev.target));
        write_sv(ev.value);
    }

    // Scheduled evals
    w_u32(buf_, static_cast<u32>(mod.scheduled_evals().size()));
    for (auto &se : mod.scheduled_evals()) {
        w_u64(buf_, se.at);
        w_u32(buf_, prim_id(se.prim));
    }

    // Monitor entries
    w_u32(buf_, static_cast<u32>(mod.monitor_entries().size()));
    for (auto &me : mod.monitor_entries()) {
        w_u32(buf_, lookup(me.format));
        w_u32(buf_, static_cast<u32>(me.args.size()));
        for (auto *a : me.args)
            w_u32(buf_, node_id(a));
    }

    // Strobe entries
    w_u32(buf_, static_cast<u32>(mod.strobe_entries().size()));
    for (auto &se : mod.strobe_entries()) {
        w_u32(buf_, lookup(se.format));
        w_u32(buf_, static_cast<u32>(se.args.size()));
        for (auto *a : se.args)
            w_u32(buf_, node_id(a));
    }

    // Time prims
    w_u32(buf_, static_cast<u32>(mod.time_prims().size()));
    for (auto *tp : mod.time_prims())
        w_u32(buf_, prim_id(tp));

    // Dumpvars requests
    w_u32(buf_, static_cast<u32>(mod.dumpvars_requests().size()));
    for (auto &dr : mod.dumpvars_requests()) {
        w_u32(buf_, static_cast<u32>(dr.level));
        w_u32(buf_, lookup(dr.scope));
    }

    // Dump toggles
    w_u32(buf_, static_cast<u32>(mod.dump_toggles().size()));
    for (auto &dt : mod.dump_toggles()) {
        w_u64(buf_, dt.at);
        w_u8(buf_, dt.enable ? 1 : 0);
    }

    // Misc flags
    w_u8(buf_, mod.dump_enabled() ? 1 : 0);
    w_u8(buf_, mod.has_finish() ? 1 : 0);
}

void NetlistWriter::write_module_full(const Module &mod) {
    // Name first so reader can construct Module before reading data
    w_u32(buf_, lookup(mod.name()));
    write_nodes(mod);           // before meta (meta references nodes)
    write_prims(mod);           // before meta (meta references prims)
    write_memories(mod);
    write_interfaces(mod);
    write_interface_instances(mod);
    write_module_meta(mod);     // last: references nodes/prims by index
    // Submodule count + recursive
    w_u32(buf_, static_cast<u32>(mod.submodules().size()));
    for (auto &sub : mod.submodules())
        write_module_full(*sub);
}

bool NetlistWriter::write_to_file(const ZString &path) {
    write_header();
    write_string_table();
    write_module_full(top_);
    return write_file(path);
}

bool NetlistWriter::write_file(const ZString &path) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) { ZLOG_ERROR("Cannot open file for writing: {}", path); return false; }
    usize written = std::fwrite(buf_.data(), 1, buf_.size(), f);
    std::fclose(f);
    if (written != buf_.size()) {
        ZLOG_ERROR("Write truncated: {} / {}", written, buf_.size());
        return false;
    }
    return true;
}

// ============================================================================
// NetlistReader — 从二进制重建 Module 树
// ============================================================================

class NetlistReader {
public:
    explicit NetlistReader(const ZString &path);

    bool is_valid() const { return valid_; }
    ZUniquePtr<Module> read();

private:
    bool read_header();
    void read_string_table();
    void read_nodes(Module &mod);
    void read_prims(Module &mod);
    void read_memories(Module &mod);
    void read_interfaces(Module &mod);
    void read_interface_instances(Module &mod);
    void reconnect_prims(Module &mod);
    void apply_prims_extra(Module &mod);
    void read_module_meta(Module &mod);
    ZUniquePtr<Module> read_module_full();

    ZString get_str(u32 idx) const {
        ZASSERT(idx < strings_.size());
        return strings_[idx];
    }
    Node *get_node(u32 idx) const {
        if (idx == kOutputNone) return nullptr;
        ZASSERT(idx < nodes_.size());
        return nodes_[idx];
    }
    PrimBase *get_prim(u32 idx) const {
        if (idx == kOutputNone) return nullptr;
        ZASSERT(idx < prims_.size());
        return prims_[idx];
    }
    Interface *get_intf(u32 idx) const {
        ZASSERT(idx < intfs_.size());
        return intfs_[idx];
    }

    SimValue read_sv();

    ZVector<u8> data_;
    const u8 *ptr_ = nullptr;
    u32 remaining_ = 0;
    bool valid_ = false;
    u32 version_ = 0;
    u32 flags_ = 0;

    ZVector<ZString> strings_;
    ZVector<Node *> nodes_;
    ZVector<PrimBase *> prims_;
    ZVector<Interface *> intfs_;

    struct PrimTemp {
        PrimBase *prim;
        u32 prim_type;
        u16 input_count;
        ZVector<u32> input_ids;
        u32 output_id;
        ZVector<u8> extra_data;
    };
    ZVector<PrimTemp> prim_temps_;
};

NetlistReader::NetlistReader(const ZString &path) {
    // Read entire file into memory
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) {
        ZLOG_ERROR("Cannot open file for reading: {}", path);
        return;
    }
    std::fseek(f, 0, SEEK_END);
    i64 sz = std::ftell(f);
    if (sz < 8) {
        std::fclose(f);
        ZLOG_ERROR("File too small: {}", path);
        return;
    }
    std::fseek(f, 0, SEEK_SET);
    data_.resize(static_cast<usize>(sz));
    usize rd = std::fread(data_.data(), 1, static_cast<usize>(sz), f);
    std::fclose(f);
    if (rd != static_cast<usize>(sz)) {
        ZLOG_ERROR("Read truncated: {}", path);
        return;
    }
    ptr_ = data_.data();
    remaining_ = static_cast<u32>(data_.size());
    valid_ = true;
}

SimValue NetlistReader::read_sv() {
    return read_simvalue(ptr_, remaining_);
}

bool NetlistReader::read_header() {
    if (remaining_ < 16) return false;
    u64 magic = r_u64(ptr_, remaining_);
    if (magic != kMagic) {
        ZLOG_ERROR("Bad magic: expected 0x{:016X}, got 0x{:016X}", kMagic, magic);
        return false;
    }
    version_ = r_u32(ptr_, remaining_);
    if (version_ != kVersion) {
        ZLOG_ERROR("Unsupported version: {}", version_);
        return false;
    }
    flags_ = r_u32(ptr_, remaining_);
    return true;
}

void NetlistReader::read_string_table() {
    u32 count = r_u32(ptr_, remaining_);
    strings_.reserve(count);
    for (u32 i = 0; i < count; ++i) {
        u16 len = r_u16(ptr_, remaining_);
        ZString s(reinterpret_cast<const char *>(ptr_), len);
        ptr_ += len;
        remaining_ -= len;
        strings_.push_back(std::move(s));
    }
}

void NetlistReader::read_nodes(Module &mod) {
    u32 count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < count; ++i) {
        ZString name = get_str(r_u32(ptr_, remaining_));
        u32 width = r_u32(ptr_, remaining_);
        auto ntype = static_cast<NodeType>(r_u8(ptr_, remaining_));
        auto vtype = static_cast<VarType>(r_u8(ptr_, remaining_));

        Node *n = mod.create_node(std::move(name), width, ntype, vtype);
        // Load value
        SimValue sv = read_sv();
        n->value() = std::move(sv);
        nodes_.push_back(n);
    }
}

void NetlistReader::read_prims(Module &mod) {
    u32 count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < count; ++i) {
        auto ptype = static_cast<PrimType>(r_u16(ptr_, remaining_));
        u16 ic = r_u16(ptr_, remaining_);

        PrimTemp pt;
        pt.prim_type = static_cast<u32>(ptype);
        pt.input_count = ic;
        pt.input_ids.resize(ic);
        for (u16 j = 0; j < ic; ++j)
            pt.input_ids[j] = r_u32(ptr_, remaining_);
        pt.output_id = r_u32(ptr_, remaining_);

        // Create prim with type-specific constructor
        auto up = create_prim(ptype);
        pt.prim = up.get();

        // Restore base properties
        u64 rise = r_u64(ptr_, remaining_);
        u64 fall = r_u64(ptr_, remaining_);
        u64 turnoff = r_u64(ptr_, remaining_);
        pt.prim->set_delay({rise, fall, turnoff});

        u8 flags = r_u8(ptr_, remaining_);
        pt.prim->use_nba = (flags & 1) != 0;
        pt.prim->skip_init_eval = (flags & 2) != 0;

        // Extra state: save for later (applied after reconnect_prims)
        u16 extra_sz = r_u16(ptr_, remaining_);
        if (extra_sz > 0) {
            pt.extra_data.assign(ptr_, ptr_ + extra_sz);
            ptr_ += extra_sz;
            remaining_ -= extra_sz;
        }

        prims_.push_back(pt.prim);
        prim_temps_.push_back(std::move(pt));
        mod.add_prim(std::move(up));
    }
}

void NetlistReader::apply_prims_extra(Module &mod) {
    for (auto &pt : prim_temps_) {
        if (!pt.extra_data.empty()) {
            const u8 *ed = pt.extra_data.data();
            u32 rem = static_cast<u32>(pt.extra_data.size());
            pt.prim->deserialize_extra(ed, rem);
        }
    }
}

void NetlistReader::reconnect_prims(Module &mod) {
    for (auto &pt : prim_temps_) {
        bool is_addr_write = (pt.prim->prim_type() == PrimType::kAddressWrite);
        pt.prim->reserve_inputs(pt.input_count);
        // Connect inputs
        for (u16 j = 0; j < pt.input_count; ++j) {
            Node *in = get_node(pt.input_ids[j]);
            if (!in) continue;
            // PrimAddressWrite: inputs_[0]=addr, inputs_[1]=wdata (加 fanout)
            // inputs_[2+]=word nodes (不加 fanout: word 变化不应触发写)
            if (is_addr_write && j >= 2)
                pt.prim->set_input_raw(j, in);
            else
                pt.prim->set_input(j, in);
        }
        // Connect output
        Node *out = get_node(pt.output_id);
        if (out) pt.prim->set_output(out);
    }
}

void NetlistReader::read_memories(Module &mod) {
    u32 count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < count; ++i) {
        ZString name = get_str(r_u32(ptr_, remaining_));
        u32 ww = r_u32(ptr_, remaining_);
        u32 depth = r_u32(ptr_, remaining_);
        ZVector<Node *> words;
        words.reserve(depth);
        for (u32 j = 0; j < depth; ++j) {
            u32 nid = r_u32(ptr_, remaining_);
            words.push_back(get_node(nid));
        }
        auto mem = ZUniquePtr<Memory>(new Memory(std::move(name), ww, std::move(words)));
        mod.add_memory(std::move(mem));
    }
}

void NetlistReader::read_interfaces(Module &mod) {
    u32 count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < count; ++i) {
        ZString name = get_str(r_u32(ptr_, remaining_));
        auto intf = ZUniquePtr<Interface>(new Interface(std::move(name)));

        u32 sig_count = r_u32(ptr_, remaining_);
        for (u32 j = 0; j < sig_count; ++j) {
            ZString sn = get_str(r_u32(ptr_, remaining_));
            Node *sn_node = get_node(r_u32(ptr_, remaining_));
            intf->add_signal(sn, sn_node);
        }

        u32 mp_count = r_u32(ptr_, remaining_);
        for (u32 j = 0; j < mp_count; ++j) {
            ZString mp_name = get_str(r_u32(ptr_, remaining_));
            u32 dir_count = r_u32(ptr_, remaining_);
            Modport mp;
            mp.name = mp_name;
            for (u32 k = 0; k < dir_count; ++k) {
                ZString dn = get_str(r_u32(ptr_, remaining_));
                auto dir = static_cast<PortDir>(r_u8(ptr_, remaining_));
                mp.directions[dn] = dir;
            }
            intf->add_modport(std::move(mp_name), std::move(mp));
        }

        intfs_.push_back(intf.get());
        mod.add_interface(std::move(intf));
    }
}

void NetlistReader::read_interface_instances(Module &mod) {
    u32 count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < count; ++i) {
        ZString name = get_str(r_u32(ptr_, remaining_));
        u32 type_id = r_u32(ptr_, remaining_);
        auto *intf_type = get_intf(type_id);

        auto inst = ZUniquePtr<InterfaceInstance>(
            new InterfaceInstance(std::move(name), intf_type));

        u32 conn_count = r_u32(ptr_, remaining_);
        for (u32 j = 0; j < conn_count; ++j) {
            ZString cn = get_str(r_u32(ptr_, remaining_));
            Node *cn_node = get_node(r_u32(ptr_, remaining_));
            inst->connect(cn, cn_node);
        }

        mod.add_interface_instance(std::move(inst));
    }
}

void NetlistReader::read_module_meta(Module &mod) {
    // Name already consumed by read_module_full — start with ports

    // Ports
    u32 port_count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < port_count; ++i) {
        ZString pn = get_str(r_u32(ptr_, remaining_));
        Node *pn_node = get_node(r_u32(ptr_, remaining_));
        auto dir = static_cast<PortDir>(r_u8(ptr_, remaining_));
        mod.add_port(pn, pn_node, dir);
    }

    // Initial events
    u32 ev_count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < ev_count; ++i) {
        Time at = r_u64(ptr_, remaining_);
        Node *target = get_node(r_u32(ptr_, remaining_));
        SimValue sv = read_sv();
        mod.initial_events.push_back({at, target, std::move(sv)});
    }

    // Scheduled evals
    u32 se_count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < se_count; ++i) {
        Time at = r_u64(ptr_, remaining_);
        PrimBase *p = get_prim(r_u32(ptr_, remaining_));
        if (p) mod.schedule_eval_at(p, at);
    }

    // Monitor entries
    u32 mon_count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < mon_count; ++i) {
        ZString fmt = get_str(r_u32(ptr_, remaining_));
        u32 ac = r_u32(ptr_, remaining_);
        ZVector<Node *> args;
        args.reserve(ac);
        for (u32 j = 0; j < ac; ++j)
            args.push_back(get_node(r_u32(ptr_, remaining_)));
        mod.add_monitor(std::move(fmt), std::move(args));
    }

    // Strobe entries
    u32 str_count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < str_count; ++i) {
        ZString fmt = get_str(r_u32(ptr_, remaining_));
        u32 ac = r_u32(ptr_, remaining_);
        ZVector<Node *> args;
        args.reserve(ac);
        for (u32 j = 0; j < ac; ++j)
            args.push_back(get_node(r_u32(ptr_, remaining_)));
        mod.add_strobe(std::move(fmt), std::move(args));
    }

    // Time prims
    u32 tp_count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < tp_count; ++i) {
        PrimBase *p = get_prim(r_u32(ptr_, remaining_));
        if (p) mod.add_time_prim(p);
    }

    // Dumpvars requests
    u32 dv_count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < dv_count; ++i) {
        int level = static_cast<int>(r_u32(ptr_, remaining_));
        ZString scope = get_str(r_u32(ptr_, remaining_));
        mod.add_dumpvars(level, scope);
    }

    // Dump toggles
    u32 dt_count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < dt_count; ++i) {
        Time at = r_u64(ptr_, remaining_);
        bool en = r_u8(ptr_, remaining_) != 0;
        mod.add_dump_toggle(at, en);
    }

    // Misc flags
    mod.set_dump_enabled(r_u8(ptr_, remaining_) != 0);
    if (r_u8(ptr_, remaining_) != 0) mod.set_finish();
}

ZUniquePtr<Module> NetlistReader::read() {
    if (!valid_) return nullptr;
    if (!read_header()) return nullptr;
    read_string_table();
    return read_module_full();
}

ZUniquePtr<Module> NetlistReader::read_module_full() {
    // Read module name (first field in module entry)
    u32 name_idx = r_u32(ptr_, remaining_);
    ZString mod_name = get_str(name_idx);
    auto mod = ZUniquePtr<Module>(new Module(mod_name));

    // Read nodes for THIS module (before meta, which references them)
    read_nodes(*mod);

    // Read prims for THIS module (before meta)
    read_prims(*mod);
    reconnect_prims(*mod);
    apply_prims_extra(*mod);

    // Read memories, interfaces, instances (before meta)
    read_memories(*mod);
    read_interfaces(*mod);
    read_interface_instances(*mod);

    // Read metadata (ports, events, monitors, ...)
    read_module_meta(*mod);

    // Submodules
    u32 sub_count = r_u32(ptr_, remaining_);
    for (u32 i = 0; i < sub_count; ++i) {
        auto sub = read_module_full();
        if (sub) mod->add_submodule(std::move(sub));
    }

    return mod;
}

// ============================================================================
// 顶层 API
// ============================================================================

void dump_netlist(const Module &top, const ZString &path) {
    NetlistWriter writer(top);
    if (!writer.write_to_file(path)) {
        ZLOG_ERROR("Failed to dump netlist to {}", path);
    }
}

ZUniquePtr<Module> load_netlist(const ZString &path) {
    NetlistReader reader(path);
    return reader.read();
}

} // namespace xsim
