/**
 * @file prim_mux.h
 * @brief 选择原语 — 2:1 MUX
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

/// 2:1 MUX: inputs_[0]=cond, inputs_[1]=a, inputs_[2]=b
/// cond=k1→选a, cond=k0→选b, cond=X/Z→IEEE Table 5-21
class PrimMux : public PrimBase { public: PrimType prim_type() const override { return PrimType::kMux; } protected: SimValue compute_output() override; };

} // namespace xsim
