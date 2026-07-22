/**
 * @file prim_convert.cpp
 * @brief 类型转换原语 — real/shortreal ↔ bits
 */
#include "prim/prim_convert.h"
#include <bit>

namespace xsim {

SimValue PrimRealtobits::compute_output()
{
    ZASSERT(inputs_.size() == 1);
    u64 s = inputs_[0]->value().val;
    return SimValue(64, s, 0);
}

SimValue PrimBitstoreal::compute_output()
{
    ZASSERT(inputs_.size() == 1);
    u64 s = inputs_[0]->value().val;
    return SimValue(64, s, 0);
}

SimValue PrimShortrealtobits::compute_output()
{
    ZASSERT(inputs_.size() == 1);
    // kShortReal: val 低 32 bit 存 f32 的 bit pattern
    u64 s = static_cast<u32>(inputs_[0]->value().val);
    return SimValue(32, s, 0);
}

SimValue PrimBitstoshortreal::compute_output()
{
    ZASSERT(inputs_.size() == 1);
    u64 s = static_cast<u32>(inputs_[0]->value().val);
    return SimValue(32, s, 0);
}

} // namespace xsim
