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
// Check
// ============================================================================

static bool check_rule1(PrimBase *prim)
{
    if (prim->input_count() != 2 || !prim->output())
        return false;
    if (prim->input(0)->width() > 64 || prim->input(1)->width() > 64 || prim->output()->width() > 64)
        return false;
    return true;
}

bool PrimAdd::check() { return check_rule1(this); }
bool PrimSub::check() { return check_rule1(this); }
bool PrimMul::check() { return check_rule1(this); }
bool PrimDiv::check() { return check_rule1(this); }
bool PrimMod::check() { return check_rule1(this); }

bool PrimNegate::check()
{
    PrimBase *prim = this;
    if (prim->input_count() != 1 || !prim->output())
        return false;
    if (prim->input(0)->width() > 64 || prim->output()->width() > 64)
        return false;
    return true;
}

bool PrimShl::check() { return check_rule1(this); }
bool PrimShr::check() { return check_rule1(this); }
bool PrimAshr::check() { return check_rule1(this); }


// ============================================================================
// Add / Sub
// ============================================================================

SimValue PrimAdd::compute_output()
{
    Node *na = inputs_[0], *nb = inputs_[1];
    VarType vt = na->var_type();
    if (vt == VarType::kReal)
    {
        f64 fa = std::bit_cast<f64>(na->value().val);
        f64 fb = std::bit_cast<f64>(nb->value().val);
        u64 s = std::bit_cast<u64>(fa + fb);
        return SimValue(64, s, 0);
    }
    if (vt == VarType::kShortReal)
    {
        f32 fa = std::bit_cast<f32>(static_cast<u32>(na->value().val));
        f32 fb = std::bit_cast<f32>(static_cast<u32>(nb->value().val));
        u64 s = std::bit_cast<u32>(fa + fb);
        return SimValue(32, s, 0);
    }
    return add(na->value(), nb->value(), na->is_signed(), nb->is_signed()).trunc(output_->width());
}

SimValue PrimSub::compute_output()
{
    Node *na = inputs_[0], *nb = inputs_[1];
    VarType vt = na->var_type();
    if (vt == VarType::kReal)
    {
        f64 fa = std::bit_cast<f64>(na->value().val);
        f64 fb = std::bit_cast<f64>(nb->value().val);
        u64 s = std::bit_cast<u64>(fa - fb);
        return SimValue(64, s, 0);
    }
    if (vt == VarType::kShortReal)
    {
        f32 fa = std::bit_cast<f32>(static_cast<u32>(na->value().val));
        f32 fb = std::bit_cast<f32>(static_cast<u32>(nb->value().val));
        u64 s = std::bit_cast<u32>(fa + fb);
        return SimValue(32, s, 0);
    }
    return sub(na->value(), nb->value(), na->is_signed(), nb->is_signed()).trunc(output_->width());
}

// ============================================================================
// Mul — ≤64bit, 支持有符号
// ============================================================================

SimValue PrimMul::compute_output()
{
    Node *na = inputs_[0], *nb = inputs_[1];
    u32 out_w = output_->width();
    VarType vt = na->var_type();

    // real / shortreal
    if (vt == VarType::kReal)
    {
        f64 fa = std::bit_cast<f64>(na->value().val);
        f64 fb = std::bit_cast<f64>(nb->value().val);
        u64 s = std::bit_cast<u64>(fa * fb);
        return SimValue(64, s, 0);
    }
    if (vt == VarType::kShortReal)
    {
        f32 fa = std::bit_cast<f32>(static_cast<u32>(na->value().val));
        f32 fb = std::bit_cast<f32>(static_cast<u32>(nb->value().val));
        u32 s = std::bit_cast<u32>(fa * fb);
        return SimValue(32, s, 0);
    }
    return mul(na->value(), nb->value(), na->is_signed(), nb->is_signed()).trunc(output_->width());
}

// ============================================================================
// Div — ≤64bit, 支持有符号, 除 0 → 全 X
// ============================================================================

SimValue PrimDiv::compute_output()
{
    Node *na = inputs_[0], *nb = inputs_[1];
    u32 out_w = output_->width();
    VarType vt = na->var_type();

    if (vt == VarType::kReal)
    {
        f64 fa = std::bit_cast<f64>(na->value().val);
        f64 fb = std::bit_cast<f64>(nb->value().val);
        u64 s = std::bit_cast<u64>(fa / fb);
        return SimValue(64, s, 0);
    }
    if (vt == VarType::kShortReal)
    {
        f32 fa = std::bit_cast<f32>(static_cast<u32>(na->value().val));
        f32 fb = std::bit_cast<f32>(static_cast<u32>(nb->value().val));
        u64 s = std::bit_cast<u32>(fa / fb);
        return SimValue(32, s, 0);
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
    Node *na = inputs_[0];
    return sub(SimValue::zero(1), na->value(), false, na->is_signed()).trunc(output_->width());
}


/// 从 inputs_[1] 读取移位量（取低 32 bit 作为 u32）
static u32 extract_amount(const SimValue &v)
{
    if (v.width() == 0)
        return 0;
    u32 amt = 0;
    u64 w0 = v.val;
    // 取有效的低 32 bit（如果 valX 不全为 1）
    amt = static_cast<u32>(w0 & 0xFFFFFFFFull);
    return amt;
}

SimValue PrimShl::compute_output() { return shl(inputs_[0]->value(), extract_amount(inputs_[1]->value())); }
SimValue PrimShr::compute_output() { return shr(inputs_[0]->value(), extract_amount(inputs_[1]->value())); }
SimValue PrimAshr::compute_output() { return ashr(inputs_[0]->value(), extract_amount(inputs_[1]->value())); }

} // namespace xsim
