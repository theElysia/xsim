/**
 * @file prim_logic.h
 * @brief 组合逻辑原语 — 按位门 + 归约
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * 
 * inputs_[0] = operand0
 * inputs_[1] = operand1
 * output_    = receiver
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

class PrimAnd : public PrimBase { public: PrimType prim_type() const override { return PrimType::kAnd; } protected: SimValue compute_output() override; };
class PrimOr  : public PrimBase { public: PrimType prim_type() const override { return PrimType::kOr; } protected: SimValue compute_output() override; };
class PrimXor : public PrimBase { public: PrimType prim_type() const override { return PrimType::kXor; } protected: SimValue compute_output() override; };
class PrimNot : public PrimBase { public: PrimType prim_type() const override { return PrimType::kNot; } protected: SimValue compute_output() override; };
class PrimNand : public PrimBase { public: PrimType prim_type() const override { return PrimType::kNand; } protected: SimValue compute_output() override; };
class PrimNor  : public PrimBase { public: PrimType prim_type() const override { return PrimType::kNor; } protected: SimValue compute_output() override; };
class PrimXnor : public PrimBase { public: PrimType prim_type() const override { return PrimType::kXnor; } protected: SimValue compute_output() override; };
class PrimBuf  : public PrimBase { public: PrimType prim_type() const override { return PrimType::kBuf; } protected: SimValue compute_output() override; };

/// AND 归约: 遇已知 0→0，全 1→1，否则 X
class PrimAndReduce : public PrimBase { public: PrimType prim_type() const override { return PrimType::kAndReduce; } protected: SimValue compute_output() override; };
/// OR 归约: 遇已知 1→1，全 0→0，否则 X
class PrimOrReduce  : public PrimBase { public: PrimType prim_type() const override { return PrimType::kOrReduce; } protected: SimValue compute_output() override; };
/// XOR 归约: 含 X/Z→X，否则奇偶校验
class PrimXorReduce : public PrimBase { public: PrimType prim_type() const override { return PrimType::kXorReduce; } protected: SimValue compute_output() override; };
/// NAND 归约: ~&a ≡ ~(and_reduce(a))
class PrimNandReduce : public PrimBase { public: PrimType prim_type() const override { return PrimType::kNandReduce; } protected: SimValue compute_output() override; };
/// NOR 归约: ~|a ≡ ~(or_reduce(a))
class PrimNorReduce  : public PrimBase { public: PrimType prim_type() const override { return PrimType::kNorReduce; } protected: SimValue compute_output() override; };
/// XNOR 归约: ~^a ≡ ~(xor_reduce(a))
class PrimXnorReduce : public PrimBase { public: PrimType prim_type() const override { return PrimType::kXnorReduce; } protected: SimValue compute_output() override; };
/// 逻辑与: a && b ≡ (|a) & (|b), 输出 1-bit
class PrimLogicalAnd : public PrimBase { public: PrimType prim_type() const override { return PrimType::kLogicalAnd; } protected: SimValue compute_output() override; };
/// 逻辑或: a || b ≡ (|a) | (|b), 输出 1-bit
class PrimLogicalOr  : public PrimBase { public: PrimType prim_type() const override { return PrimType::kLogicalOr; } protected: SimValue compute_output() override; };
/// 逻辑非: !a ≡ ~(|a), 输出 1-bit
class PrimLogicalNot : public PrimBase { public: PrimType prim_type() const override { return PrimType::kLogicalNot; } protected: SimValue compute_output() override; };


/// 2:1 MUX: inputs_[0]=cond, inputs_[1]=a, inputs_[2]=b
/// cond=k1→选a, cond=k0→选b, cond=X/Z→IEEE Table 5-21
class PrimMux : public PrimBase { public: PrimType prim_type() const override { return PrimType::kMux; } protected: SimValue compute_output() override; };


} // namespace xsim
