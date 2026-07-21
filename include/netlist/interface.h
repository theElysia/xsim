/**
 * @file interface.h
 * @brief Interface — SystemVerilog interface 数据结构
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-20
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * Interface 将一组信号打包，通过 modport 定义方向视图。
 * 展开为信号级连接，不在运行时保留 interface 层级。
 *
 * 结构:
 *   Interface (类型) → InterfaceInstance (实例) → 信号 Node
 *   Modport → 方向映射 (input/output/inout)
 */
#pragma once
#include "netlist/node.h"

namespace xsim {

// ============================================================================
// 端口方向 (与 module.h 中的 Port::Dir 共用)
// ============================================================================

enum class PortDir : u8 { kInput, kOutput, kInout };

// ============================================================================
// Modport — 方向视图
// ============================================================================

struct Modport {
    ZString name;
    ZHashMap<ZString, PortDir> directions;
};

// ============================================================================
// Interface — interface 类型定义
// ============================================================================

class Module; // 前向声明

class Interface {
public:
    explicit Interface(ZString name) : name_(std::move(name)) {}

    const ZString &name() const { return name_; }

    /// 添加 interface 信号
    void add_signal(const ZString &sig_name, Node *node) {
        signals_[sig_name] = node;
    }

    /// 查找信号
    Node *find_signal(const ZString &sig_name) const {
        auto it = signals_.find(sig_name);
        return (it != signals_.end()) ? it->second : nullptr;
    }

    const ZHashMap<ZString, Node *> &signals() const { return signals_; }

    /// 添加 modport
    void add_modport(const ZString &mp_name, Modport mp) {
        modports_[mp_name] = std::move(mp);
    }

    /// 查找 modport
    const Modport *find_modport(const ZString &mp_name) const {
        auto it = modports_.find(mp_name);
        return (it != modports_.end()) ? &it->second : nullptr;
    }

    const ZHashMap<ZString, Modport> &modports() const { return modports_; }

private:
    ZString name_;
    /// 信号名 → 信号 Node (Node 生命周期由所属 Module 管理)
    ZHashMap<ZString, Node *> signals_;
    /// modport 名 → 方向映射
    ZHashMap<ZString, Modport> modports_;
};

// ============================================================================
// InterfaceInstance — 具体的 interface 实例
// ============================================================================

class InterfaceInstance {
public:
    InterfaceInstance(ZString inst_name, Interface *type)
        : name_(std::move(inst_name)), type_(type) {}

    const ZString &name() const { return name_; }
    Interface *type() const { return type_; }

    /// 添加端口连接 (interface 端口连接, 如 intf.clk → external_clk_node)
    void connect(const ZString &sig_name, Node *ext_node) {
        connections_[sig_name] = ext_node;
    }

    /// 获取 interface 内信号对应的实际 Node
    Node *resolve(const ZString &sig_name) const {
        // 优先查外部连接, 再查 interface 内部信号
        auto cit = connections_.find(sig_name);
        if (cit != connections_.end()) return cit->second;
        return type_->find_signal(sig_name);
    }

    const ZHashMap<ZString, Node *> &connections() const { return connections_; }

private:
    ZString name_;
    Interface *type_;
    /// 外部连接: interface 信号名 → 外部 Node
    ZHashMap<ZString, Node *> connections_;
};

} // namespace xsim
