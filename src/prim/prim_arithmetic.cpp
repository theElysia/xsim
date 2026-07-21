/**
 * @file prim_arithmetic.cpp
 * @brief 算术原语 — VarType 感知分发, 符号扩展, ≤64bit 乘除模
 */
#include "prim/prim_arithmetic.h"
#include "value/logic.h"
#include <bit>
#include <cstdlib>

namespace xsim {

// ============================================================================
// Add / Sub
// ============================================================================

SimValue PrimAdd::compute_output()
{
    ZASSERT(inputs_.size() == 2);
    Node *na = inputs_[0], *nb = inputs_[1];
    VarType vt = na->var_type();
    if (vt == VarType::kReal)
    {
        f64 fa = std::bit_cast<f64>(na->value().val);
        f64 fb = std::bit_cast<f64>(nb->value().val);
        SimValue r(64);
        r.val = std::bit_cast<u64>(fa + fb);
        return r;
    }
    if (vt == VarType::kShortReal)
    {
        f32 fa = std::bit_cast<f32>(static_cast<u32>(na->value().val));
        f32 fb = std::bit_cast<f32>(static_cast<u32>(nb->value().val));
        SimValue r(32);
        r.val = std::bit_cast<u32>(fa + fb);
        return r;
    }
    return add(na->value(), nb->value(), na->is_signed(), nb->is_signed()).trunc(output_->width());
}

SimValue PrimSub::compute_output()
{
    ZASSERT(inputs_.size() == 2);
    Node *na = inputs_[0], *nb = inputs_[1];
    VarType vt = na->var_type();
    if (vt == VarType::kReal)
    {
        f64 fa = std::bit_cast<f64>(na->value().val);
        f64 fb = std::bit_cast<f64>(nb->value().val);
        SimValue r(64);
        r.val = std::bit_cast<u64>(fa - fb);
        return r;
    }
    if (vt == VarType::kShortReal)
    {
        f32 fa = std::bit_cast<f32>(static_cast<u32>(na->value().val));
        f32 fb = std::bit_cast<f32>(static_cast<u32>(nb->value().val));
        SimValue r(32);
        r.val = std::bit_cast<u32>(fa - fb);
        return r;
    }
    return sub(na->value(), nb->value(), na->is_signed(), nb->is_signed()).trunc(output_->width());
}

// ============================================================================
// Mul — ≤64bit, 支持有符号
// ============================================================================

SimValue PrimMul::compute_output()
{
    ZASSERT(inputs_.size() == 2 && output_);
    Node *na = inputs_[0], *nb = inputs_[1];
    u32 out_w = output_->width();
    VarType vt = na->var_type();

    // real / shortreal
    if (vt == VarType::kReal)
    {
        f64 fa = std::bit_cast<f64>(na->value().val);
        f64 fb = std::bit_cast<f64>(nb->value().val);
        u64 fr = std::bit_cast<u64>(fa * fb);
        SimValue r(64, fr, 0);
        return r;
    }
    if (vt == VarType::kShortReal)
    {
        f32 fa = std::bit_cast<f32>(static_cast<u32>(na->value().val));
        f32 fb = std::bit_cast<f32>(static_cast<u32>(nb->value().val));
        u32 fr = std::bit_cast<u32>(fa * fb);
        SimValue r(32, fr, 0);
        return r;
    }
    return mul(na->value(), nb->value(), na->is_signed(), nb->is_signed()).trunc(output_->width());
}

// ============================================================================
// Div — ≤64bit, 支持有符号, 除 0 → 全 X
// ============================================================================

SimValue PrimDiv::compute_output()
{
    ZASSERT(inputs_.size() == 2 && output_);
    Node *na = inputs_[0], *nb = inputs_[1];
    u32 out_w = output_->width();
    VarType vt = na->var_type();

    if (vt == VarType::kReal)
    {
        f64 fa = std::bit_cast<f64>(na->value().val);
        f64 fb = std::bit_cast<f64>(nb->value().val);
        SimValue r(64);
        r.val = std::bit_cast<u64>(fa / fb);
        return r;
    }
    if (vt == VarType::kShortReal)
    {
        f32 fa = std::bit_cast<f32>(static_cast<u32>(na->value().val));
        f32 fb = std::bit_cast<f32>(static_cast<u32>(nb->value().val));
        SimValue r(32);
        r.val = std::bit_cast<u32>(fa / fb);
        return r;
    }
    return div(na->value(), nb->value(), na->is_signed(), nb->is_signed()).trunc(output_->width());
}

// ============================================================================
// Mod — ≤64bit, 支持有符号, 除 0 → 全 X
// ============================================================================

SimValue PrimMod::compute_output()
{
    ZASSERT(inputs_.size() == 2 && output_);
    Node *na = inputs_[0], *nb = inputs_[1];
    u32 out_w = output_->width();
    VarType vt = na->var_type();

    // real/shortreal 不支持取模（SV 中 real % real 非法），此处返回 X
    if (vt == VarType::kReal || vt == VarType::kShortReal)
    {
        return SimValue::unknown(out_w);
    }
    return mod(na->value(), nb->value(), na->is_signed(), nb->is_signed()).trunc(output_->width());
}

// ============================================================================
// Negate — 算术取反 -a ≡ 0 - a
// ============================================================================

SimValue PrimNegate::compute_output()
{
    ZASSERT(!inputs_.empty());
    Node *na = inputs_[0];
    return sub(SimValue::zero(1), na->value(), false, na->is_signed()).trunc(output_->width());
}

} // namespace xsim
