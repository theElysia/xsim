/**
 * @file timing_wheel.h
 * @brief 三级分层时间轮 — O(1) 插入/提取未来事件
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.3.0
 * @date 2026-07-20
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 内部单位:
 *   Time = u64 fs (飞秒, 最大精度)
 *   Wheel tick = 1000 fs = 1 ps (时间轮分桶粒度)
 *   用户 timescale → slang 转换为 fs → 时序轮按 tick 分桶
 *
 * 三级时间轮 + overflow map:
 *   L1: 4096 slot × 1ps = 4ns   覆盖（门延迟/时钟）
 *   L2: 1024 slot × 4ns = 4μs   覆盖（中长延迟）
 *   L3: 1024 slot × 4μs = 4ms   覆盖（极长延迟）
 *   溢出: ZTreeMap<Time, ZVector<Event>>（超出三级范围）
 *
 * 算法:
 *   - 插入: O(1) — 位移+掩码直接定位 slot
 *   - 提取: O(1) 摊还 — L1 命中直接返回; cascade 时按需将 L2→L1, L3→L2
 *   - 跳跃推进: 通过 bitset 跳过空 L1 slot，空窗时 cascade 下一级
 */
#pragma once

#include "kernel/event.h"

namespace xsim {

class TimingWheel {
public:
    /// @brief 构造时间轮
    /// @param gran 每个 tick 的 fs 数 (默认 1ps: 1000 fs/tick)
    explicit TimingWheel(u64 gran = 1000) : gran_(gran) {}

    /// @brief 在指定时刻调度一个事件
    /// @param e 事件
    /// @param when 绝对时间（飞秒 fs）
    void schedule(Event&& e, Time when);

    /// @brief 获取下一时间槽的全部事件
    /// @param out_time 输出参数，返回该批次的时间（飞秒 fs）
    /// @return 该时刻的所有事件；若无 future 事件则返回空 vector
    ZVector<Event> next_batch(Time &out_time);

    /// @brief 是否无待处理事件
    bool empty() const;

    /// @brief 下一个事件的时间（仅在非空时有效）
    Time next_time() const;

    u64 gran() const { return gran_; } ///< fs per wheel tick

private:
    // ========================================================================
    // 参数 (2 的幂，位运算零开销)
    // ========================================================================
    static constexpr u64 L1_BITS = 12, L1_SIZE = 1ull << L1_BITS; // 4096
    static constexpr u64 L2_BITS = 10, L2_SIZE = 1ull << L2_BITS; // 1024
    static constexpr u64 L3_BITS = 10, L3_SIZE = 1ull << L3_BITS; // 1024
    static constexpr u64 L1_MASK = L1_SIZE - 1;
    static constexpr u64 L2_MASK = L2_SIZE - 1;
    static constexpr u64 L3_MASK = L3_SIZE - 1;
    static constexpr u64 L2_SHIFT = L1_BITS;                         // 12
    static constexpr u64 L3_SHIFT = L1_BITS + L2_BITS;               // 22
    static constexpr u64 MAX_L1_RANGE = L1_SIZE;                     // 4096 ticks
    static constexpr u64 MAX_L2_RANGE = L1_SIZE * L2_SIZE;           // ~4M ticks
    static constexpr u64 MAX_L3_RANGE = L1_SIZE * L2_SIZE * L3_SIZE; ///< ~4G ticks

    // Bitset word counts
    static constexpr u64 L1_WORDS = L1_SIZE / 64; // 64
    static constexpr u64 L2_WORDS = L2_SIZE / 64; // 16
    static constexpr u64 L3_WORDS = L3_SIZE / 64; // 16

    // ========================================================================
    // 内部类型
    // ========================================================================

    /// @brief 时间轮内部条目：事件 + 其绝对调度时间（fs，cascade 时需要）
    struct Entry {
        Time time; ///< 绝对时间（飞秒 fs）
        Event event;
    };

    // ========================================================================
    // Bitset 操作
    // ========================================================================

    static i64 find_next_bit(const u64 *bits, u64 n_words, u64 start);

    void set_l1_bit(u64 idx) { l1_bits_[idx / 64] |= (1ull << (idx % 64)); }
    void clear_l1_bit(u64 idx) { l1_bits_[idx / 64] &= ~(1ull << (idx % 64)); }
    void set_l2_bit(u64 idx) { l2_bits_[idx / 64] |= (1ull << (idx % 64)); }
    void clear_l2_bit(u64 idx) { l2_bits_[idx / 64] &= ~(1ull << (idx % 64)); }
    void set_l3_bit(u64 idx) { l3_bits_[idx / 64] |= (1ull << (idx % 64)); }
    void clear_l3_bit(u64 idx) { l3_bits_[idx / 64] &= ~(1ull << (idx % 64)); }

    // ========================================================================
    // Cascade
    // ========================================================================

    void cascade_l2(u64 l2_idx);
    void cascade_l3(u64 l3_idx);

    // ========================================================================
    // 数据成员
    // ========================================================================

    ZVector<Event> l1_[L1_SIZE];
    ZVector<Entry> l2_[L2_SIZE];
    ZVector<Entry> l3_[L3_SIZE];
    ZTreeMap<Time, ZVector<Event>> overflow_;

    u64 l1_bits_[L1_WORDS]{};
    u64 l2_bits_[L2_WORDS]{};
    u64 l3_bits_[L3_WORDS]{};

    u64 l1_count_ = 0;
    u64 l2_count_ = 0;
    u64 l3_count_ = 0;

    u64 gran_ = 1000; ///< fs per wheel tick
    // now_ / l1_base_ 单位为 wheel tick
    Time now_ = 0;
    Time l1_base_ = 0;
};

} // namespace xsim
