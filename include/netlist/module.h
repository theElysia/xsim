/**
 * @file module.h
 * @brief Module — 设计层次容器
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * Module 是网表的基本组织单元，对应 Verilog module。
 * 持有: 节点列表、原语列表、子模块列表、端口映射。
 *
 * 信号生命周期: 所有 Node 和 PrimBase 由 Module 统一管理。
 * 使用 unique_ptr 确保所有权清晰。
 */
#pragma once

#include "netlist/node.h"
#include "netlist/memory.h"
#include "netlist/interface.h"
#include "prim/prim_base.h"

namespace xsim {

/**
 * @brief 端口描述
 *
 * 将模块内信号映射到外部端口名。
 */
struct Port {
    ZString name;        ///< 端口名称
    Node *node = nullptr; ///< 内部节点 (interface 端口时为 nullptr)
    PortDir direction = PortDir::kInput;

    /// Interface 端口
    InterfaceInstance *intf = nullptr;
    ZString modport;     ///< modport 名称 (空 = 无 modport)
    bool is_interface() const { return intf != nullptr; }
};

/**
 * @brief 设计模块
 *
 * 对应一个 Verilog module 实例（或顶级模块）。
 * 拥有内部的 Node 和 PrimBase 生命周期。
 */
class Module {
public:
    explicit Module(ZString name);
    virtual ~Module() = default;

    // ---- 属性 ----

    const ZString &name() const { return name_; }

    // ---- 节点管理 ----

    /// 创建新的内部节点
    Node *create_node(ZString node_name, u32 width,
                      NodeType ntype = NodeType::kWire,
                      VarType vtype = VarType::kLogic);

    /// 遍历所有节点
    const ZVector<ZUniquePtr<Node>> &nodes() const { return nodes_; }

    /// 按名称查找节点（可能返回 nullptr）
    Node *find_node(const ZString &node_name) const;

    // ---- 原语管理 ----

    /// @brief 创建原语实例并添加到模块
    /// @return 原语指针（生命周期由 Module 管理）
    template <typename PrimT, typename... Args>
    PrimT *create_prim(Args &&...args) {
        auto p = ZUniquePtr<PrimT>(new PrimT(std::forward<Args>(args)...));
        PrimT *ptr = p.get();
        prims_.push_back(std::move(p));
        return ptr;
    }

    const ZVector<ZUniquePtr<PrimBase>> &prims() const { return prims_; }

    /// 直接添加已创建的原语（checkpoint 加载用）
    void add_prim(ZUniquePtr<PrimBase> p) { prims_.push_back(std::move(p)); }

    // ---- 子模块 ----

    /// 添加子模块实例
    void add_submodule(ZUniquePtr<Module> sub);

    const ZVector<ZUniquePtr<Module>> &submodules() const { return submodules_; }

    // ---- 端口 ----

    /// 添加端口（将内部节点暴露为模块端口）
    void add_port(const ZString &port_name, Node *node, PortDir dir);

    const ZVector<Port> &ports() const { return ports_; }

    /// 查找端口
    const Port *find_port(const ZString &port_name) const;

    // ---- Memory ----
    Memory *create_memory(const ZString &mem_name, u32 word_width, u32 depth);
    const ZVector<ZUniquePtr<Memory>> &memories() const { return memories_; }

    /// 直接添加已创建的内存（checkpoint 加载用）
    void add_memory(ZUniquePtr<Memory> mem) { memories_.push_back(std::move(mem)); }

    // ---- 优化 ----
    /// 网表优化: 消除冗余 Buf + 死节点 + 常数折叠
    /// @return 消除的 Buf 数量
    int optimize();

    // ---- Checkpoint ----

    /// @brief 深拷贝整棵模块树（含子模块）
    /// @return 独立副本，所有 Node/Prim/Memory 指针均重新分配
    ZUniquePtr<Module> clone() const;

    /// @brief 保存网表到文件（checkpoint）
    void save(const ZString &path) const;

    /// @brief 从文件加载网表
    static ZUniquePtr<Module> load(const ZString &path);

    // ---- 仿真控制 ----
    bool has_finish() const { return has_finish_; }
    void set_finish() { has_finish_ = true; }

    /// 初始块定时事件: 编译阶段记录，调度阶段执行
    struct TimedUpdate {
        Time at;
        Node *target;
        SimValue value;
    };
    ZVector<TimedUpdate> initial_events;
    Time initial_time_offset = 0;

    /// 定时 Prim 求值 (用于 $display 等)
    struct ScheduledEval {
        Time at;
        PrimBase *prim;
    };
    void schedule_eval_at(PrimBase *prim, Time at) {
        scheduled_evals_.push_back({at, prim});
    }
    const ZVector<ScheduledEval> &scheduled_evals() const { return scheduled_evals_; }

    /// $monitor 条目
    struct MonitorEntry {
        ZString format;
        ZVector<Node *> args;
    };
    void add_monitor(ZString fmt, ZVector<Node *> a) {
        monitor_entries_.push_back({std::move(fmt), std::move(a)});
    }
    const ZVector<MonitorEntry> &monitor_entries() const { return monitor_entries_; }

