/**
 * @file prim_base.h
 * @brief 原语基类、延迟结构、Time 类型定义
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.2.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 */
#pragma once

#include "netlist/node.h"

namespace xsim {

// ============================================================================
// PrimType 枚举 — 用于网表序列化/反序列化的类型标识
// ============================================================================

enum class PrimType : u16 {
    // Logic gates (18)
    kAnd, kOr, kXor, kNot, kNand, kNor, kXnor, kBuf,
    kAndReduce, kOrReduce, kXorReduce, kNandReduce, kNorReduce, kXnorReduce,
    kLogicalAnd, kLogicalOr, kLogicalNot, kMux,
    // Arithmetic (9)
    kAdd, kSub, kMul, kDiv, kMod, kNegate,
    kShl, kShr, kAshr,
    // Compare (8)
    kEq, kNeq, kLt, kGt, kLte, kGte, kCaseEq, kCaseNeq,
    // Sequential (2)
    kDff, kLatch,
    // Convert (4)
    kRealtobits, kBitstoreal, kShortrealtobits, kBitstoshortreal,
    // Memory (5)
    kBitRead, kBitWrite, kConcat,
    kAddressRead, kAddressWrite,
    // System (6)
    kDisplay, kTime, kRandom, kFopen, kFdisplay, kFclose,
    kTotal
};

// ============================================================================
// 延迟结构
// ============================================================================

/// 原语传播延迟（pin-to-pin），时间单位为飞秒 fs
struct PrimDelay {
    Time rise = 0;      ///< 输出 0→1 延迟
    Time fall = 0;      ///< 输出 1→0 延迟
    Time turn_off = 0;  ///< 输出 →Z 延迟（三态门）

    static PrimDelay uniform(Time d) { return {d, d, d}; }
    static PrimDelay zero() { return {0, 0, 0}; }
};

// ============================================================================
// PrimBase
// ============================================================================

/**
 * @brief 所有内建原语的抽象基类
 *
 * eval() 由调度器在输入节点值变化时调用。
 * 子类负责: compute_output() 从输入计算新值。
 */
class PrimBase {
public:
    virtual ~PrimBase() = default;

    /// @brief 返回此原语的类型标识（用于序列化/工厂创建）
    virtual PrimType prim_type() const = 0;

    /// @brief 求值: 读取输入，计算输出，返回新值（不直接写 output_）
    /// @return 计算出的新输出值；若 output_ 为空则返回 width=0 的 SimValue
    virtual SimValue eval(Time now);

    /// @brief 检查各操作数是否满足要求
    virtual bool check() { return true; }

    // ---- 连接 ----

    /// @brief 预分配输入端口容量 (避免逐次 resize 导致 O(n²))
    void reserve_inputs(usize n) { inputs_.reserve(n); }

    void set_input(usize port, Node *node) {
        if (port >= inputs_.size()) inputs_.resize(port + 1, nullptr);
        inputs_[port] = node;
        if (node) node->add_fanout(this);
    }

    void set_output(Node *node) {
        output_ = node;
        if (node) node->add_driver(this);
    }

    Node *input(usize i) const { ZASSERT(i < inputs_.size()); return inputs_[i]; }
    usize input_count() const { return inputs_.size(); }
    Node *output() const { return output_; }

    // ---- 延迟 ----

    const PrimDelay &delay() const { return delay_; }
    void set_delay(const PrimDelay &d) { delay_ = d; }
    Time delay_for_transition(SimBit old_val, SimBit new_val) const;
    /// @brief 计算输出变化的传播延迟（取所有变化 bit 中的最大延迟）
    Time delay_for_output(const SimValue &old_val, const SimValue &new_val) const;

    /// NBA 标记: true 表示输出更新应走 NBA 队列 (always_ff <=)
    bool use_nba = false;

    /// 跳过 init_design 自动求值 (用于定时 $display 等)
    bool skip_init_eval = false;

    // ---- 序列化 (checkpoint) ----

    /// @brief 序列化子类特有状态到字节缓冲（默认空，有状态的子类覆写）
    virtual void serialize_extra(ZVector<u8> &out) const {}

    /// @brief 从字节缓冲反序列化子类特有状态
    /// @param data 输入数据指针，调用后推进到已读位置
    /// @param remaining 剩余字节数，调用后减少
    virtual void deserialize_extra(const u8 *&data, u32 &remaining) {}

    /// @brief 设置输入但不注册 fanout (供 PrimAddressWrite 和 checkpoint 加载用)
    void set_input_raw(usize port, Node *node) {
        if (port >= inputs_.size()) inputs_.resize(port + 1, nullptr);
        inputs_[port] = node;
    }

protected:
    /// 计算输出并将结果写入 output_ 节点
    bool drive_output(const SimValue &new_val, Time now);

    /// 子类实现: 从输入计算输出新值
    virtual SimValue compute_output() = 0;

    ZVector<Node *> inputs_;  ///< 输入节点列表
    Node *output_ = nullptr;  ///< 输出节点
    PrimDelay delay_;         ///< 传播延迟
};

} // namespace xsim
