/**
 * @file prim_compare.cpp
 * @brief 比较原语 — VarType 感知，输出单 bit（kLogicSigned 符号扩展）
 */
#include "prim/prim_compare.h"
#include "value/logic.h"
#include <bit>

namespace xsim {

// ============================================================================
// Check
// ============================================================================

static bool check_rule1(PrimBase *prim)
{
    if (prim->input_count() != 2 || !prim->output())
        return false;
    if (prim->input(0)->width() > 64 || prim->input(1)->width() > 64 || prim->output()->width() != 1)
        return false;
    return true;
}

static bool check_rule2(PrimBase *prim)
{
    if (prim->input_count() != 2 || !prim->output())
        return false;
    if (prim->output()->width() != 1)
        return false;
    return true;
}

bool PrimEq::check() { return check_rule2(this); }
bool PrimNeq::check() { return check_rule2(this); }
bool PrimCaseEq::check() { return check_rule2(this); }
bool PrimCaseNeq::check() { return check_rule2(this); }

bool PrimLt::check() { return check_rule1(this); }
bool PrimGt::check() { return check_rule1(this); }
bool PrimLte::check() { return check_rule1(this); }
bool PrimGte::check() { return check_rule1(this); }

// ============================================================================
// Helper
// ============================================================================

/// 输出单 bit 结果
static SimValue cmp_result(SimBit sb)
{
    SimValue r(1);
    r.val = (sb == SimBit::k1 || sb == SimBit::kX) ? 1 : 0;
#ifndef XSIM_VALUE_2
    r.valX = (sb == SimBit::kX || sb == SimBit::kZ) ? 1 : 0;
#endif
    return r;
}

/// 从 SimValue 提取低 64-bit
static u64 extract_u64(const SimValue &v) { return v.word_val(0); }

/// 4 值逻辑比较调度（支持有符号）
static SimValue cmp_dispatch(Node *na, Node *nb,
                             SimBit (*logic_fn)(const SimValue &, const SimValue &),
                             bool (*f64_fn)(f64, f64),
                             bool (*i64_fn)(i64, i64))
{
    VarType vt = na->var_type();
    // real / shortreal
    if (vt == VarType::kReal || vt == VarType::kShortReal)
    {
        bool is_double = (vt == VarType::kReal);
        f64 fa = is_double ? std::bit_cast<f64>(na->value().val)
                           : static_cast<f64>(std::bit_cast<f32>(static_cast<u32>(na->value().val)));
        f64 fb = is_double ? std::bit_cast<f64>(nb->value().val)
                           : static_cast<f64>(std::bit_cast<f32>(static_cast<u32>(nb->value().val)));
        u64 s = f64_fn(fa, fb) ? 1 : 0;
        return SimValue(1, s, 0);
    }

    if (na->width() <= 64 && nb->width() <= 64)
    {
        if (na->value().valX | nb->value().valX)
            return SimValue::unknown(1);
        i64 sa = sign_extend(na->width(), na->value().val, na->is_signed());
        i64 sb = sign_extend(nb->width(), nb->value().val, nb->is_signed());
        u64 s = i64_fn(sa, sb) ? 1 : 0;
        return SimValue(1, s, 0);
    }

    // kLogic (无符号) 或 kLogicSigned 宽度 > 64 → 回退到逻辑比较
    return cmp_result(logic_fn(na->value(), nb->value()));
}

// ---- Eq (==) ----
SimValue PrimEq::compute_output()
{
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return compare_eq(a, b); }, [](f64 a, f64 b) { return a == b; }, [](i64 a, i64 b) { return a == b; });
}

// ---- Neq (!=) ----
SimValue PrimNeq::compute_output()
{
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return compare_neq(a, b); }, [](f64 a, f64 b) { return a != b; }, [](i64 a, i64 b) { return a != b; });
}

// ---- CaseEq / CaseNeq (=== / !==) ----
SimValue PrimCaseEq::compute_output()
{
    return cmp_result(compare_case_eq(inputs_[0]->value(), inputs_[1]->value()));
}
SimValue PrimCaseNeq::compute_output()
{
    return cmp_result(compare_case_neq(inputs_[0]->value(), inputs_[1]->value()));
}

// ---- Lt ----
SimValue PrimLt::compute_output()
{
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return lt(a, b); }, [](f64 a, f64 b) { return a < b; }, [](i64 a, i64 b) { return a < b; });
}

// ---- Gt ----
SimValue PrimGt::compute_output()
{
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return gt(a, b); }, [](f64 a, f64 b) { return a > b; }, [](i64 a, i64 b) { return a > b; });
}

// ---- Lte ----
SimValue PrimLte::compute_output()
{
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return lte(a, b); }, [](f64 a, f64 b) { return a <= b; }, [](i64 a, i64 b) { return a <= b; });
}

// ---- Gte ----
SimValue PrimGte::compute_output()
{
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return gte(a, b); }, [](f64 a, f64 b) { return a >= b; }, [](i64 a, i64 b) { return a >= b; });
}

} // namespace xsim
