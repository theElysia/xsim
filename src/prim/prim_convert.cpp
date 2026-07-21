/**
 * @file prim_convert.cpp
 * @brief 类型转换原语 — real/shortreal ↔ bits
 */
#include "prim/prim_convert.h"
#include <bit>

namespace xsim {

SimValue PrimRealtobits::compute_output() {
    ZASSERT(inputs_.size() >= 1);
    SimValue r(64);
    r.val  = inputs_[0]->value().val;  // bit_cast<u64>(f64) 直接是 bit pattern
#ifndef XSIM_VALUE_2
    r.valX = 0;
#endif
    return r;
}

SimValue PrimBitstoreal::compute_output() {
    ZASSERT(inputs_.size() >= 1);
    SimValue r(64);
    r.val  = inputs_[0]->value().val;
#ifndef XSIM_VALUE_2
    r.valX = 0;
#endif
    return r;
}

SimValue PrimShortrealtobits::compute_output() {
    ZASSERT(inputs_.size() >= 1);
    SimValue r(32);
    // kShortReal: val 低 32 bit 存 f32 的 bit pattern
    r.val  = static_cast<u32>(inputs_[0]->value().val);
#ifndef XSIM_VALUE_2
    r.valX = 0;
#endif
    return r;
}

SimValue PrimBitstoshortreal::compute_output() {
    ZASSERT(inputs_.size() >= 1);
    SimValue r(32);
    r.val  = static_cast<u32>(inputs_[0]->value().val);
#ifndef XSIM_VALUE_2
    r.valX = 0;
#endif
    return r;
}

} // namespace xsim
