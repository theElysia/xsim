/**
 * @file prim_logic.cpp
 * @brief 组合逻辑原语 + 归约原语实现
 */
#include "prim/prim_logic.h"
#include "value/logic.h"

namespace xsim {

// ---- N 输入按位门 ----
// SimValue PrimAnd::compute_output()   { ZASSERT(!inputs_.empty()); SimValue r = inputs_[0]->value(); for (usize i=1; i<inputs_.size(); ++i) r = bitwise_and(r, inputs_[i]->value()); return r; }
// SimValue PrimOr::compute_output()    { ZASSERT(!inputs_.empty()); SimValue r = inputs_[0]->value(); for (usize i=1; i<inputs_.size(); ++i) r = bitwise_or (r, inputs_[i]->value()); return r; }
// SimValue PrimXor::compute_output()   { ZASSERT(!inputs_.empty()); SimValue r = inputs_[0]->value(); for (usize i=1; i<inputs_.size(); ++i) r = bitwise_xor(r, inputs_[i]->value()); return r; }
// SimValue PrimNand::compute_output()  { ZASSERT(!inputs_.empty()); SimValue r = inputs_[0]->value(); for (usize i=1; i<inputs_.size(); ++i) r = bitwise_and(r, inputs_[i]->value()); return bitwise_not(r); }
// SimValue PrimNor::compute_output()   { ZASSERT(!inputs_.empty()); SimValue r = inputs_[0]->value(); for (usize i=1; i<inputs_.size(); ++i) r = bitwise_or (r, inputs_[i]->value()); return bitwise_not(r); }
// SimValue PrimXnor::compute_output()  { ZASSERT(!inputs_.empty()); SimValue r = inputs_[0]->value(); for (usize i=1; i<inputs_.size(); ++i) r = bitwise_xor(r, inputs_[i]->value()); return bitwise_not(r); }
SimValue PrimNot::compute_output()   { ZASSERT(!inputs_.empty()); return bitwise_not(inputs_[0]->value()); }
SimValue PrimBuf::compute_output()   { ZASSERT(!inputs_.empty()); return inputs_[0]->value(); }

SimValue PrimAnd::compute_output()   { ZASSERT(!inputs_.empty() && inputs_.size()==2); return bitwise_and(inputs_[0]->value(), inputs_[1]->value());}
SimValue PrimOr::compute_output()    { ZASSERT(!inputs_.empty() && inputs_.size()==2); return bitwise_or(inputs_[0]->value(), inputs_[1]->value());}
SimValue PrimXor::compute_output()   { ZASSERT(!inputs_.empty() && inputs_.size()==2); return bitwise_xor(inputs_[0]->value(), inputs_[1]->value());}
SimValue PrimNand::compute_output()  { ZASSERT(!inputs_.empty() && inputs_.size()==2); return bitwise_not(bitwise_and(inputs_[0]->value(), inputs_[1]->value()));}
SimValue PrimNor::compute_output()   { ZASSERT(!inputs_.empty() && inputs_.size()==2); return bitwise_not(bitwise_and(inputs_[0]->value(), inputs_[1]->value()));}
SimValue PrimXnor::compute_output()  { ZASSERT(!inputs_.empty() && inputs_.size()==2); return bitwise_not(bitwise_and(inputs_[0]->value(), inputs_[1]->value()));}

// ---- 归约: 输出为 1-bit 信号 ----
static inline SimValue reduce_result(SimBit sb) {
    SimValue r(1);
    switch (sb) {
#ifdef XSIM_VALUE_2
    case SimBit::k0: r.val = 0; break;
    case SimBit::k1: r.val = 1; break;
#else
    case SimBit::k0: r.val = 0; r.valX = 0; break;
    case SimBit::k1: r.val = 1; r.valX = 0; break;
    case SimBit::kX: r.val = 1; r.valX = 1; break;
    case SimBit::kZ: r.val = 0; r.valX = 1; break;
#endif
    default: break;
    }
    return r;
}

static inline SimValue reduce_result_neg(SimBit sb) {
    SimValue r(1);
    switch (sb) {
#ifdef XSIM_VALUE_2
    case SimBit::k0: r.val = 1; break;
    case SimBit::k1: r.val = 0; break;
#else
    case SimBit::k0: r.val = 1; r.valX = 0; break;
    case SimBit::k1: r.val = 0; r.valX = 0; break;
    case SimBit::kX: r.val = 1; r.valX = 1; break;
    case SimBit::kZ: r.val = 0; r.valX = 1; break;
#endif
    default: break;
    }
    return r;
}

SimValue PrimAndReduce::compute_output()  { ZASSERT(!inputs_.empty()); return reduce_result(and_reduce(inputs_[0]->value())); }
SimValue PrimOrReduce::compute_output()   { ZASSERT(!inputs_.empty()); return reduce_result(or_reduce(inputs_[0]->value())); }
SimValue PrimXorReduce::compute_output()  { ZASSERT(!inputs_.empty()); return reduce_result(xor_reduce(inputs_[0]->value())); }
SimValue PrimNandReduce::compute_output() { ZASSERT(!inputs_.empty()); return reduce_result_neg(and_reduce(inputs_[0]->value())); }
SimValue PrimNorReduce::compute_output()  { ZASSERT(!inputs_.empty()); return reduce_result_neg(or_reduce(inputs_[0]->value())); }
SimValue PrimXnorReduce::compute_output() { ZASSERT(!inputs_.empty()); return reduce_result_neg(xor_reduce(inputs_[0]->value())); }

// ---- 逻辑运算符: 输出 1-bit ----
SimValue PrimLogicalAnd::compute_output() {
    ZASSERT(inputs_.size() >= 2);
    SimBit a = or_reduce(inputs_[0]->value());
    SimBit b = or_reduce(inputs_[1]->value());
    if (a == SimBit::k0 || b == SimBit::k0) return reduce_result(SimBit::k0);
    if (a == SimBit::k1 && b == SimBit::k1) return reduce_result(SimBit::k1);
    return reduce_result(SimBit::kX);
}
SimValue PrimLogicalOr::compute_output() {
    ZASSERT(inputs_.size() >= 2);
    SimBit a = or_reduce(inputs_[0]->value());
    SimBit b = or_reduce(inputs_[1]->value());
    if (a == SimBit::k1 || b == SimBit::k1) return reduce_result(SimBit::k1);
    if (a == SimBit::k0 && b == SimBit::k0) return reduce_result(SimBit::k0);
    return reduce_result(SimBit::kX);
}
SimValue PrimLogicalNot::compute_output() {
    ZASSERT(!inputs_.empty());
    SimBit r = or_reduce(inputs_[0]->value());
    if (r == SimBit::k1) return reduce_result(SimBit::k0);
    if (r == SimBit::k0) return reduce_result(SimBit::k1);
    return reduce_result(SimBit::kX);
}


SimValue PrimMux::compute_output() {
    ZASSERT(inputs_.size() >= 3);
    return select(inputs_[0]->value(), inputs_[1]->value(), inputs_[2]->value());
}

} // namespace xsim
