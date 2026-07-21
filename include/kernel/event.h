/**
 * @file event.h
 * @brief 仿真事件结构
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 事件分为两类:
 *   - kUpdate: 将值写入目标 Node（来自原语输出）
 *   - kEval:   重新求值原语（来自输入节点变化 → 扇出触发）
 *
 * 全宽度快路径: value.width() == target->width() → 直接 update_value
 * 域选慢路径:   预留 msb/lsb，通过 write_range 原位替换
 */
#pragma once

#include "netlist/node.h"
#include "value/logic.h"

namespace xsim {

// 前向声明
class PrimBase;

/// @brief 仿真事件
struct Event {
    /// 事件类型
    enum class Type : u8 {
        kEval,   ///< 重新求值原语
        kUpdate, ///< 更新节点值
        kFinish, ///< $finish 终止仿真
    };

    Type type = Type::kEval;

    union {
        // ---- kEval 专用 ----
        PrimBase *prim; ///< 需要求值的原语

        // ---- kUpdate 专用 ----
        Node *target; ///< 目标节点
    } load_;

    SimValue value; ///< 要写入的值

    u32 target_msb = 0; ///< 写入目标的高位索引（全宽度时为 width-1）
    u32 target_lsb = 0; ///< 写入目标的低位索引（全宽度时为 0）

    PrimBase *prim() const
    {
        ZASSERT(type == Type::kEval);
        return load_.prim;
    }

    Node *target() const
    {
        ZASSERT(type == Type::kUpdate);
        return load_.target;
    }

    /// 便捷构造: 全宽度更新事件
    static Event make_update(Node *tgt, const SimValue &v, u32 msb, u32 lsb)
    {
        Event e;
        e.type = Type::kUpdate;
        e.load_.target = tgt;
        e.value = v;
        e.target_msb = msb;
        e.target_lsb = lsb;
        return e;
    }

    /// 便捷构造: 全宽度更新（msb/lsb 默认为覆盖整个信号）
    static Event make_full_update(Node *tgt, const SimValue &v)
    {
        return make_update(tgt, v, tgt->width() - 1, 0);
    }

    /// 便捷构造: 原语求值事件
    static Event make_eval(PrimBase *p)
    {
        Event e;
        e.type = Type::kEval;
        e.load_.prim = p;
        return e;
    }

    /// 便捷构造: 终止事件
    static Event make_finish()
    {
        Event e;
        e.type = Type::kFinish;
        return e;
    }
};

} // namespace xsim
