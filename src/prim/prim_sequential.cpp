/**
 * @file prim_sequential.cpp
 * @brief 时序原语 — DFF / Latch
 */
#include "prim/prim_sequential.h"
#include "output/netlist_dump.h"

namespace xsim {

// ---- DFF serialization ----
void PrimDff::serialize_extra(ZVector<u8> &out) const
{
    out.push_back(static_cast<u8>(clk_edge_));
    out.push_back(static_cast<u8>(rst_edge_));
    out.push_back(static_cast<u8>(prev_clk_));
}
void PrimDff::deserialize_extra(const u8 *&data, u32 &remaining)
{
    clk_edge_ = static_cast<EdgeType>(data[0]);
    rst_edge_ = static_cast<EdgeType>(data[1]);
    prev_clk_ = static_cast<SimBit>(data[2]);
    data += 3;
    remaining -= 3;
}

// ---- DFF ----
PrimDff::PrimDff(EdgeType clk_edge) : clk_edge_(clk_edge), prev_clk_(SimBit::kX) {}

void PrimDff::set_clk(Node *node) { set_input(0, node); }
void PrimDff::set_d(Node *node) { set_input(1, node); }
void PrimDff::set_rst(Node *node, EdgeType rst_edge)
{
    if (node)
    {
        set_input(2, node);
        rst_edge_ = rst_edge;
    }
}

SimValue PrimDff::compute_output()
{
    return output_->value();
}

/// 将 SimValue 截断到指定宽度
static SimValue trunc_to_width(const SimValue &src, u32 target_w)
{
    if (src.width() == target_w)
        return src;
    SimValue r(target_w);
    r.set_all(0, 0);
    usize nw = r.num_words();
    for (usize i = 0; i < nw; ++i)
    {
        r.word_val_ref(i) = src.word_val(i);
#ifndef XSIM_VALUE_2
        r.word_valX_ref(i) = src.word_valX(i);
#endif
    }
    u64 lm = (target_w % 64 == 0) ? ~0ull : ((1ull << (target_w % 64)) - 1);
    r.word_val_ref(nw - 1) &= lm;
#ifndef XSIM_VALUE_2
    r.word_valX_ref(nw - 1) &= lm;
#endif
    return r;
}

SimValue PrimDff::eval(Time now)
{
    (void)now;

    Node *clk_node = input(0);
    Node *rst_node = input_count() > 2 ? input(2) : nullptr;
    ZASSERT(clk_node && clk_node->width() == 1);

    // 异步复位
    if (rst_node)
    {
        ZASSERT(rst_node->width() == 1);
        SimBit rst_v = rst_node->value().to_bit();
        bool rst_en = (rst_edge_ == EdgeType::kPosedge && rst_v == SimBit::k1) || (rst_edge_ == EdgeType::kNegedge && rst_v == SimBit::k0);
        if (rst_en)
        {
            return SimValue::zero(output_->width());
        }
    }

    SimBit cur_clk = clk_node->value().to_bit();

    bool edge = (clk_edge_ == EdgeType::kPosedge && cur_clk == SimBit::k1 && prev_clk_ == SimBit::k0) || (clk_edge_ == EdgeType::kNegedge && cur_clk == SimBit::k0 && prev_clk_ == SimBit::k1);

    prev_clk_ = cur_clk;

    if (edge)
        return trunc_to_width(input(1)->value(), output_->width());

    return output_->value();
}

// ---- Latch serialization ----
void PrimLatch::serialize_extra(ZVector<u8> &out) const
{
    out.push_back(static_cast<u8>(prev_enable_));
}
void PrimLatch::deserialize_extra(const u8 *&data, u32 &remaining)
{
    prev_enable_ = static_cast<SimBit>(data[1]);
    data += 1;
    remaining -= 1;
}

// ---- Latch ----
void PrimLatch::set_en(Node *node)
{
    set_input(0, node);
    prev_enable_ = SimBit::kX;
}
void PrimLatch::set_d(Node *node) { set_input(1, node); }

SimValue PrimLatch::compute_output()
{
    return output_->value();
}

SimValue PrimLatch::eval(Time now)
{
    (void)now;

    Node *en_node = input(0), *d_node = input(1);

    ZASSERT(en_node && d_node && en_node->width() == 1);

    bool enabled = en_node->value().to_bit() == SimBit::k1;
    if (enabled)
        return d_node->value();
    return output_->value();
}

} // namespace xsim
