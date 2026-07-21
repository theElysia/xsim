/**
 * @file prim_base.cpp
 * @brief PrimBase / PrimDelay 实现
 */
#include "prim/prim_base.h"
#include "logger.h"

namespace xsim {

Time PrimBase::delay_for_transition(SimBit old_val, SimBit new_val) const
{
    if (old_val == SimBit::k0 && new_val == SimBit::k1)
        return delay_.rise;
    if (old_val == SimBit::k1 && new_val == SimBit::k0)
        return delay_.fall;
#ifndef XSIM_VALUE_2
    bool old_known = (old_val == SimBit::k0 || old_val == SimBit::k1);
    bool new_known = (new_val == SimBit::k0 || new_val == SimBit::k1);

    if (!old_known && !new_known)
    {
        return delay_.rise < delay_.fall ? delay_.rise : delay_.fall;
    }
    if (!new_known)
    {
        return delay_.turn_off > 0 ? delay_.turn_off : delay_.fall;
    }
    if (!old_known)
    {
        return new_val == SimBit::k1 ? delay_.rise : delay_.fall;
    }
#endif
    return 0;
}

Time PrimBase::delay_for_output(const SimValue &old_val, const SimValue &new_val) const
{
    if (delay_.rise == 0 && delay_.fall == 0 && delay_.turn_off == 0)
        return 0;
    u32 w = old_val.width();
    ZASSERT(w == new_val.width());
    Time max_d = 0;
    for (u32 i = 0; i < w; ++i)
    {
        SimBit ob = old_val.bit(i), nb = new_val.bit(i);
        if (ob != nb)
        {
            Time d = delay_for_transition(ob, nb);
            if (d > max_d)
                max_d = d;
        }
    }
    return max_d;
}

SimValue PrimBase::eval(Time now)
{
    (void)now;
    if (!output_)
        return SimValue(0);
    SimValue new_val = compute_output();

    // 宽度自适应: 截断或扩展以匹配输出宽度
    if (new_val.width() != output_->width())
    {
        ZASSERT(new_val.is_inline() && output_->width() <= 64);
        return SimValue::mask_short(output_->width(), new_val.val, new_val.valX);
    }
    return new_val;
}

bool PrimBase::drive_output(const SimValue &new_val, Time now)
{
    if (!output_)
        return false;
    (void)now;
    return output_->update_value(new_val);
}

} // namespace xsim