    /// $strobe 条目 (单次, 时间步结束时打印)
    void add_strobe(ZString fmt, ZVector<Node *> a) {
        strobe_entries_.push_back({std::move(fmt), std::move(a)});
    }
    const ZVector<MonitorEntry> &strobe_entries() const { return strobe_entries_; }
    void clear_strobes() { strobe_entries_.clear(); }

    /// Finish 触发器 (edge-triggered $finish 的输出 Node)
    void add_finish_trigger(Node *n) { finish_triggers_.push_back(n); }
    const ZVector<Node *> &finish_triggers() const { return finish_triggers_; }

    /// Edge-triggered $display 触发器
    struct DisplayTrigger {
        Node *trig;          ///< DFF 输出节点 (1=触发)
        ZString format;      ///< 格式化字符串
        ZVector<Node *> args;///< 显示参数
    };
    void add_display_trigger(Node *trig, ZString fmt, ZVector<Node *> args) {
        display_triggers_.push_back({trig, std::move(fmt), std::move(args)});
    }
    const ZVector<DisplayTrigger> &display_triggers() const { return display_triggers_; }

    /// 时间依赖型 prim ($time) — 每个时间步需重新求值
    void add_time_prim(PrimBase *p) { time_prims_.push_back(p); }
    const ZVector<PrimBase *> &time_prims() const { return time_prims_; }

    /// $dumpvars 请求
    struct DumpVarsRequest {
        int level;               // 0=全部, >0=层次深度
        ZString scope;           // 空=当前模块
    };
    void add_dumpvars(int level, const ZString &scope = "") {
        dumpvars_requests_.push_back({level, scope});
    }
    const ZVector<DumpVarsRequest> &dumpvars_requests() const { return dumpvars_requests_; }

    /// $dumpon/$dumpoff
    struct DumpToggle { Time at; bool enable; };
    void set_dump_enabled(bool en) { dump_enabled_ = en; }
    bool dump_enabled() const { return dump_enabled_; }
    void add_dump_toggle(Time at, bool en) { dump_toggles_.push_back({at, en}); }
    const ZVector<DumpToggle> &dump_toggles() const { return dump_toggles_; }

    // ---- Interface ----

    /// 创建 interface 类型 (存储信号定义)
    Interface *create_interface(const ZString &name);

    /// 创建 interface 实例
    InterfaceInstance *create_interface_instance(const ZString &inst_name,
                                                  Interface *type);

    const ZVector<ZUniquePtr<Interface>> &interfaces() const { return interfaces_; }

    /// 直接添加已创建的 interface（checkpoint 加载用）
    void add_interface(ZUniquePtr<Interface> intf) { interfaces_.push_back(std::move(intf)); }

    /// 查找 interface 实例 (递归: 先查自身, 再查父模块)
    InterfaceInstance *find_interface_instance(const ZString &name) const;

    const ZVector<ZUniquePtr<InterfaceInstance>> &interface_instances() const { return interface_instances_; }

    /// 直接添加已创建的 interface 实例（checkpoint 加载用）
    void add_interface_instance(ZUniquePtr<InterfaceInstance> inst) {
        interface_instances_.push_back(std::move(inst));
    }

    /// 添加 interface 端口
    void add_interface_port(const ZString &port_name, InterfaceInstance *intf,
                            const ZString &modport, PortDir dir);

private:
    ZString name_;                            ///< 模块名
    ZVector<ZUniquePtr<Node>> nodes_;         ///< 内部节点
    ZVector<ZUniquePtr<PrimBase>> prims_;     ///< 内部原语实例
    ZVector<ZUniquePtr<Module>> submodules_;  ///< 子模块实例
    ZVector<Port> ports_;                     ///< 端口列表
    ZVector<ZUniquePtr<Memory>> memories_;    ///< Memory 实例
    ZVector<ScheduledEval> scheduled_evals_;   ///< 定时 Prim 求值
    ZVector<MonitorEntry> monitor_entries_;    ///< $monitor 条目
    ZVector<MonitorEntry> strobe_entries_;     ///< $strobe 条目 (单次)
    ZVector<PrimBase *> time_prims_;           ///< $time prim 实例
    ZVector<DumpVarsRequest> dumpvars_requests_; ///< $dumpvars 请求
    ZVector<DumpToggle> dump_toggles_;           ///< 定时 dump 开关
    ZVector<ZUniquePtr<Interface>> interfaces_;  ///< Interface 类型定义
    ZVector<ZUniquePtr<InterfaceInstance>> interface_instances_; ///< Interface 实例
    bool dump_enabled_ = true;                 ///< $dumpon/$dumpoff
    bool has_finish_ = false;                  ///< $finish 标记
    ZVector<Node *> finish_triggers_;          ///< edge-triggered $finish DFF 输出 Node
    ZVector<DisplayTrigger> display_triggers_; ///< edge-triggered $display 触发器
};

} // namespace xsim
