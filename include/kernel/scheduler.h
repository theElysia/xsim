/**
 * @file scheduler.h
 * @brief 调度器 — 主仿真循环
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 主循环:
 *   1. 若 strata 为空 → 从时序轮拉取下一批 future 事件
 *   2. 处理 active 队列（eval → 可能产生新事件入 active/future）
 *   3. promote inactive → active
 *   4. promote nba → active
 *   5. 若 strata 仍空 → 推进时间，回到 1
 *   6. 否则 → delta cycle + 1，回到 2
 *   7. 重复直到 $finish 或无事件
 *
 * 使用方法:
 *   Scheduler sched;
 *   sched.init_signals(top_module);     // 初始求值
 *   sched.schedule_update(node, val, 0); // 外部激励
 *   sched.run();                         // 运行仿真
 */
#pragma once

#include "kernel/stratified_queue.h"
#include "kernel/timing_wheel.h"


#ifndef XSIM_PROFILE
#define XSIM_PROFILE
#endif

namespace xsim {

class Module;

class Scheduler {
public:
    /// @param wheel_gran 时间轮粒度 (fs/tick, 默认 1ps=1000)
    explicit Scheduler(u64 wheel_gran = 1000)
        : timing_wheel_(wheel_gran), wheel_gran_(wheel_gran) {}

    /// 时间步回调: 每次推进时间后调用
    void set_time_callback(ZFunction<void(Time)> cb) { time_cb_ = std::move(cb); }

    // ---- 事件调度 ----

    /// 调度原语求值（延迟 = 0 → 入 active；> 0 → 入时序轮）
    void schedule_eval(PrimBase *prim, Time delay = 0);

    /// 调度节点值更新
    void schedule_update(Node *target, const SimValue &val,
                         u32 msb, u32 lsb, Time delay);

    /// 调度 $finish
    void schedule_finish(Time delay = 0);

    // ---- Monitor ----

    struct MonitorEntry {
        ZString format;
        ZVector<Node *> args;
        ZVector<SimValue> last_values;
        bool first = true;
    };
    void add_monitor(ZString format, ZVector<Node *> args)
    {
        monitors_.push_back({std::move(format), std::move(args), {}, true});
    }
    void check_monitors();

    // ---- 主循环 ----

    /// 运行仿真（阻塞，直到 finish 或无事件）
    void run();

    // ---- 初始 ----

    /// 初始化: 对模块内所有原语做一轮求值（建立初始状态）
    void init_design(Module &top);

    /// @brief 重置调度器状态（保留已注册的模块结构）
    /// 清空所有队列、时间轮、监视器，允许重新 init_design + run
    void reset();

    // ---- 状态 ----

    Time current_time() const { return current_time_; }
    u64 delta_count() const { return delta_count_; }
    bool finished() const { return finished_; }

/// 输出性能分析报告
#ifdef XSIM_PROFILE
    static void dump_profile();
#endif

private:
    /// 处理一个事件
    void process_event(const Event &e);

    /// 执行一轮 delta cycle
    /// @return true 表示还有事件待处理（同一时刻的下一 delta）
    bool delta_cycle();

    u64 wheel_gran_ = 1000;                ///< 时间轮粒度 (reset 时保留)
    TimingWheel timing_wheel_;             ///< 未来事件
    StratifiedQueue strata_;               ///< 当前时刻的 delta 队列
    ZHashMap<Node *, Time> pending_until_; ///< 节点→被延迟到的时刻（惯性延迟取消用）
    ZVector<MonitorEntry> monitors_;       ///< $monitor 列表
    ZVector<MonitorEntry> strobes_;        ///< $strobe 列表 (单次, 每步清除)
    ZVector<PrimBase *> time_prims_;       ///< $time prim 实例（每时间步求值）

    struct DumpToggle {
        Time at;
        bool enable;
    };
    ZVector<DumpToggle> dump_toggles_; ///< 定时 dump 开关
    ZVector<Node *> finish_triggers_;  ///< edge-triggered $finish 输出 Node
    struct DisplayTrigger {
        Node *trig;
        ZString format;
        ZVector<Node *> args;
        bool fired = false;
    };
    ZVector<DisplayTrigger> display_triggers_; ///< edge-triggered $display
    Time current_time_ = 0;                    ///< 当前仿真时间（飞秒 fs）
    u64 delta_count_ = 0;                      ///< 总 delta 周期计数
    bool finished_ = false;                    ///< 仿真是否结束
    ZFunction<void(Time)> time_cb_;            ///< 时间步回调（VCD 等）
};

} // namespace xsim
