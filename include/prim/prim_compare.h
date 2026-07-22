/**
 * @file prim_compare.h
 * @brief 比较原语 — VarType 感知的 eq/neq/lt/gt/lte/gte
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * 
 * inputs_[0] = operand0
 * inputs_[1] = operand1
 * output_    = receiver
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

/// 输出为单 bit 1b 宽: k1=真, k0=假, kX=unknown
class PrimEq  : public PrimBase { public: PrimType prim_type() const override { return PrimType::kEq; } bool check() override; protected: SimValue compute_output() override; };
class PrimNeq : public PrimBase { public: PrimType prim_type() const override { return PrimType::kNeq; } bool check() override; protected: SimValue compute_output() override; };
class PrimLt  : public PrimBase { public: PrimType prim_type() const override { return PrimType::kLt; } bool check() override; protected: SimValue compute_output() override; };
class PrimGt  : public PrimBase { public: PrimType prim_type() const override { return PrimType::kGt; } bool check() override; protected: SimValue compute_output() override; };
class PrimLte : public PrimBase { public: PrimType prim_type() const override { return PrimType::kLte; } bool check() override; protected: SimValue compute_output() override; };
class PrimGte : public PrimBase { public: PrimType prim_type() const override { return PrimType::kGte; } bool check() override; protected: SimValue compute_output() override; };
/// Case equality (===): val AND valX must match (X===X→1, X===0→0)
class PrimCaseEq  : public PrimBase { public: PrimType prim_type() const override { return PrimType::kCaseEq; } bool check() override; protected: SimValue compute_output() override; };
class PrimCaseNeq : public PrimBase { public: PrimType prim_type() const override { return PrimType::kCaseNeq; } bool check() override; protected: SimValue compute_output() override; };

} // namespace xsim
