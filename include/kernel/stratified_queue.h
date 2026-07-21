/**
 * @file stratified_queue.h
 * @brief IEEE 1364 分层事件队列（delta cycle 内）
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 4 个 stratum（FIFO），按 IEEE 1364 §5.3 顺序处理:
 *   Active → Inactive → NBA → Monitor
 *
 * 处理流程:
 *   1. drain_active() → 执行所有 active 事件
 *   2. promote_inactive() → 将 inactive 事件移入 active
 *   3. 若 active 有事件 → 回到步骤 1
 *   4. promote_nba() → 将 NBA 事件移入 active
 *   5. 若 active 有事件 → 回到步骤 1
 *   6. 否则 delta cycle 结束
 */
#pragma once

#include "kernel/event.h"

namespace xsim {

class StratifiedQueue {
public:
    // ---- 入队 ----

    void push_active(Event&& e) { active_.push_back(std::move(e)); }
    void push_inactive(Event&& e) { inactive_.push_back(std::move(e)); }
    void push_nba(Event&& e) { nba_.push_back(std::move(e)); }

    // ---- 查询 ----

    /// 是否有任何未处理事件
    bool has_events() const
    {
        return !active_.empty() || !inactive_.empty() || !nba_.empty();
    }

    bool active_empty() const { return active_.empty(); }
    bool inactive_empty() const { return inactive_.empty(); }
    bool nba_empty() const { return nba_.empty(); }

    // ---- 排空 & 提升 ----

    /// 取出所有 active 事件（清空 active 队列）
    ZVector<Event> drain_active();

    /// 将 inactive 队列的 #0 延迟事件移入 active
    void promote_inactive();

    /// 将 NBA 队列事件移入 active
    void promote_nba();

private:
    ZVector<Event> active_;   ///< Active 层: 立即执行的求值/更新
    ZVector<Event> inactive_; ///< Inactive 层: #0 延迟事件
    ZVector<Event> nba_;      ///< NBA 层: 非阻塞赋值
    // 注: Monitor 层在调度器中作为回调处理，不需要独立队列
};

} // namespace xsim
