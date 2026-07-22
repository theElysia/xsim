/**
 * @file logic.h
 * @brief 值运算层 — 4值/2值兼容
 * @version 0.3.0
 */
#pragma once
#include "value/value.h"

namespace xsim {

// 结构化
SimValue bit_select(const SimValue &src, u32 msb, u32 lsb);
SimValue concat(const SimValue &a, const SimValue &b);

// 按位逻辑
SimValue bitwise_and(const SimValue &a, const SimValue &b);
SimValue bitwise_or(const SimValue &a, const SimValue &b);
SimValue bitwise_xor(const SimValue &a, const SimValue &b);
SimValue bitwise_not(const SimValue &a);
SimValue bitwise_nand(const SimValue &a, const SimValue &b);
SimValue bitwise_nor(const SimValue &a, const SimValue &b);
SimValue bitwise_xnor(const SimValue &a, const SimValue &b);

// 归约
SimBit and_reduce(const SimValue &v);
SimBit or_reduce(const SimValue &v);
SimBit xor_reduce(const SimValue &v);

// 比较
SimBit compare_eq(const SimValue &a, const SimValue &b);
SimBit compare_neq(const SimValue &a, const SimValue &b);
SimBit compare_lt(const SimValue &a, const SimValue &b, bool sig_a, bool sig_b);
SimBit compare_gt(const SimValue &a, const SimValue &b, bool sig_a, bool sig_b);
SimBit compare_lte(const SimValue &a, const SimValue &b, bool sig_a, bool sig_b);
SimBit compare_gte(const SimValue &a, const SimValue &b, bool sig_a, bool sig_b);

// 移位
SimValue shl(const SimValue &a, u32 amt);
SimValue shr(const SimValue &a, u32 amt);
SimValue ashr(const SimValue &a, u32 amt);

// 选择
SimValue select(const SimValue &cond, const SimValue &a, const SimValue &b);

// 算术 限制输入=64bit, 默认输出64bit
SimValue add(const SimValue &a, const SimValue &b, bool sign_a = false, bool sign_b = false);
SimValue sub(const SimValue &a, const SimValue &b, bool sign_a = false, bool sign_b = false);
SimValue mul(const SimValue &a, const SimValue &b, bool sign_a = false, bool sign_b = false);
SimValue div(const SimValue &a, const SimValue &b, bool sign_a = false, bool sign_b = false);
SimValue mod(const SimValue &a, const SimValue &b, bool sign_a = false, bool sign_b = false);

//helper符号扩展
u64 sign_extend(u32 width, u64 val, bool sign=true);

} // namespace xsim

#include "value/logic.inl"
