/**
 * @file prim_sequential.h
 * @brief 时序原语 — DFF / Latch
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

/// 边沿触发类型
enum class EdgeType : u8 { kPosedge,
                           kNegedge };

/// D 触发器 (posedge/negedge + 异步复位)
class PrimDff : public PrimBase {
public:
    explicit PrimDff(EdgeType clk_edge = EdgeType::kPosedge);
    PrimType prim_type() const override { return PrimType::kDff; }
    void set_clk(Node *node);
    void set_d(Node *node);
    void set_rst(Node *node, EdgeType rst_edge = EdgeType::kNegedge);
    SimValue eval(Time now) override;
    SimBit prev_clk() const { return prev_clk_; }

protected:
    SimValue compute_output() override;
    void serialize_extra(ZVector<u8> &out) const override;
    void deserialize_extra(const u8 *&data, u32 &remaining) override;

private:
    EdgeType clk_edge_;
    EdgeType rst_edge_ = EdgeType::kNegedge; ///< 复位边沿 (决定 active-low/high)
    SimBit prev_clk_;
};

/// D 锁存器（使能高电平透明）
class PrimLatch : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kLatch; }
    void set_en(Node *node);
    void set_d(Node *node);
    SimValue eval(Time now) override;

protected:
    SimValue compute_output() override;
    void serialize_extra(ZVector<u8> &out) const override;
    void deserialize_extra(const u8 *&data, u32 &remaining) override;

private:
    SimBit prev_enable_;
};

} // namespace xsim
