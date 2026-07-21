/**
 * @file prim_shift.cpp
 * @brief 移位原语实现
 */
#include "prim/prim_shift.h"
#include "value/logic.h"

namespace xsim {

/// 从 inputs_[1] 读取移位量（取低 32 bit 作为 u32）
static u32 extract_amount(const SimValue &v) {
    if (v.width() == 0) return 0;
    u32 amt = 0;
    u64 w0 = v.word_val(0);
    // 取有效的低 32 bit（如果 valX 不全为 1）
    amt = static_cast<u32>(w0 & 0xFFFFFFFFull);
    return amt;
}

SimValue PrimShl::compute_output() {
    ZASSERT(inputs_.size() >= 2);
    return shl(inputs_[0]->value(), extract_amount(inputs_[1]->value()));
}
SimValue PrimShr::compute_output() {
    ZASSERT(inputs_.size() >= 2);
    return shr(inputs_[0]->value(), extract_amount(inputs_[1]->value()));
}
SimValue PrimAshr::compute_output() {
    ZASSERT(inputs_.size() >= 2);
    return ashr(inputs_[0]->value(), extract_amount(inputs_[1]->value()));
}

} // namespace xsim
