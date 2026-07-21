/**
 * @file prim_memory.cpp
 * @brief Memory 读写原语实现
 */
#include "prim/prim_memory.h"

namespace xsim {

// ---- Serialization (PrimAddressWrite) ----
void PrimAddressWrite::serialize_extra(ZVector<u8> &out) const {
    // word 数 = inputs_.size() - 2 (addr + wdata)
    u16 wc = static_cast<u16>(inputs_.size() > 2 ? inputs_.size() - 2 : 0);
    out.insert(out.end(), reinterpret_cast<const u8 *>(&wc),
               reinterpret_cast<const u8 *>(&wc) + 2);
}
void PrimAddressWrite::deserialize_extra(const u8 *&data, u32 &remaining) {
    // word 数已存在 extra data 中; inputs_ 由 reconnect_prims 重建
    // (reader 对 inputs_[2+] 用 set_input_raw, 不加 fanout)
    u16 wc = *reinterpret_cast<const u16 *>(data); data += 2; remaining -= 2;
    (void)wc;  // word count 用于校验, 实际 inputs_ 已由 reader 填充
}
// ----

// ---- PrimAddressRead — O(1) 读 ----
SimValue PrimAddressRead::compute_output() {
    ZASSERT(inputs_.size() >= 2);
    u64 addr = inputs_[0]->value().word_val(0);
    if (inputs_[0]->value().word_valX(0) != 0) {
        SimValue x(output_->width()); x.set_all(1, 1); return x;
    }
    usize idx = static_cast<usize>(addr) + 1;
    if (idx < inputs_.size())
        return inputs_[idx]->value();
    SimValue x(output_->width()); x.set_all(1, 1); return x;
}

// ---- PrimAddressWrite — O(1) 写 ----
SimValue PrimAddressWrite::eval(Time now) {
    (void)now;
    if (inputs_.size() < 2) return SimValue(0);

    u64 addr = inputs_[0]->value().word_val(0);
    if (inputs_[0]->value().word_valX(0) != 0)
        return output_->value();

    const SimValue &wdata = inputs_[1]->value();
    usize idx = static_cast<usize>(addr) + 2;  // skip addr + wdata
    if (idx < inputs_.size())
        inputs_[idx]->update_value(wdata);
    return output_->value();
}

} // namespace xsim
