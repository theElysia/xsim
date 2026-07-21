/**
 * @file prim_arithmetic.h
 * @brief 算术原语 — VarType 感知的 add/sub/mul/div/mod
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

/// 加法: kReal→f64, kShortReal→f32, 其他→4 值逐字加
class PrimAdd : public PrimBase { public: PrimType prim_type() const override { return PrimType::kAdd; } protected: SimValue compute_output() override; };
class PrimSub : public PrimBase { public: PrimType prim_type() const override { return PrimType::kSub; } protected: SimValue compute_output() override; };
class PrimMul : public PrimBase { public: PrimType prim_type() const override { return PrimType::kMul; } protected: SimValue compute_output() override; };
class PrimDiv : public PrimBase { public: PrimType prim_type() const override { return PrimType::kDiv; } protected: SimValue compute_output() override; };
class PrimMod    : public PrimBase { public: PrimType prim_type() const override { return PrimType::kMod; } protected: SimValue compute_output() override; };
/// 算术取反: -a ≡ 0 - a
class PrimNegate : public PrimBase { public: PrimType prim_type() const override { return PrimType::kNegate; } protected: SimValue compute_output() override; };

} // namespace xsim
