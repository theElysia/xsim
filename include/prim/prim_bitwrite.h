/**
 * @file prim_bitwrite.h
 * @brief PrimBitWrite — 原位替换信号中的指定 bit 范围
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * inputs_[0] = new_val (要写入的值)
 * output_   = base (目标 Node)
 * msb_/lsb_ = 替换范围
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

class PrimBitWrite : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kBitWrite; }
    void set_range(u32 msb, u32 lsb)
    {
        msb_ = msb;
        lsb_ = lsb;
    }

protected:
    SimValue compute_output() override;
    void serialize_extra(ZVector<u8> &out) const override;
    void deserialize_extra(const u8 *&data, u32 &remaining) override;

private:
    u32 msb_ = 0;
    u32 lsb_ = 0;
};

} // namespace xsim
