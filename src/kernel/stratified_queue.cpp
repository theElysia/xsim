/**
 * @file stratified_queue.cpp
 * @brief 分层事件队列实现
 */
#include "kernel/stratified_queue.h"

namespace xsim {

ZVector<Event> StratifiedQueue::drain_active() {
    ZVector<Event> result;
    std::swap(result, active_);
    return result;
}

void StratifiedQueue::promote_inactive() {
    if (inactive_.empty()) return;
    active_.insert(active_.end(),
                   std::make_move_iterator(inactive_.begin()),
                   std::make_move_iterator(inactive_.end()));
    inactive_.clear();
}

void StratifiedQueue::promote_nba() {
    if (nba_.empty()) return;
    active_.insert(active_.end(),
                   std::make_move_iterator(nba_.begin()),
                   std::make_move_iterator(nba_.end()));
    nba_.clear();
}

} // namespace xsim
