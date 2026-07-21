/**
 * @file prim_compare.cpp
 * @brief 比较原语 — VarType 感知，输出单 bit（kLogicSigned 符号扩展）
 */
#include "prim/prim_compare.h"
#include "value/logic.h"
#include <bit>

namespace xsim {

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

/// 符号扩展到 i64
static i64 sign_extend(u64 val, u32 width)
{
    if (width == 0 || width >= 64)
        return static_cast<i64>(val);
    u64 shift = 64 - width;
    return static_cast<i64>(val << shift) >> shift;
}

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
        SimValue r(1);
        r.val = f64_fn(fa, fb) ? 1 : 0;
#ifndef XSIM_VALUE_2
        r.valX = 0;
#endif
        return r;
    }
    // kLogicSigned → 符号扩展后有符号比较
    if (vt == VarType::kLogicSigned && na->width() <= 64)
    {
        i64 sa = sign_extend(extract_u64(na->value()), na->width());
        i64 sb = sign_extend(extract_u64(nb->value()), nb->width());
        SimValue r(1);
#ifndef XSIM_VALUE_2
        // 检查 X/Z
        bool has_x = false;
        for (usize i = 0; i < na->value().num_words(); ++i)
            if (na->value().word_valX(i) || nb->value().word_valX(i))
            {
                has_x = true;
                break;
            }
        if (has_x)
        {
            r.val = 1;
            r.valX = 1;
            return r;
        }
#endif
        r.val = i64_fn(sa, sb) ? 1 : 0;
#ifndef XSIM_VALUE_2
        r.valX = 0;
#endif
        return r;
    }
    // kLogic (无符号) 或 kLogicSigned 宽度 > 64 → 回退到逻辑比较
    return cmp_result(logic_fn(na->value(), nb->value()));
}

// ---- Eq ----
SimValue PrimEq::compute_output()
{
    ZASSERT(inputs_.size() >= 2);
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return eq_ieee(a, b); }, [](f64 a, f64 b) { return a == b; }, [](i64 a, i64 b) { return a == b; });
}

// ---- Neq ----
SimValue PrimNeq::compute_output()
{
    ZASSERT(inputs_.size() >= 2);
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return neq_ieee(a, b); }, [](f64 a, f64 b) { return a != b; }, [](i64 a, i64 b) { return a != b; });
}

// ---- CaseEq / CaseNeq (=== / !==) ----
SimValue PrimCaseEq::compute_output()
{
    ZASSERT(inputs_.size() >= 2);
    return cmp_result(compare_case_eq(inputs_[0]->value(), inputs_[1]->value()));
}
SimValue PrimCaseNeq::compute_output()
{
    ZASSERT(inputs_.size() >= 2);
    return cmp_result(compare_case_neq(inputs_[0]->value(), inputs_[1]->value()));
}

// ---- Lt ----
SimValue PrimLt::compute_output()
{
    ZASSERT(inputs_.size() >= 2);
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return lt(a, b); }, [](f64 a, f64 b) { return a < b; }, [](i64 a, i64 b) { return a < b; });
}

// ---- Gt ----
SimValue PrimGt::compute_output()
{
    ZASSERT(inputs_.size() >= 2);
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return gt(a, b); }, [](f64 a, f64 b) { return a > b; }, [](i64 a, i64 b) { return a > b; });
}

// ---- Lte ----
SimValue PrimLte::compute_output()
{
    ZASSERT(inputs_.size() >= 2);
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return lte(a, b); }, [](f64 a, f64 b) { return a <= b; }, [](i64 a, i64 b) { return a <= b; });
}

// ---- Gte ----
SimValue PrimGte::compute_output()
{
    ZASSERT(inputs_.size() >= 2);
    return cmp_dispatch(inputs_[0], inputs_[1], [](const SimValue &a, const SimValue &b) { return gte(a, b); }, [](f64 a, f64 b) { return a >= b; }, [](i64 a, i64 b) { return a >= b; });
}

} // namespace xsim
