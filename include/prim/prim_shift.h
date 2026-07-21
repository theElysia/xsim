/**
 * @file prim_shift.h
 * @brief 移位原语 — shl/shr/ashr
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

/// 逻辑左移 (inputs_[0]=data, inputs_[1]=amount)
class PrimShl : public PrimBase { public: PrimType prim_type() const override { return PrimType::kShl; } protected: SimValue compute_output() override; };
/// 逻辑右移
class PrimShr : public PrimBase { public: PrimType prim_type() const override { return PrimType::kShr; } protected: SimValue compute_output() override; };
/// 算术右移 (kLogicSigned 时符号扩展)
class PrimAshr : public PrimBase { public: PrimType prim_type() const override { return PrimType::kAshr; } protected: SimValue compute_output() override; };

} // namespace xsim
