/**
 * @file prim_memory.h
 * @brief Memory 读写原语 — O(1) 地址解码
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

/// O(1) 地址读: inputs_[0]=addr, inputs_[1..N]=word nodes → output=selected word
class PrimAddressRead : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kAddressRead; }
protected:
    SimValue compute_output() override;
};

/// O(1) 地址写: inputs_[0]=addr, inputs_[1]=wdata, inputs_[2..N]=word nodes
/// word 用 set_input_raw 加入 inputs_, 不注册 fanout (word 变化不应触发写 prim)
class PrimAddressWrite : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kAddressWrite; }
    /// 添加 word 节点 (只存引用, 不建立 fanout 边)
    void set_words(const ZVector<Node *> &words) {
        usize base = inputs_.size();
        inputs_.resize(base + words.size());
        for (usize i = 0; i < words.size(); ++i)
            inputs_[base + i] = words[i];
    }
    SimValue eval(Time now) override;

protected:
    SimValue compute_output() override { return SimValue(1); }
    void serialize_extra(ZVector<u8> &out) const override;
    void deserialize_extra(const u8 *&data, u32 &remaining) override;
};

} // namespace xsim
