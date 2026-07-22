/**
 * @file logic.inl
 * @brief 值运算层内联 — 2值/4值双版本, 函数级 #ifdef
 */
#pragma once

namespace xsim {

// ============================================================================
// binary_op / unary_op — 2值: 2-arg→u64, 4值: 4-arg→pair
// ============================================================================

#ifdef XSIM_VALUE_2

template <typename F>
inline SimValue binary_op(const SimValue &a, const SimValue &b, bool mask, F &&op)
{
    ZASSERT(a.width() == b.width());
    if (a.is_inline())
    {
        auto rv = op(a.val, b.val);
        if (mask)
        {
            u64 lmask = (1ull << a.width()) - 1;
            rv &= lmask;
        }
        return SimValue(a.width(), rv);
    }

    SimValue result(a.width());
    usize nw = a.num_words();
    for (usize i = 0; i < nw; ++i)
        result.word_val_ref(i) = op(a.word_val(i), b.word_val(i));
    if (mask && (a.width() % kBitsPerWord != 0))
    {
        u64 lmask = (1ull << (a.width() % kBitsPerWord)) - 1;
        result.word_val_ref(nw - 1) &= lmask;
    }
    return result;
}

template <typename F>
inline SimValue unary_op(const SimValue &a, bool mask, F &&op)
{
    if (a.is_inline())
    {
        auto rv = op(a.val);
        if (mask)
        {
            u64 lmask = (1ull << a.width()) - 1;
            rv &= lmask;
        }
        return SimValue(a.width(), rv);
    }

    SimValue result(a.width());
    usize nw = a.num_words();
    for (usize i = 0; i < nw; ++i)
        result.word_val_ref(i) = op(a.word_val(i));
    if (mask && (a.width() % kBitsPerWord != 0))
    {
        u64 lmask = (1ull << (a.width() % kBitsPerWord)) - 1;
        result.word_val_ref(nw - 1) &= lmask;
    }
    return result;
}

#else

template <typename F>
inline SimValue binary_op(const SimValue &a, const SimValue &b, bool mask, F &&op)
{
    // if (a.width() != b.width())
    //     printf("wd %u %u %lu\n", a.width(), b.width(), op(1, 0, 1, 0).first);
    // ZASSERT(a.width() == b.width());
    if (a.is_inline())
    {
        auto [rv, rvx] = op(a.val, a.valX, b.val, b.valX);
        if (mask)
        {
            u64 lmask = (1ull << a.width()) - 1;
            rv &= lmask;
            rvx &= lmask;
        }
        return SimValue(a.width(), rv, rvx);
    }

    SimValue result(a.width());
    usize nw = a.num_words();
    for (usize i = 0; i < nw; ++i)
    {
        auto [rv, rvx] = op(a.pval(i), a.pvalX(i), b.pval(i), b.pvalX(i));
        result.pval(i) = rv;
        result.pvalX(i) = rvx;
    }
    if (mask && (a.width() % kBitsPerWord != 0))
    {
        u64 lmask = (1ull << (a.width() % kBitsPerWord)) - 1;
        result.pval(nw - 1) &= lmask;
        result.pvalX(nw - 1) &= lmask;
    }
    return result;
}

template <typename F>
inline SimValue unary_op(const SimValue &a, bool mask, F &&op)
{
    if (a.is_inline())
    {
        auto [rv, rvx] = op(a.val, a.valX);
        if (mask)
        {
            u64 lmask = (1ull << a.width()) - 1;
            rv &= lmask;
            rvx &= lmask;
        }
        return SimValue(a.width(), rv, rvx);
    }

    SimValue result(a.width());
    usize nw = a.num_words();
    for (usize i = 0; i < nw; ++i)
    {
        auto [rv, rvx] = op(a.pval(i), a.pvalX(i));
        result.pval(i) = rv;
        result.pvalX(i) = rvx;
    }
    if (mask && (a.width() % kBitsPerWord != 0))
    {
        u64 lmask = (1ull << (a.width() % kBitsPerWord)) - 1;
        result.pval(nw - 1) &= lmask;
        result.pvalX(nw - 1) &= lmask;
    }
    return result;
}

#endif

// ============================================================================
// 按位逻辑
// ============================================================================

inline SimValue bitwise_and(const SimValue &a, const SimValue &b)
{
#ifdef XSIM_VALUE_2
    return binary_op(a, b, false, [](u64 av, u64 bv) { return av & bv; });
#else
    return binary_op(a, b, false, [](u64 av, u64 avx, u64 bv, u64 bvx) -> ZPair<u64, u64> {
        u64 r0 = (~av & ~avx) | (~bv & ~bvx);
        u64 r1 = (av & ~avx) & (bv & ~bvx);
        u64 rx = ~r0 & ~r1;
        return {~r0, rx};
    });
#endif
}

inline SimValue bitwise_or(const SimValue &a, const SimValue &b)
{
#ifdef XSIM_VALUE_2
    return binary_op(a, b, false, [](u64 av, u64 bv) -> u64 { return av | bv; });
#else
    return binary_op(a, b, false, [](u64 av, u64 avx, u64 bv, u64 bvx) -> ZPair<u64, u64> {
        u64 r0 = (~av & ~avx) & (~bv & ~bvx);
        u64 r1 = (av & ~avx) | (bv & ~bvx);
        u64 rx = ~r0 & ~r1;
        return {r1 | rx, rx}; // rx→X bias (Z→X)
    });
#endif
}

inline SimValue bitwise_xor(const SimValue &a, const SimValue &b)
{
#ifdef XSIM_VALUE_2
    return binary_op(a, b, false, [](u64 av, u64 bv) -> u64 { return av ^ bv; });
#else
    return binary_op(a, b, false, [](u64 av, u64 avx, u64 bv, u64 bvx) -> ZPair<u64, u64> {
        u64 rx = avx | bvx;
        return {av ^ bv | rx, rx}; // Z→X conversion
    });
#endif
}

inline SimValue bitwise_not(const SimValue &a)
{
#ifdef XSIM_VALUE_2
    return unary_op(a, true, [](u64 av) -> u64 { return ~av; });
#else
    return unary_op(a, true, [](u64 av, u64 avx) -> ZPair<u64, u64> {
        return {~av | avx, avx}; // Z→X conversion
    });
#endif
}

inline SimValue bitwise_nand(const SimValue &a, const SimValue &b) { return bitwise_not(bitwise_and(a, b)); }
inline SimValue bitwise_nor(const SimValue &a, const SimValue &b) { return bitwise_not(bitwise_or(a, b)); }
inline SimValue bitwise_xnor(const SimValue &a, const SimValue &b) { return bitwise_not(bitwise_xor(a, b)); }

// ============================================================================
// 归约 — 2值: 纯位运算
// ============================================================================

inline SimBit and_reduce(const SimValue &v)
{
    usize nw = v.num_words();
#ifdef XSIM_VALUE_2
    for (usize i = 0; i < nw - 1; ++i)
        if (v.word_val(i) != (~0ull))
            return SimBit::k0;
    u64 r = v.word_val(nw - 1);
    u64 lmask = (v.width() % kBitsPerWord == 0) ? ~0ull : ((1ull << (v.width() % kBitsPerWord)) - 1);
    return (r == lmask) ? SimBit::k1 : SimBit::k0;
#else
    u64 rx = 0;
    for (usize i = 0; i < nw - 1; ++i)
    {
        u64 vr = v.word_val(i), vrx = v.word_valX(i);
        if ((vr | vrx) != (~0ull))
            return SimBit::k0;
        rx |= vrx;
    }
    u64 lr = v.word_val(nw - 1), lrx = v.word_valX(nw - 1);
    u64 lmask = (v.width() % kBitsPerWord == 0) ? ~0ull : ((1ull << (v.width() % kBitsPerWord)) - 1);
    if ((lr | lrx) != lmask)
        return SimBit::k0;
    return (rx | lrx) ? SimBit::kX : SimBit::k1;
#endif
}

inline SimBit or_reduce(const SimValue &v)
{
    usize nw = v.num_words();
#ifdef XSIM_VALUE_2
    for (usize i = 0; i < nw; ++i)
        if (v.word_val(i) != (0ull))
            return SimBit::k1;
    return SimBit::k0;
#else
    u64 rx = 0;
    for (usize i = 0; i < nw; ++i)
    {
        u64 vr = v.word_val(i), vrx = v.word_valX(i);
        if ((vr & ~vrx) != (0ull))
            return SimBit::k1;
        rx |= vrx;
    }
    return rx ? SimBit::kX : SimBit::k0;
#endif
}

inline SimBit xor_reduce(const SimValue &v)
{
    usize nw = v.num_words();
    u64 r = 0;
#ifdef XSIM_VALUE_2
    for (usize i = 0; i < nw; ++i)
        r ^= v.word_val(i);
    u64 lmask = (v.width() % kBitsPerWord == 0) ? ~0ull : ((1ull << (v.width() % kBitsPerWord)) - 1);
    return (__builtin_popcountll(r & lmask) & 1) ? SimBit::k1 : SimBit::k0;
#else
    u64 rx = 0;
    for (usize i = 0; i < nw; ++i)
    {
        r ^= v.word_val(i);
        rx |= v.word_valX(i);
    }
    if (rx)
        return SimBit::kX;
    u64 lmask = (v.width() % kBitsPerWord == 0) ? ~0ull : ((1ull << (v.width() % kBitsPerWord)) - 1);
    return (__builtin_popcountll(r & lmask) & 1) ? SimBit::k1 : SimBit::k0;
#endif
}

// ============================================================================
// 比较 — 2值: 纯数值
// ============================================================================

inline SimBit compare_eq(const SimValue &a, const SimValue &b)
{
    u32 wa = a.width(), wb = b.width();
    if (wa != wb)
    {
        // Zero-extend narrower operand to match wider
        u32 w = (wa > wb) ? wa : wb;
        usize nw = (w + 63) / 64;
        bool has_x = false;
        for (usize i = 0; i < nw; ++i)
        {
            u64 av = (i * 64 < wa) ? a.word_val(i) : 0;
            u64 bv = (i * 64 < wb) ? b.word_val(i) : 0;
#ifndef XSIM_VALUE_2
            u64 avx = (i * 64 < wa) ? a.word_valX(i) : 0;
            u64 bvx = (i * 64 < wb) ? b.word_valX(i) : 0;
            if (avx || bvx)
            {
                has_x = true;
                continue;
            }
#endif
            if (av != bv)
                return SimBit::k0;
        }
#ifndef XSIM_VALUE_2
        return has_x ? SimBit::kX : SimBit::k1;
#else
        return SimBit::k1;
#endif
    }
    usize nw = a.num_words();
#ifdef XSIM_VALUE_2
    for (usize i = 0; i < nw; ++i)
        if (a.word_val(i) != b.word_val(i))
            return SimBit::k0;
    return SimBit::k1;
#else
    bool has_x = false;
    for (usize i = 0; i < nw; ++i)
    {
        if (a.word_valX(i) || b.word_valX(i))
        {
            has_x = true;
            continue;
        }
        if (a.word_val(i) != b.word_val(i))
            return SimBit::k0;
    }
    return has_x ? SimBit::kX : SimBit::k1;
#endif
}
inline SimBit compare_neq(const SimValue &a, const SimValue &b)
{
    SimBit e = compare_eq(a, b);
    if (e == SimBit::kX)
        return e;
    return (e == SimBit::k0) ? SimBit::k1 : SimBit::k0;
}

inline SimBit compare_lt(const SimValue &a, const SimValue &b, bool sig_a, bool sig_b)
{
    u32 wa = a.width(), wb = b.width();
    if (wa != wb)
    {
        // Zero-extend narrower to wider for comparison
        u32 w = (wa > wb) ? wa : wb;
        if (w <= 64)
        {
            u64 av = (wa > 0) ? a.word_val(0) : 0;
            u64 bv = (wb > 0) ? b.word_val(0) : 0;
#ifndef XSIM_VALUE_2
            u64 avx = (wa > 0) ? a.word_valX(0) : 0;
            u64 bvx = (wb > 0) ? b.word_valX(0) : 0;
            if (avx || bvx)
                return SimBit::kX;
#endif
            if (sig_a && sig_b)
                return ((i64)av < (i64)bv) ? SimBit::k1 : SimBit::k0;
            return (av < bv) ? SimBit::k1 : SimBit::k0;
        }
        // Wide case: compare word by word
        // (use compare_eq for common prefix, then compare at first differing word)
        usize nw = (w + 63) / 64;
        for (usize i = nw; i > 0; --i)
        {
            u64 av = ((i - 1) * 64 < wa) ? a.word_val(i - 1) : 0;
            u64 bv = ((i - 1) * 64 < wb) ? b.word_val(i - 1) : 0;
#ifndef XSIM_VALUE_2
            u64 avx = ((i - 1) * 64 < wa) ? a.word_valX(i - 1) : 0;
            u64 bvx = ((i - 1) * 64 < wb) ? b.word_valX(i - 1) : 0;
            if (avx || bvx)
                return SimBit::kX;
#endif
            if (av < bv)
                return SimBit::k1;
            if (av > bv)
                return SimBit::k0;
        }
        return SimBit::k0;
    }
    u32 w = a.width();
#ifdef XSIM_VALUE_2
    if (w <= 64)
    {
        u64 av = a.word_val(0), bv = b.word_val(0);
        if (sig_a && sig_b)
            return ((i64)av < (i64)bv) ? SimBit::k1 : SimBit::k0;
        return (av < bv) ? SimBit::k1 : SimBit::k0;
    }
    return SimBit::k0;
#else
    if (w <= 64)
    {
        u64 av = a.word_val(0), bv = b.word_val(0);
        if (a.word_valX(0) || b.word_valX(0))
            return SimBit::kX;
        if (sig_a && sig_b)
            return ((i64)av < (i64)bv) ? SimBit::k1 : SimBit::k0;
        return (av < bv) ? SimBit::k1 : SimBit::k0;
    }
    SimBit e = compare_eq(a, b);
    if (e == SimBit::kX || e == SimBit::k1)
        return e;
    usize nw2 = a.num_words();
    for (usize i = nw2; i > 0; --i)
    {
        if (a.word_valX(i - 1) || b.word_valX(i - 1))
            return SimBit::kX;
        if (a.word_val(i - 1) < b.word_val(i - 1))
            return SimBit::k1;
        if (a.word_val(i - 1) > b.word_val(i - 1))
            return SimBit::k0;
    }
    return SimBit::k0;
#endif
}
inline SimBit compare_gt(const SimValue &a, const SimValue &b, bool sa, bool sb) { return compare_lt(b, a, sb, sa); }
inline SimBit compare_lte(const SimValue &a, const SimValue &b, bool sa, bool sb)
{
    SimBit g = compare_gt(a, b, sa, sb);
    return g == SimBit::kX ? g : (g == SimBit::k0 ? SimBit::k1 : SimBit::k0);
}
inline SimBit compare_gte(const SimValue &a, const SimValue &b, bool sa, bool sb)
{
    SimBit l = compare_lt(a, b, sa, sb);
    return l == SimBit::kX ? l : (l == SimBit::k0 ? SimBit::k1 : SimBit::k0);
}

// ============================================================================
// 移位 — 2值: 跳过 valX
// ============================================================================

inline SimValue shl(const SimValue &a, u32 amt)
{
    usize nw = a.num_words();
    u32 ws = amt / 64, bs = amt % 64;
    if (ws >= nw)
    {
        return SimValue::zero(a.width());
    }
    SimValue r(a.width());
    for (usize i = nw; i > ws; --i)
    {
        u64 v = a.word_val(i - 1 - ws) << bs;
        if (bs && i - 1 > ws)
            v |= a.word_val(i - 2 - ws) >> (64 - bs);
        r.word_val_ref(i - 1) = v;
#ifndef XSIM_VALUE_2
        u64 vx = a.word_valX(i - 1 - ws) << bs;
        if (bs && i - 1 > ws)
            vx |= a.word_valX(i - 2 - ws) >> (64 - bs);
        r.word_valX_ref(i - 1) = vx;
#endif
    }
    for (usize i = 0; i < ws; ++i)
    {
        r.word_val_ref(i) = 0;
#ifndef XSIM_VALUE_2
        r.word_valX_ref(i) = 0;
#endif
    }
    u64 lm = (a.width() % 64 == 0) ? ~0ull : ((1ull << (a.width() % 64)) - 1);
    r.word_val_ref(nw - 1) &= lm;
#ifndef XSIM_VALUE_2
    r.word_valX_ref(nw - 1) &= lm;
#endif
    return r;
}

inline SimValue shr(const SimValue &a, u32 amt)
{
    SimValue r = SimValue::zero(a.width());
    usize nw = a.num_words();
    u32 ws = amt / 64, bs = amt % 64;
    for (usize i = 0; i + ws < nw; ++i)
    {
        u64 v = a.word_val(i + ws) >> bs;
        if (bs && i + ws + 1 < nw)
            v |= a.word_val(i + ws + 1) << (64 - bs);
        r.word_val_ref(i) = v;
#ifndef XSIM_VALUE_2
        u64 vx = a.word_valX(i + ws) >> bs;
        if (bs && i + ws + 1 < nw)
            vx |= a.word_valX(i + ws + 1) << (64 - bs);
        r.word_valX_ref(i) = vx;
#endif
    }
    for (usize i = nw - ws; i < nw; ++i)
    {
        r.word_val_ref(i) = 0;
#ifndef XSIM_VALUE_2
        r.word_valX_ref(i) = 0;
#endif
    }
    return r;
}

inline SimValue ashr(const SimValue &a, u32 amt)
{
    u32 w = a.width();
    SimValue r(w);
    if (amt >= w)
    {
        // Shift by >= width: all bits become sign
        u64 sb = (a.word_val(a.num_words() - 1) >> ((w - 1) % 64)) & 1;
        r.set_all(sb, 0);
        return r;
    }
    usize nw = a.num_words();
    u64 sb = (a.word_val(nw - 1) >> ((w - 1) % 64)) & 1;
    u64 sign_word = sb ? ~0ull : 0ull;
    u32 ws = amt / 64, bs = amt % 64;
    // Logical shift
    for (usize i = 0; i + ws < nw; ++i)
    {
        u64 v = a.word_val(i + ws) >> bs;
        if (bs && i + ws + 1 < nw)
            v |= a.word_val(i + ws + 1) << (64 - bs);
        r.word_val_ref(i) = v;
#ifndef XSIM_VALUE_2
        u64 vx = a.word_valX(i + ws) >> bs;
        if (bs && i + ws + 1 < nw)
            vx |= a.word_valX(i + ws + 1) << (64 - bs);
        r.word_valX_ref(i) = vx;
#endif
    }
    // Fill completely shifted-out words
    for (usize i = nw - ws; i < nw; ++i)
    {
        r.word_val_ref(i) = sign_word;
#ifndef XSIM_VALUE_2
        r.word_valX_ref(i) = 0;
#endif
    }
    // Fill upper bs bits of the top remaining word
    if (bs > 0 && nw > ws)
    {
        usize top_i = nw - 1 - ws;
        // Bits [w-1 : w-bs] need sign fill
        u32 fill_start = w - bs;
        u32 fill_wi = fill_start / 64;
        u64 fill_mask = ~0ull << (fill_start % 64);
        if (fill_wi == top_i)
        {
            if (sb)
                r.word_val_ref(top_i) |= fill_mask;
            else
                r.word_val_ref(top_i) &= ~fill_mask;
#ifndef XSIM_VALUE_2
            r.word_valX_ref(top_i) &= ~fill_mask;
#endif
        } else
        {
            // Cross-word fill (rare: large shift of multi-word signal)
            if (sb)
                r.word_val_ref(fill_wi) |= fill_mask;
            else
                r.word_val_ref(fill_wi) &= ~fill_mask;
            for (u32 wi = fill_wi + 1; wi <= top_i; ++wi)
            {
                r.word_val_ref(wi) = sign_word;
#ifndef XSIM_VALUE_2
                r.word_valX_ref(wi) = 0;
#endif
            }
        }
    }
    u64 lm = (w % 64 == 0) ? ~0ull : ((1ull << (w % 64)) - 1);
    r.word_val_ref(nw - 1) &= lm;
#ifndef XSIM_VALUE_2
    r.word_valX_ref(nw - 1) &= lm;
#endif
    return r;
}

// ============================================================================
// 选择
// ============================================================================

inline SimValue select(const SimValue &cond, const SimValue &a, const SimValue &b)
{
    SimBit sb;
    if (cond.width() == 1)
        sb = cond.to_bit();
    else
        sb = or_reduce(cond);
    if (sb == SimBit::k1)
        return a;
    if (sb == SimBit::k0)
        return b;
    // cond=X/Z: same bits→that value, diff→X, X input→X
#ifdef XSIM_VALUE_2
    // 2-value: cond unknown → same bits pass through, diff bits become 1 (X bias)
    return binary_op(a, b, false, [](u64 av, u64 bv) { return av | bv; });
#else
    return binary_op(a, b, false, [](u64 av, u64 avx, u64 bv, u64 bvx) -> ZPair<u64, u64> {
        u64 x_in = avx | bvx;
        u64 same_val = ~(av ^ bv);        // bits where val matches
        u64 same = same_val & ~x_in;      // exclude X bits
        u64 diff_or_x = ~same;            // diff or X bits
        u64 rv = (same & av) | diff_or_x; // same→a, diff/X→1 (X bias)
        u64 rvx = diff_or_x;              // mark as unknown
        return {rv, rvx};
    });
#endif
}

// ============================================================================
// 算术 — 4值: X 随 carry 传播
// ============================================================================

inline u64 sign_extend(u32 width, u64 val, bool sign)
{
    ZASSERT(width > 0);
    if (!sign)
        return val;
    u64 sign_bit = 1 << (width - 1);
    if (sign_bit & val)
    {
        u64 mask = ~(sign_bit - 1);
        return val | mask;
    } else
        return val;
}

inline SimValue add(const SimValue &a, const SimValue &b, bool sign_a, bool sign_b)
{
    ZASSERT(a.width() <= 64 && b.width() <= 64);

    u64 va = sign_extend(a.width(), a.val, sign_a);
    u64 vb = sign_extend(b.width(), b.val, sign_b);
    u64 s = va + vb;
#ifdef XSIM_VALUE_2
    return SimValue(64, s);
#else
    u64 x = a.valX | b.valX;
    if (x)
    {
        u64 hm = ~((1ull << __builtin_ctzll(x)) - 1);
        s |= hm;
        return SimValue(64, s, hm);
    } else
    {
        return SimValue(64, s, 0);
    }
#endif
}

inline SimValue sub(const SimValue &a, const SimValue &b, bool sign_a, bool sign_b)
{
    ZASSERT(a.width() <= 64 && b.width() <= 64);

    u64 va = sign_extend(a.width(), a.val, sign_a);
    u64 vb = sign_extend(b.width(), b.val, sign_b);
    u64 s = va - vb;
#ifdef XSIM_VALUE_2
    return SimValue(64, s);
#else
    u64 x = a.valX | b.valX;
    if (x)
    {
        u64 hm = ~((1ull << __builtin_ctzll(x)) - 1);
        s |= hm;
        return SimValue(64, s, hm);
    } else
    {
        return SimValue(64, s, 0);
    }
#endif
}

inline SimValue mul(const SimValue &a, const SimValue &b, bool sign_a, bool sign_b)
{
    ZASSERT(a.width() <= 64 && b.width() <= 64);
    u64 x = a.valX | b.valX;
    if (x)
        return SimValue::unknown(64);
    u64 va = sign_extend(a.width(), a.val, sign_a);
    u64 vb = sign_extend(b.width(), b.val, sign_b);
    u64 s = va * vb;
    return SimValue(64, s, 0);
}

inline SimValue div(const SimValue &a, const SimValue &b, bool sign_a, bool sign_b)
{
    ZASSERT(a.width() <= 64 && b.width() <= 64);
    u64 x = a.valX | b.valX;
    if (x || b.val == 0)
        return SimValue::unknown(64);
    i64 va = sign_extend(a.width(), a.val, sign_a);
    i64 vb = sign_extend(b.width(), b.val, sign_b);
    i64 s = va / vb;
    return SimValue(64, s, 0);
}

inline SimValue mod(const SimValue &a, const SimValue &b, bool sign_a, bool sign_b)
{
    ZASSERT(a.width() <= 64 && b.width() <= 64);
    u64 x = a.valX | b.valX;
    if (x || b.val == 0)
        return SimValue::unknown(64);
    i64 va = sign_extend(a.width(), a.val, sign_a);
    i64 vb = sign_extend(b.width(), b.val, sign_b);
    i64 s = va % vb;
    return SimValue(64, s, 0);
}

// ============================================================================
// 结构化
// ============================================================================

inline SimValue bit_select(const SimValue &src, u32 msb, u32 lsb)
{
    ZASSERT(msb >= lsb && msb < src.width());
    u32 out_w = msb - lsb + 1;
    SimValue result(out_w);
    u32 wl = lsb / kBitsPerWord, bl = lsb % kBitsPerWord;
    usize nw = result.num_words();
    for (u32 wi = 0; wi < nw; ++wi)
    {
        u32 sw = wl + wi;
        u64 v = src.word_val(sw) >> bl;
        if (wi == nw - 1 && out_w % kBitsPerWord != 0)
            v &= (1ull << (out_w % kBitsPerWord)) - 1;
        result.word_val_ref(wi) = v;
#ifndef XSIM_VALUE_2
        u64 vx = src.word_valX(sw) >> bl;
        if (wi == nw - 1 && out_w % kBitsPerWord != 0)
            vx &= (1ull << (out_w % kBitsPerWord)) - 1;
        result.word_valX_ref(wi) = vx;
#endif
    }
    return result;
}

inline SimValue concat(const SimValue &a, const SimValue &b)
{
    u32 out_w = a.width() + b.width();
    SimValue result(out_w);
    if (out_w <= 64)
    {
        result.val = (a.word_val(0) << b.width()) | b.word_val(0);
#ifndef XSIM_VALUE_2
        result.valX = (a.word_valX(0) << b.width()) | b.word_valX(0);
#endif
        if (out_w < 64)
        {
            u64 m = (1ull << out_w) - 1;
            result.val &= m;
#ifndef XSIM_VALUE_2
            result.valX &= m;
#endif
        }
        return result;
    }
    usize nw_b = b.num_words(), nw_a = a.num_words();
    for (usize i = 0; i < nw_b; ++i)
    {
        result.word_val_ref(i) = b.word_val(i);
#ifndef XSIM_VALUE_2
        result.word_valX_ref(i) = b.word_valX(i);
#endif
    }
    for (usize i = 0; i < nw_a; ++i)
    {
        result.word_val_ref(nw_b + i) = a.word_val(i);
#ifndef XSIM_VALUE_2
        result.word_valX_ref(nw_b + i) = a.word_valX(i);
#endif
    }
    return result;
}

// ============================================================================
// Case equality (===) — val + valX both must match exactly
// ============================================================================

inline SimBit compare_case_eq(const SimValue &a, const SimValue &b)
{
    ZASSERT(a.width() == b.width());
    usize nw = a.num_words();
    for (usize i = 0; i < nw; ++i)
        if (a.word_val(i) != b.word_val(i) || a.word_valX(i) != b.word_valX(i))
            return SimBit::k0;
    return SimBit::k1;
}

inline SimBit compare_case_neq(const SimValue &a, const SimValue &b)
{
    return (compare_case_eq(a, b) == SimBit::k0) ? SimBit::k1 : SimBit::k0;
}

// ============================================================================
// 兼容旧 API
// ============================================================================

inline SimBit eq_ieee(const SimValue &a, const SimValue &b) { return compare_eq(a, b); }
inline SimBit neq_ieee(const SimValue &a, const SimValue &b) { return compare_neq(a, b); }
inline SimBit lt(const SimValue &a, const SimValue &b) { return compare_lt(a, b, false, false); }
inline SimBit gt(const SimValue &a, const SimValue &b) { return compare_gt(a, b, false, false); }
inline SimBit lte(const SimValue &a, const SimValue &b) { return compare_lte(a, b, false, false); }
inline SimBit gte(const SimValue &a, const SimValue &b) { return compare_gte(a, b, false, false); }

} // namespace xsim
