/**
 * @file simulation.h
 * @brief Simulation — 仿真生命周期包装器
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-20
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 职责: 将 Module + Scheduler + VCD 封装为一个可重置、可克隆的仿真实例。
 *
 * 使用示例:
 * @code
 *   auto dut = Module::load("alu.xsim");
 *   Simulation sim(*dut);
 *   sim.set_signal("a", 5);
 *   sim.set_signal("b", 3);
 *   sim.run();
 *   u64 result = sim.get_signal("y");
 *
 *   // Fork 新仿真 (深拷贝网表, 全新调度器)
 *   Simulation sim2 = sim.fork();
 *   sim2.set_signal("a", 10);
 *   sim2.run();
 * @endcode
 */
#pragma once

#include "kernel/scheduler.h"
#include "netlist/module.h"
#include "output/vcd_writer.h"

namespace xsim {

class Simulation {
public:
    /// @brief 构造仿真实例 (非拥有模式: 外部管理 Module 生命周期)
    explicit Simulation(Module &design)
        : module_(&design), owns_module_(false) {}

    /// @brief 构造仿真实例 (拥有模式: Simulation 管理 Module 生命周期)
    explicit Simulation(ZUniquePtr<Module> design)
        : owned_(std::move(design)), module_(owned_.get()), owns_module_(true) {}

    // ---- 激励注入 ----

    /// @brief 设置指定信号的值 (在 init_design 之前调用)
    void set_signal(const ZString &name, u64 val, u64 valX = 0) {
        Node *n = module_->find_node(name);
        if (n) {
            n->value().set_all(val, valX);
            n->value().val = val;
#ifndef XSIM_VALUE_2
            n->value().valX = valX;
#endif
        }
    }

    /// @brief 查找信号节点
    Node *find_signal(const ZString &name) const {
        return module_->find_node(name);
    }

    /// @brief 读取信号值 (仿真结束后)
    u64 get_signal(const ZString &name) const {
        Node *n = module_->find_node(name);
        return n ? n->value().word_val(0) : 0;
    }

    /// @brief 读取信号完整值
    const SimValue &get_value(const ZString &name) const {
        static SimValue empty;
        Node *n = module_->find_node(name);
        return n ? n->value() : empty;
    }

    /// @brief 调度一个定时激励事件 (延迟 > 0 时)
    void schedule_update(Node *target, const SimValue &val, Time delay) {
        sched_.schedule_update(target, val,
                               target->width() - 1, 0, delay);
    }

    // ---- 生命周期 ----

    /// @brief 初始化并运行仿真至完成
    /// @param vcd 可选的 VCD 输出 (生命周期由调用者管理)
    void run(VcdWriter *vcd = nullptr) {
        sched_.reset();
        if (vcd) {
            sched_.set_time_callback([vcd](Time t) { vcd->dump_time(t); });
        }
        sched_.init_design(*module_);
        if (vcd) {
            vcd->write_header(module_->name());
            vcd->dump_initial();
            vcd->dump_time(0);
        }
        sched_.run();
    }

    /// @brief 重置调度器 (保留网表, 清除仿真状态)
    void reset() { sched_.reset(); }

    /// @brief 克隆: 深拷贝网表 + 全新调度器
    /// @return 独立的 Simulation 实例 (拥有模式)
    Simulation fork() const {
        auto cloned_mod = module_->clone();
        Simulation sim(std::move(cloned_mod));
        return sim;
    }

    // ---- 访问器 ----

    Module &module() { return *module_; }
    const Module &module() const { return *module_; }
    Scheduler &scheduler() { return sched_; }
    Time current_time() const { return sched_.current_time(); }
    u64 delta_count() const { return sched_.delta_count(); }

    // ---- 移动语义 ----

    Simulation(Simulation &&other) noexcept
        : owned_(std::move(other.owned_))
        , module_(other.owns_module_ ? owned_.get() : other.module_)
        , owns_module_(other.owns_module_)
        , sched_(std::move(other.sched_)) {
        other.module_ = nullptr;
        other.owns_module_ = false;
    }

    Simulation &operator=(Simulation &&other) noexcept {
        if (this != &other) {
            owned_ = std::move(other.owned_);
            module_ = other.owns_module_ ? owned_.get() : other.module_;
            owns_module_ = other.owns_module_;
            sched_ = std::move(other.sched_);
            other.module_ = nullptr;
            other.owns_module_ = false;
        }
        return *this;
    }

    // 禁止拷贝, 允许移动
    Simulation(const Simulation &) = delete;
    Simulation &operator=(const Simulation &) = delete;

private:
    ZUniquePtr<Module> owned_;   ///< 拥有模式下的模块所有权
    Module *module_ = nullptr;   ///< 当前模块 (owned_ 或外部)
    bool owns_module_ = false;
    Scheduler sched_;
};

} // namespace xsim
