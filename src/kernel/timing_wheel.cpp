/**
 * @file timing_wheel.cpp
 * @brief 三级分层时间轮实现 (内部 tick 粒度 1ps, 外部接口 fs)
 */
#include "kernel/timing_wheel.h"

namespace xsim {

// ============================================================================
// Schedule — O(1) 插入
// ============================================================================

void TimingWheel::schedule(Event&& e, Time when)
{
    Time tick = when / gran_;

    // Guard: 确保在 ps 粒度上是未来事件
    if (tick <= now_)
    {
        tick = now_ + 1;
        when = tick * gran_;
    }

    Time delta = tick - now_;

    if (delta < MAX_L1_RANGE)
    {
        u64 idx = tick & L1_MASK;
        if (l1_[idx].empty())
            set_l1_bit(idx);
        l1_[idx].push_back(std::move(e));
        ++l1_count_;
    } else if (delta < MAX_L2_RANGE)
    {
        u64 idx = (tick >> L2_SHIFT) & L2_MASK;
        if (l2_[idx].empty())
            set_l2_bit(idx);
        l2_[idx].push_back({when, std::move(e)});
        ++l2_count_;
    } else if (delta < MAX_L3_RANGE)
    {
        u64 idx = (tick >> L3_SHIFT) & L3_MASK;
        if (l3_[idx].empty())
            set_l3_bit(idx);
        l3_[idx].push_back({when, std::move(e)});
        ++l3_count_;
    } else
    {
        overflow_[when].push_back(std::move(e));
    }
}

// ============================================================================
// Next Batch — O(1) 摊还提取
// ============================================================================

ZVector<Event> TimingWheel::next_batch(Time &out_time)
{
    while (true)
    {
        // ---- 1. 在当前 L1 窗口中查找 ----
        if (l1_count_ > 0)
        {
            u64 start = 0;
            if (now_ >= l1_base_)
            {
                u64 off = now_ - l1_base_;
                if (off + 1 < L1_SIZE)
                    start = off + 1;
                else
                    start = L1_SIZE;
            }

            if (start < L1_SIZE)
            {
                i64 idx = find_next_bit(l1_bits_, L1_WORDS, start);
                if (idx >= 0)
                {
                    now_ = l1_base_ + u64(idx);
                    out_time = now_ * gran_; // tick → fs

                    l1_count_ -= l1_[idx].size();
                    clear_l1_bit(u64(idx));
                    ZVector<Event> batch;
                    batch.reserve(l1_[idx].size());
                    std::swap(batch, l1_[idx]);
                    return batch;
                }
            }
        }

        // ---- 2. L1 当前窗口无事件 → 推进窗口 ----
        l1_base_ += L1_SIZE;

        // ---- 3. Cascade L2 → L1 ----
        if (l2_count_ > 0)
        {
            u64 l2_start = (l1_base_ >> L2_SHIFT) & L2_MASK;
            i64 l2_idx = find_next_bit(l2_bits_, L2_WORDS, l2_start);
            if (l2_idx >= 0)
            {
                u64 advance = (u64(l2_idx) - l2_start) & L2_MASK;
                l1_base_ += advance * L1_SIZE;
                cascade_l2(u64(l2_idx));
                continue;
            }
        }

        // ---- 4. Cascade L3 → L2 ----
        if (l3_count_ > 0)
        {
            u64 l3_start = (l1_base_ >> L3_SHIFT) & L3_MASK;
            i64 l3_idx = find_next_bit(l3_bits_, L3_WORDS, l3_start);
            if (l3_idx >= 0)
            {
                cascade_l3(u64(l3_idx));
                u64 l2_idx = (l1_base_ >> L2_SHIFT) & L2_MASK;
                if (!l2_[l2_idx].empty())
                {
                    cascade_l2(l2_idx);
                    continue;
                }
                continue;
            }
        }

        // ---- 5. Overflow ----
        if (!overflow_.empty())
        {
            auto it = overflow_.begin();
            Time t_fs = it->first;
            Time t_tick = t_fs / gran_;

            if (t_tick - now_ < MAX_L3_RANGE)
            {
                auto entries = std::move(it->second);
                overflow_.erase(it);
                for (auto &ev : entries)
                    schedule(std::move(ev), t_fs);
                continue;
            }

            out_time = t_fs;
            now_ = t_tick;
            l1_base_ = (t_tick / L1_SIZE) * L1_SIZE;
            auto batch = std::move(it->second);
            overflow_.erase(it);
            return batch;
        }

        // ---- 6. 完全空 ----
        out_time = 0;
        return {};
    }
}

// ============================================================================
// Cascade
// ============================================================================

void TimingWheel::cascade_l2(u64 l2_idx)
{
    auto &bucket = l2_[l2_idx];
    ZVector<Entry> remaining;

    Time win_start = l1_base_;
    Time win_end = l1_base_ + L1_SIZE;

    for (auto &entry : bucket)
    {
        Time t_tick = entry.time / gran_; // fs → tick
        if (t_tick >= win_start && t_tick < win_end)
        {
            u64 l1_idx = t_tick & L1_MASK;
            if (l1_[l1_idx].empty())
                set_l1_bit(l1_idx);
            l1_[l1_idx].push_back(std::move(entry.event));
            ++l1_count_;
        } else
        {
            remaining.push_back(std::move(entry));
        }
    }

    u64 moved = bucket.size() - remaining.size();
    l2_count_ -= moved;

    if (remaining.empty())
    {
        bucket.clear();
        clear_l2_bit(l2_idx);
    } else
    {
        bucket = std::move(remaining);
    }
}

void TimingWheel::cascade_l3(u64 l3_idx)
{
    auto &bucket = l3_[l3_idx];
    ZVector<Entry> remaining;

    Time epoch_start = (l1_base_ >> L3_SHIFT) << L3_SHIFT;
    Time epoch_end = epoch_start + MAX_L2_RANGE;

    for (auto &entry : bucket)
    {
        Time t_tick = entry.time / gran_;
        if (t_tick >= epoch_start && t_tick < epoch_end)
        {
            u64 l2_idx = (t_tick >> L2_SHIFT) & L2_MASK;
            if (l2_[l2_idx].empty())
                set_l2_bit(l2_idx);
            l2_[l2_idx].push_back(std::move(entry));
            ++l2_count_;
        } else
        {
            remaining.push_back(std::move(entry));
        }
    }

    u64 moved = bucket.size() - remaining.size();
    l3_count_ -= moved;

    if (remaining.empty())
    {
        bucket.clear();
        clear_l3_bit(l3_idx);
    } else
    {
        bucket = std::move(remaining);
    }
}

// ============================================================================
// 查询
// ============================================================================

bool TimingWheel::empty() const
{
    return l1_count_ == 0 && l2_count_ == 0 && l3_count_ == 0 && overflow_.empty();
}

Time TimingWheel::next_time() const
{
    if (empty())
        return 0;

    if (l1_count_ > 0)
    {
        u64 start = (now_ >= l1_base_) ? (now_ - l1_base_ + 1) : 0;
        if (start < L1_SIZE)
        {
            i64 idx = find_next_bit(l1_bits_, L1_WORDS, start);
            if (idx >= 0)
            {
                ZASSERT(!l1_[idx].empty());
                return (l1_base_ + u64(idx)) * gran_; // 精确 fs 时间
            }
        }
    }

    if (!overflow_.empty())
        return overflow_.begin()->first;

    return l1_base_ + L1_SIZE * gran_; // tick → fs (近似)
}

// ============================================================================
// Bitset 工具
// ============================================================================

i64 TimingWheel::find_next_bit(const u64 *bits, u64 n_words, u64 start)
{
    u64 word_idx = start / 64;
    u64 bit_idx = start % 64;

    if (word_idx >= n_words)
        return -1;

    u64 word = bits[word_idx] >> bit_idx;
    if (word)
        return i64(start + __builtin_ctzll((unsigned long long)word));

    for (u64 i = word_idx + 1; i < n_words; ++i)
    {
        if (bits[i])
            return i64(i * 64 + __builtin_ctzll((unsigned long long)bits[i]));
    }

    return -1;
}

} // namespace xsim
