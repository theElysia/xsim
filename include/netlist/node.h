/**
 * @file node.h
 * @brief Node — 网表信号节点（wire/reg/port 抽象）
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 职责:
 *   - 持有信号的当前 SimValue
 *   - 记录驱动端和扇出端
 *   - 值变化时通知扇出原语重新求值（由调度器驱动）
 *
 * 延迟体系:
 *   - 时间统一用 u64 整数表示（飞秒 fs）
 *   - timescale 在编译阶段从 slang 解析，所有 #delay 转为内部 tick
 *   - 驱动延迟在 PrimBase 层面，Node 不感知
 */
#pragma once

#include "value/value.h"

namespace xsim {

// 前向声明
class PrimBase;

/// Node 的网表类型（对应 Verilog net type: wire/reg/tri 等）
enum class NodeType : u8 {
    kWire,    ///< 普通线网
    kReg,     ///< reg 类型
    kTri,     ///< 三态
    kSupply0, ///< 常量 0
    kSupply1, ///< 常量 1
    kWand,    ///< 线与
    kWor,     ///< 线或
};

/// 信号的数据类型（影响算术/比较/VCD 格式）
/// 不冗余表达 width — 位宽已在 SimValue::width() 中:
///   integer  = kLogicSigned + width=32
///   time     = kLogic       + width=64
///   byte     = kLogicSigned + width=8
///   int      = kLogicSigned + width=32
///   longint  = kLogicSigned + width=64
enum class VarType : u8 {
    kLogic = 0,   ///< 4 值逻辑, 无符号（默认）
    kLogicSigned, ///< 4 值逻辑, 有符号
    kReal,        ///< IEEE 754 f64 (C double), 宽固定 64
    kShortReal,   ///< IEEE 754 f32 (C float),  宽固定 32
};

/**
 * @brief 网表信号节点
 *
 * 每个 Node 对应设计中的一个信号（wire/reg/port）。
 * 持有当前值和网表连接关系，是仿真器的最小状态单元。
 */
class Node {
public:
    /// @brief 构造信号节点
    /// @param name 信号名（用于 VCD 输出和调试）
    /// @param width 信号位宽
    /// @param ntype 网表类型
    /// @param vtype 数据类型（默认 4 值逻辑）
    Node(ZString name, u32 width,
         NodeType ntype = NodeType::kWire,
         VarType vtype = VarType::kLogic);

    // ---- 属性 ----

    const ZString &name() const { return name_; }
    u32 width() const { return value_.width(); }
    NodeType node_type() const { return node_type_; }
    VarType var_type() const { return var_type_; }
    bool is_signed() const { return var_type_ == VarType::kLogicSigned; }

    // ---- 值访问 ----

    /// 可写访问当前值（调度器在事件触发时写入）
    SimValue &value() { return value_; }
    const SimValue &value() const { return value_; }

    // ---- 驱动管理 ----

    /// 添加驱动（一个 Node 可有多个驱动，需决议）
    void add_driver(PrimBase *prim) { drivers_.push_back(prim); }
    const ZVector<PrimBase *> &drivers() const { return drivers_; }
    usize driver_count() const { return drivers_.size(); }

    // ---- 扇出管理 ----

    /// 添加扇出（当本节点值变化时需重新求值的原语）
    void add_fanout(PrimBase *prim) { fanouts_.push_back(prim); }
    const ZVector<PrimBase *> &fanouts() const { return fanouts_; }

    // 比较

    /// @brief 更新值并返回是否变化（调度器核心接口）
    /// @return true 表示值发生了变化，需要触发扇出
    bool update_value(const SimValue &new_value);

private:
    ZString name_;                ///< 信号名称
    SimValue value_;              ///< 当前值
    NodeType node_type_;          ///< 网表类型（wire/reg/tri 等）
    VarType var_type_;            ///< 数据类型（logic/real/integer/time）
    ZVector<PrimBase *> drivers_; ///< 驱动此节点的原语列表
    ZVector<PrimBase *> fanouts_; ///< 被此节点驱动的原语列表（扇出）
};

} // namespace xsim
