/**
 * @file scheduler.cpp
 * @brief 调度器实现 — 主仿真循环
 */
#include "kernel/scheduler.h"
#include "netlist/module.h"
#include "prim/prim_base.h"
#include "prim/prim_display.h"

#ifdef XSIM_PROFILE
#include <chrono>
#endif

namespace xsim {

// 当前仿真时间 / VCD 开关 — PrimTime/PrimDumpCtrl 访问
Time g_sim_time = 0;
bool g_dump_enabled = true;

#ifdef XSIM_PROFILE
// ---- Profiler ----
using Clock = std::chrono::high_resolution_clock;
struct Profile {
    i64 eval_ns = 0;    // prim->eval() + compute_output
    i64 fanout_ns = 0;  // fanout 遍历 + schedule_eval
    i64 drain_ns = 0;   // drain_active()
    i64 push_ns = 0;    // push_active / schedule_eval 分配
    i64 promote_ns = 0; // promote_inactive/nba
    i64 wheel_ns = 0;   // timing wheel next_batch
    u64 n_delta = 0;
    u64 n_eval = 0;
    u64 n_update = 0;
    u64 n_fanout_calls = 0; // schedule_eval 总调用次数
    ZVector<i64> n_prims;
    ZVector<i64> prims_ns;
    Profile() : n_prims((i32)PrimType::kTotal, 0), prims_ns((i32)PrimType::kTotal, 0) {}
    void dump()
    {
        auto ms = [](i64 ns) { return ns / 1'000'000.0; };
        printf("--- Profile ---\n");
        printf("  delta cycles:  %llu\n", (unsigned long long)n_delta);
        printf("  eval events:   %llu\n", (unsigned long long)n_eval);
        printf("  update events: %llu\n", (unsigned long long)n_update);
        printf("  fanout calls:  %llu\n", (unsigned long long)n_fanout_calls);
        printf("  eval      : %8.1f ms\n", ms(eval_ns));
        printf("  fanout    : %8.1f ms\n", ms(fanout_ns));
        printf("  drain     : %8.1f ms\n", ms(drain_ns));
        printf("  push/alloc: %8.1f ms\n", ms(push_ns));
        printf("  promote   : %8.1f ms\n", ms(promote_ns));
        printf("  wheel     : %8.1f ms\n", ms(wheel_ns));
        for (i32 i = 0; i < (i32)PrimType::kTotal; i++)
            printf("primtype %d, count %ld, time :%8.lf ms\n", i, n_prims[i], ms(prims_ns[i]));
    }
};
static Profile g_profile;
void Scheduler::dump_profile() { g_profile.dump(); }
#endif

// ============================================================================
// 事件调度
// ============================================================================

void Scheduler::schedule_eval(PrimBase *prim, Time delay)
{
#ifdef XSIM_PROFILE
    auto t0 = Clock::now();
    g_profile.n_fanout_calls++;
#endif
    Event e = Event::make_eval(prim);
    if (delay == 0)
    {
        strata_.push_active(std::move(e));
    } else
    {
        timing_wheel_.schedule(std::move(e), current_time_ + delay);
    }
#ifdef XSIM_PROFILE
    g_profile.push_ns += (Clock::now() - t0).count();
#endif
}

void Scheduler::schedule_update(Node *target, const SimValue &val,
                                u32 msb, u32 lsb, Time delay)
{
    Event e = Event::make_update(target, val, msb, lsb);
    if (delay == 0)
    {
        strata_.push_active(std::move(e));
    } else
    {
        timing_wheel_.schedule(std::move(e), current_time_ + delay);
    }
}

void Scheduler::schedule_finish(Time delay)
{
    Event e = Event::make_finish();
    if (delay == 0)
    {
        strata_.push_active(std::move(e));
    } else
    {
        timing_wheel_.schedule(std::move(e), current_time_ + delay);
    }
}

// ============================================================================
// 事件处理
// ============================================================================

void Scheduler::process_event(const Event &e)
{
#ifdef XSIM_PROFILE
    auto t_start = Clock::now();
#endif
    switch (e.type)
    {
    case Event::Type::kEval: {
        ZASSERT(e.prim());
#ifdef XSIM_PROFILE
        g_profile.n_eval++;
#endif
        Node *out = e.prim()->output();

        if (!out)
        {
            (void)e.prim()->eval(current_time_);
            break;
        }

        const SimValue &old_val = out->value();
#ifdef XSIM_PROFILE
        auto t_eval_start = Clock::now();
#endif
        SimValue new_val = e.prim()->eval(current_time_);
#ifdef XSIM_PROFILE
        auto t1 = (Clock::now() - t_eval_start).count();
#endif
#ifdef XSIM_PROFILE
        g_profile.eval_ns += t1;
#endif
#ifdef XSIM_PROFILE
        g_profile.n_prims[(i32)e.prim()->prim_type()]++;
#endif
#ifdef XSIM_PROFILE
        g_profile.prims_ns[(i32)e.prim()->prim_type()] += t1;
#endif

        if (new_val.eq(old_val))
            break; // 无变化

        Time delay = e.prim()->delay_for_output(old_val, new_val);

        if (delay > 0)
        {
            // 惯性延迟: 取消旧 pending，调度新的延迟更新
            pending_until_[out] = current_time_ + delay;
            Event upd = Event::make_update(out, new_val,
                                           out->width() - 1, 0);
            timing_wheel_.schedule(std::move(upd), current_time_ + delay);
        } else if (e.prim()->use_nba)
        {
            // NBA: 将更新推入 NBA 队列而非立即传播
            Event nba_ev = Event::make_update(out, new_val,
                                              out->width() - 1, 0);
            strata_.push_nba(std::move(nba_ev));
        } else
        {
            // 零延迟: 立即更新 + 扇出
#ifdef XSIM_PROFILE
            auto t_fanout_start = Clock::now();
#endif
            bool changed = out->update_value(new_val);
            if (changed)
            {
                for (auto *fanout_prim : out->fanouts())
                    schedule_eval(fanout_prim, 0);
            }
#ifdef XSIM_PROFILE
            g_profile.fanout_ns += (Clock::now() - t_fanout_start).count();
#endif
        }
        break;
    }
    case Event::Type::kUpdate: {
#ifdef XSIM_PROFILE
        g_profile.n_update++;
#endif
        ZASSERT(e.target());

        // 惯性延迟取消检查: 如果这不是最近一次调度的更新, 跳过
        auto it = pending_until_.find(e.target());
        if (it != pending_until_.end())
        {
            if (it->second != current_time_)
                break;                // 过期事件
            pending_until_.erase(it); // 匹配 → 应用并移除
        }

        if (e.value.width() == e.target()->width() &&
            e.target_msb == e.target()->width() - 1 && e.target_lsb == 0)
        {
            bool changed = e.target()->update_value(e.value);
            if (changed)
            {
                for (auto *fanout_prim : e.target()->fanouts())
                {
                    schedule_eval(fanout_prim, 0);
                }
            }
        }
        break;
    }
    case Event::Type::kFinish:
        finished_ = true;
        break;
    }
}

// ============================================================================
// Delta Cycle
// ============================================================================

bool Scheduler::delta_cycle()
{
    // 1. 处理 active
#ifdef XSIM_PROFILE
    auto t0 = Clock::now();
#endif
    ZVector<Event> batch = strata_.drain_active();
#ifdef XSIM_PROFILE
    g_profile.drain_ns += (Clock::now() - t0).count();
#endif
    if (!batch.empty())
    {
        for (const auto &e : batch)
            process_event(e);
        ++delta_count_;
#ifdef XSIM_PROFILE
        g_profile.n_delta++;
#endif
        return !finished_ || strata_.has_events();
    }

    // 2. Active 为空 → promote inactive
#ifdef XSIM_PROFILE
    t0 = Clock::now();
#endif
    strata_.promote_inactive();
#ifdef XSIM_PROFILE
    g_profile.promote_ns += (Clock::now() - t0).count();
#endif
    if (!strata_.active_empty())
        return true;

    // 3. 仍空 → promote NBA
#ifdef XSIM_PROFILE
    t0 = Clock::now();
#endif
    strata_.promote_nba();
#ifdef XSIM_PROFILE
    g_profile.promote_ns += (Clock::now() - t0).count();
#endif
    if (!strata_.active_empty())
        return true;

    // 4. 所有 strata 空 → delta cycle 结束
    return false;
}

// ============================================================================
// 主循环
// ============================================================================

void Scheduler::run()
{
    while (!finished_)
    {
        if (!strata_.has_events())
        {
            if (timing_wheel_.empty())
                break;
#ifdef XSIM_PROFILE
            auto t0 = Clock::now();
#endif
            Time next_t;
            ZVector<Event> batch = timing_wheel_.next_batch(next_t);
#ifdef XSIM_PROFILE
            g_profile.wheel_ns += (Clock::now() - t0).count();
#endif
            current_time_ = next_t;
            g_sim_time = current_time_;
            // 应用定时 dump 开关
            for (auto &dt : dump_toggles_)
                if (dt.at == current_time_)
                    g_dump_enabled = dt.enable;
            // 重新求值时间依赖型 prim ($time)
            for (auto *tp : time_prims_)
                schedule_eval(tp, 0);
            for (auto &e : batch)
            {
                strata_.push_active(std::move(e));
            }
        }
        // delta cycles 直到当前时刻无事可做
        while (delta_cycle()) {}
        // 检查 edge-triggered $finish 触发器
        for (Node *ft : finish_triggers_)
        {
            if (ft->value().word_val(0) != 0 && ft->value().word_valX(0) == 0)
            {
                schedule_finish(0);
                break;
            }
        }
        // 检查 edge-triggered $display 触发器 (只在首次触发的时刻打印)
        for (auto &dt : display_triggers_)
        {
            if (!dt.fired && dt.trig->value().word_val(0) != 0 &&
                dt.trig->value().word_valX(0) == 0)
            {
                ZString text = format_display(dt.format, dt.args);
                std::printf("%s\n", text.c_str());
                dt.fired = true;
            }
        }
        check_monitors(); // 每个时间步结束时检查
        if (time_cb_ && current_time_ > 0)
            time_cb_(current_time_);
    }
}

void Scheduler::check_monitors()
{
    for (auto &m : monitors_)
    {
        bool changed = m.first;
        for (usize i = 0; i < m.args.size(); ++i)
        {
            const SimValue &cur = m.args[i]->value();
            if (i >= m.last_values.size() || !cur.eq(m.last_values[i]))
            {
                changed = true;
                if (i >= m.last_values.size())
                    m.last_values.push_back(cur);
                else
                    m.last_values[i] = cur;
            }
        }
        if (changed)
        {
            ZString text = format_display(m.format, m.args);
            std::printf("%s\n", text.c_str());
            m.first = false;
        }
    }

    // $strobe: 打印并清除
    for (auto &s : strobes_)
    {
        ZString text = format_display(s.format, s.args);
        std::printf("%s\n", text.c_str());
    }
    strobes_.clear();

    std::fflush(stdout);
}

// ============================================================================
// 重置
// ============================================================================

void Scheduler::reset()
{
    timing_wheel_ = TimingWheel{wheel_gran_};
    strata_ = StratifiedQueue{};
    pending_until_.clear();
    monitors_.clear();
    strobes_.clear();
    time_prims_.clear();
    dump_toggles_.clear();
    finish_triggers_.clear();
    display_triggers_.clear();
    current_time_ = 0;
    delta_count_ = 0;
    finished_ = false;
    g_sim_time = 0;
    g_dump_enabled = true;
}

// ============================================================================
// 初始化
// ============================================================================

void Scheduler::init_design(Module &top)
{
    // 处理 initial 定时事件
    for (auto &ev : top.initial_events)
    {
        if (!ev.target)
        {
            schedule_finish(ev.at);
        } else
        {
            schedule_update(ev.target, ev.value,
                            ev.target->width() - 1, 0, ev.at);
        }
    }
    // 对模块内所有原语做初始求值 (跳过 skip_init_eval 的)
    for (auto &prim : top.prims())
    {
        if (!prim->skip_init_eval)
            schedule_eval(prim.get(), 0);
    }
    // 定时 Prim 求值 (如定时 $display)
    for (auto &se : top.scheduled_evals())
    {
        schedule_eval(se.prim, se.at);
    }
    // 注册 $monitor / $time / dump 控制
    for (auto &me : top.monitor_entries())
    {
        add_monitor(me.format, me.args);
    }
    for (auto &se : top.strobe_entries())
    {
        strobes_.push_back({se.format, se.args});
    }
    for (auto *tp : top.time_prims())
    {
        time_prims_.push_back(tp);
    }
    for (auto *ft : top.finish_triggers())
    {
        finish_triggers_.push_back(ft);
    }
    for (auto &dt : top.display_triggers())
    {
        display_triggers_.push_back({dt.trig, dt.format, dt.args, false});
    }
    for (auto &dt : top.dump_toggles())
    {
        if (dt.at == 0)
            g_dump_enabled = dt.enable;
        else
            dump_toggles_.push_back({dt.at, dt.enable});
    }
    for (auto &sub : top.submodules())
    {
        init_design(*sub);
    }
    if (top.has_finish() && top.initial_events.empty())
    {
        schedule_finish(0);
    }
}

} // namespace xsim
