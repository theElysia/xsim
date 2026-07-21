/**
 * @file prim_time.h
 * @brief PrimTime / PrimRandom — $time / $random 系统函数
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

/// $time — 返回当前仿真时间
class PrimTime : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kTime; }
protected:
    SimValue compute_output() override;
};

/// $random — 简单 LCG 伪随机数
class PrimRandom : public PrimBase {
public:
    explicit PrimRandom(int seed = 12345);
    PrimType prim_type() const override { return PrimType::kRandom; }

protected:
    SimValue compute_output() override;
    void serialize_extra(ZVector<u8> &out) const override;
    void deserialize_extra(const u8 *&data, u32 &remaining) override;

private:
    u64 seed_;
};

} // namespace xsim
