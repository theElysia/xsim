/**
 * @file prim_convert.h
 * @brief 类型转换原语 — real/shortreal ↔ bits
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * 
 * inputs_[0] = operand
 * output_    = receiver
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

/// $realtobits:      kReal(64b)      → kLogic(64b)
class PrimRealtobits : public PrimBase { public: PrimType prim_type() const override { return PrimType::kRealtobits; } protected: SimValue compute_output() override; };

/// $bitstoreal:      kLogic(64b)     → kReal(64b)
class PrimBitstoreal : public PrimBase { public: PrimType prim_type() const override { return PrimType::kBitstoreal; } protected: SimValue compute_output() override; };

/// $shortrealtobits: kShortReal(32b) → kLogic(32b)
class PrimShortrealtobits : public PrimBase { public: PrimType prim_type() const override { return PrimType::kShortrealtobits; } protected: SimValue compute_output() override; };

/// $bitstoshortreal: kLogic(32b)     → kShortReal(32b)
class PrimBitstoshortreal : public PrimBase { public: PrimType prim_type() const override { return PrimType::kBitstoshortreal; } protected: SimValue compute_output() override; };

} // namespace xsim
