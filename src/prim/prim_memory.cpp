/**
 * @file prim_memory.cpp
 * @brief Memory 读写原语实现
 */
#include "prim/prim_memory.h"

namespace xsim {


// ============================================================================
// Serialization
// ============================================================================

void PrimBitRead::serialize_extra(ZVector<u8> &out) const
{
    out.insert(out.end(), reinterpret_cast<const u8 *>(&msb_),
               reinterpret_cast<const u8 *>(&msb_) + 4);
    out.insert(out.end(), reinterpret_cast<const u8 *>(&lsb_),
               reinterpret_cast<const u8 *>(&lsb_) + 4);
}

void PrimBitRead::deserialize_extra(const u8 *&data, u32 &remaining)
{
    msb_ = *reinterpret_cast<const u32 *>(data);
    lsb_ = *reinterpret_cast<const u32 *>(data+4);
    data += 8;
    remaining -= 8;
}

void PrimBitWrite::serialize_extra(ZVector<u8> &out) const
{
    out.insert(out.end(), reinterpret_cast<const u8 *>(&msb_),
               reinterpret_cast<const u8 *>(&msb_) + 4);
    out.insert(out.end(), reinterpret_cast<const u8 *>(&lsb_),
               reinterpret_cast<const u8 *>(&lsb_) + 4);
}

void PrimBitWrite::deserialize_extra(const u8 *&data, u32 &remaining)
{
    msb_ = *reinterpret_cast<const u32 *>(data);
    lsb_ = *reinterpret_cast<const u32 *>(data+4);
    data += 8;
    remaining -= 8;
}


// ============================================================================
// BitRead / BitWrite
// ============================================================================

SimValue PrimBitRead::compute_output()
{
    ZASSERT(inputs_.size() == 1);
    const SimValue &base = output_->value();
    const SimValue &newv = inputs_[0]->value();

    SimValue result(base);
    u32 write_width = msb_ - lsb_ + 1;

    // 逐字替换
    u32 word_lsb = lsb_ / kBitsPerWord;
    u32 bit_lsb = lsb_ % kBitsPerWord;
    u32 word_msb = msb_ / kBitsPerWord;

    for (u32 wi = word_lsb; wi <= word_msb; ++wi)
    {
        u64 src_v = 0;
#ifndef XSIM_VALUE_2
        u64 src_vx = 0;
#endif
        u32 src_offset = (wi - word_lsb) * kBitsPerWord;
        if (src_offset < newv.width())
        {
            usize sw = wi - word_lsb;
            src_v = newv.word_val(sw);
#ifndef XSIM_VALUE_2
            src_vx = newv.word_valX(sw);
#endif
        }

        u64 mask = ~0ull;
        if (wi == word_lsb)
            mask &= (~0ull << bit_lsb);
        if (wi == word_msb && (msb_ % kBitsPerWord) != 63)
            mask &= ((1ull << ((msb_ % kBitsPerWord) + 1)) - 1);

        u64 old_v = result.word_val(wi);
        result.word_val_ref(wi) = (old_v & ~mask) | ((src_v << bit_lsb) & mask);
#ifndef XSIM_VALUE_2
        u64 old_vx = result.word_valX(wi);
        result.word_valX_ref(wi) = (old_vx & ~mask) | ((src_vx << bit_lsb) & mask);
#endif
    }

    return result;
}


SimValue PrimBitWrite::compute_output()
{
    ZASSERT(inputs_.size() == 1);
    const SimValue &base = output_->value();
    const SimValue &newv = inputs_[0]->value();

    SimValue result(base);
    u32 write_width = msb_ - lsb_ + 1;

    // 逐字替换
    u32 word_lsb = lsb_ / kBitsPerWord;
    u32 bit_lsb = lsb_ % kBitsPerWord;
    u32 word_msb = msb_ / kBitsPerWord;

    for (u32 wi = word_lsb; wi <= word_msb; ++wi)
    {
        u64 src_v = 0;
#ifndef XSIM_VALUE_2
        u64 src_vx = 0;
#endif
        u32 src_offset = (wi - word_lsb) * kBitsPerWord;
        if (src_offset < newv.width())
        {
            usize sw = wi - word_lsb;
            src_v = newv.word_val(sw);
#ifndef XSIM_VALUE_2
            src_vx = newv.word_valX(sw);
#endif
        }

        u64 mask = ~0ull;
        if (wi == word_lsb)
            mask &= (~0ull << bit_lsb);
        if (wi == word_msb && (msb_ % kBitsPerWord) != 63)
            mask &= ((1ull << ((msb_ % kBitsPerWord) + 1)) - 1);

        u64 old_v = result.word_val(wi);
        result.word_val_ref(wi) = (old_v & ~mask) | ((src_v << bit_lsb) & mask);
#ifndef XSIM_VALUE_2
        u64 old_vx = result.word_valX(wi);
        result.word_valX_ref(wi) = (old_vx & ~mask) | ((src_vx << bit_lsb) & mask);
#endif
    }

    return result;
}


// ============================================================================
// Concat
// ============================================================================



// ============================================================================
// AddressRead / AddressWrite
// ============================================================================

// ---- PrimAddressRead — O(1) 读 ----
SimValue PrimAddressRead::compute_output()
{
    ZASSERT(inputs_.size() >= 2);
    u64 addr = inputs_[0]->value().word_val(0);
    if (inputs_[0]->value().word_valX(0) != 0)
    {
        return SimValue::unknown(output_->width());
    }
    usize idx = static_cast<usize>(addr) + 1;
    if (idx < inputs_.size())
        return inputs_[idx]->value();
    return SimValue::unknown(output_->width());
}

// ---- PrimAddressWrite — O(1) 写 ----
SimValue PrimAddressWrite::eval(Time now)
{
    (void)now;
    if (inputs_.size() < 2)
        return SimValue(0);

    u64 addr = inputs_[0]->value().word_val(0);
    if (inputs_[0]->value().word_valX(0) != 0)
        return output_->value();

    const SimValue &wdata = inputs_[1]->value();
    usize idx = static_cast<usize>(addr) + 2; // skip addr + wdata
    if (idx < inputs_.size())
        inputs_[idx]->update_value(wdata);
    return output_->value();
}

} // namespace xsim
