/**
 * @file value.inl
 * @brief SimValue 内联实现（包含于 value.h 末尾）
 */
#pragma once

namespace xsim {

// ============================================================================
// 内部辅助
// ============================================================================

inline u64 last_word_mask(u32 width)
{
    usize rem = width % kBitsPerWord;
    if (rem == 0)
        return ~0ull;
    return (1ull << rem) - 1;
}

inline u64 fill_u64(u64 bit)
{
    return bit ? ~0ull : 0ull;
}

// ============================================================================
// 构造 / 析构
// ============================================================================

inline SimValue SimValue::mask_short(u32 width, u64 _val, u64 _valX)
{
    u64 mask = (1ull << width) - 1;
    _val &= mask;
    _valX &= mask;
    return SimValue(width, _val, _valX);
}

inline SimValue SimValue::mask_create(u32 width, const SimValue &other)
{
    if (width <= 64 && other.width_ <= 64)
    {
        return mask_short(width, other.val, other.valX);
    }
    SimValue ret = SimValue::zero(width);
    usize w1 = ret.num_words();
    usize w2 = other.num_words();
    usize wub = std::min(w1, w2) - 1;
    for (usize i = 0; i < wub; i++)
    {
        ret.word_val_ref(i) = other.word_val(i);
        ret.word_valX_ref(i) = other.word_valX(i);
    }
    u64 mask = (1ull << (width % kBitsPerWord)) - 1;
    ret.word_val_ref(wub) = other.word_val(wub) & mask;
    ret.word_valX_ref(wub) = other.word_valX(wub) & mask;
    return ret;
}

inline SimValue SimValue::zero(u32 width)
{
    SimValue ret;
    ret.width_ = width;
    if (width <= kBitsPerWord)
        return ret;
    usize nw = (width + kBitsPerWord - 1) / kBitsPerWord;
    ret.val = reinterpret_cast<u64>((new u64[nw](0)));
    ret.valX = reinterpret_cast<u64>((new u64[nw](0)));
    return ret;
}

inline SimValue SimValue::unknown(u32 width)
{
    return SimValue(width);
}

inline SimValue::SimValue(u32 width) : width_(width)
{
    if (width == 0)
        return;
    if (is_inline())
    {
#ifdef XSIM_VALUE_2
        val = 0ull;
#else
        val = ~0ull;
        valX = ~0ull;
        u64 lmask = last_word_mask(width);
        val &= lmask;
        valX &= lmask;
#endif
    } else
    {
        usize nw = num_words();
#ifdef XSIM_VALUE_2
        u64 *v = new u64[nw](0ull);
        val = reinterpret_cast<u64>(v);
#else
        u64 *v = new u64[nw](~0ull);
        u64 *vx = new u64[nw](~0ull);
        val = reinterpret_cast<u64>(v);
        valX = reinterpret_cast<u64>(vx);
        u64 lmask = last_word_mask(width);
        vx[nw - 1] &= lmask;
        v[nw - 1] &= lmask;
#endif
    }
}

inline SimValue::SimValue(const SimValue &other)
    : val(other.val)
#ifndef XSIM_VALUE_2
      ,
      valX(other.valX)
#endif
      ,
      width_(other.width_)
{
    if (!other.is_inline() && other.width_ > 0)
        copy_ptr_from(other);
}

inline SimValue::SimValue(SimValue &&other) noexcept
    : val(other.val)
#ifndef XSIM_VALUE_2
      ,
      valX(other.valX)
#endif
      ,
      width_(other.width_)
{
    other.width_ = 0;
    other.val = 0;
#ifndef XSIM_VALUE_2
    other.valX = 0;
#endif
}

inline SimValue &SimValue::operator=(const SimValue &other)
{
    if (this == &other)
        return *this;
    free_ptr();
    width_ = other.width_;
    val = other.val;
#ifndef XSIM_VALUE_2
    valX = other.valX;
#endif
    if (!other.is_inline() && other.width_ > 0)
        copy_ptr_from(other);
    return *this;
}

inline SimValue &SimValue::operator=(SimValue &&other) noexcept
{
    if (this == &other)
        return *this;
    free_ptr();
    width_ = other.width_;
    val = other.val;
#ifndef XSIM_VALUE_2
    valX = other.valX;
#endif
    other.width_ = 0;
    other.val = 0;
#ifndef XSIM_VALUE_2
    other.valX = 0;
#endif
    return *this;
}

inline SimValue::~SimValue() { free_ptr(); }

// ============================================================================
// 内部内存管理
// ============================================================================

inline void SimValue::free_ptr()
{
    if (!is_inline())
    {
        delete[] reinterpret_cast<u64 *>(val);
#ifndef XSIM_VALUE_2
        delete[] reinterpret_cast<u64 *>(valX);
        valX = 0;
#endif
        val = 0;
        width_ = 0;
    }
}

inline void SimValue::copy_ptr_from(const SimValue &other)
{
    ZASSERT(!other.is_inline());
    usize nw = other.num_words();
    u64 *v = new u64[nw];
    const u64 *ov = reinterpret_cast<const u64 *>(other.val);
    for (usize i = 0; i < nw; ++i)
        v[i] = ov[i];
    val = reinterpret_cast<u64>(v);
#ifndef XSIM_VALUE_2
    u64 *vx = new u64[nw];
    const u64 *ovx = reinterpret_cast<const u64 *>(other.valX);
    for (usize i = 0; i < nw; ++i)
        vx[i] = ovx[i];
    valX = reinterpret_cast<u64>(vx);
#endif
}

// ============================================================================
// 比较 — 2 值模式跳过 valX
// ============================================================================

inline bool SimValue::eq(const SimValue &other) const
{
    if (width_ != other.width_)
        return false;

    if (is_inline())
    {
#ifdef XSIM_VALUE_2
        return val == other.val;
#else
        return val == other.val && valX == other.valX;
#endif
    }

    usize nw = num_words();
    const u64 *v = reinterpret_cast<const u64 *>(val);
    const u64 *ov = reinterpret_cast<const u64 *>(other.val);
#ifdef XSIM_VALUE_2
    for (usize i = 0; i < nw; ++i)
        if (v[i] != ov[i])
            return false;
#else
    const u64 *vx = reinterpret_cast<const u64 *>(valX);
    const u64 *ovx = reinterpret_cast<const u64 *>(other.valX);
    for (usize i = 0; i < nw; ++i)
        if (v[i] != ov[i] || vx[i] != ovx[i])
            return false;
#endif
    return true;
}

// ============================================================================
// 全宽度操作
// ============================================================================

inline void SimValue::set_all(u64 val_bit, u64 valX_bit)
{
    u64 vm = fill_u64(val_bit);
#ifndef XSIM_VALUE_2
    u64 vxm = fill_u64(valX_bit);
#endif

    if (is_inline())
    {
        val = vm & last_word_mask(width_);
#ifndef XSIM_VALUE_2
        valX = vxm & last_word_mask(width_);
#endif
    } else
    {
        usize nw = num_words();
        u64 *v = reinterpret_cast<u64 *>(val);
        for (usize i = 0; i < nw - 1; ++i)
            v[i] = vm;
        v[nw - 1] = vm & last_word_mask(width_);
#ifndef XSIM_VALUE_2
        u64 *vx = reinterpret_cast<u64 *>(valX);
        for (usize i = 0; i < nw - 1; ++i)
            vx[i] = vxm;
        vx[nw - 1] = vxm & last_word_mask(width_);
#endif
    }
}

inline void SimValue::write_word(usize wi, u64 v, u64 vx, u64 mask)
{
    u64 &dw = word_val_ref(wi);
    dw = (dw & ~mask) | (v & mask);
#ifndef XSIM_VALUE_2
    u64 &dwx = word_valX_ref(wi);
    dwx = (dwx & ~mask) | (vx & mask);
#endif
    if (wi == num_words() - 1 && width_ % kBitsPerWord != 0)
    {
        u64 lmask = last_word_mask(width_);
        dw &= lmask;
#ifndef XSIM_VALUE_2
        dwx &= lmask;
#endif
    }
}

// ============================================================================
// 调试
// ============================================================================

inline ZString SimValue::to_string() const
{
    if (width_ == 0)
        return "<empty>";
    ZString s;
    s.reserve(width_);
    for (usize idx = 0; idx < width_; ++idx)
    {
        u32 i = static_cast<u32>(width_ - 1 - idx);
        switch (bit(i))
        {
        case SimBit::k0:
            s += '0';
            break;
        case SimBit::k1:
            s += '1';
            break;
        case SimBit::kZ:
            s += 'Z';
            break;
        case SimBit::kX:
            s += 'X';
            break;
        }
    }
    return s;
}

} // namespace xsim
