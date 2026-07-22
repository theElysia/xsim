/**
 * @file prim_arithmetic.h
 * @brief 算术原语 — VarType 感知的 add/sub/mul/div/mod
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * 
 * inputs_[0] = operand0 (<=64bit)
 * inputs_[1] = operand1 (<=64bit)
 * output_    = receiver (<=64bit)
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

/// 加法: kReal→f64, kShortReal→f32, 其他→4 值逐字加
class PrimAdd : public PrimBase { public: PrimType prim_type() const override { return PrimType::kAdd; } bool check() override; protected: SimValue compute_output() override; };
class PrimSub : public PrimBase { public: PrimType prim_type() const override { return PrimType::kSub; } bool check() override; protected: SimValue compute_output() override; };
class PrimMul : public PrimBase { public: PrimType prim_type() const override { return PrimType::kMul; } bool check() override; protected: SimValue compute_output() override; };
class PrimDiv : public PrimBase { public: PrimType prim_type() const override { return PrimType::kDiv; } bool check() override; protected: SimValue compute_output() override; };
class PrimMod    : public PrimBase { public: PrimType prim_type() const override { return PrimType::kMod; } bool check() override; protected: SimValue compute_output() override; };
/// 算术取反: -a ≡ 0 - a
class PrimNegate : public PrimBase { public: PrimType prim_type() const override { return PrimType::kNegate; } bool check() override; protected: SimValue compute_output() override; };

/// 逻辑左移 (inputs_[0]=data, inputs_[1]=amount)
class PrimShl : public PrimBase { public: PrimType prim_type() const override { return PrimType::kShl; } bool check() override; protected: SimValue compute_output() override; };
/// 逻辑右移
class PrimShr : public PrimBase { public: PrimType prim_type() const override { return PrimType::kShr; } bool check() override; protected: SimValue compute_output() override; };
/// 算术右移 (kLogicSigned 时符号扩展)
class PrimAshr : public PrimBase { public: PrimType prim_type() const override { return PrimType::kAshr; } bool check() override; protected: SimValue compute_output() override; };

} // namespace xsim
