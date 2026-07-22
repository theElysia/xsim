/**
 * @file prim_memory.h
 * @brief Memory 读写原语
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

/**
 * @brief 片段读
 *
 * inputs_[0]   operand
 * output_      result (截取片段)
 * msb_/lsb_    读取范围
 */
class PrimBitRead : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kBitRead; }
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


/**
 * @brief 片段写
 *
 * inputs_[0]   new_val (要写入的值)
 * output_      receiver (被部分写)
 * msb_/lsb_    替换范围
 */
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


/**
 * @brief 拼接
 *
 * inputs_[0..N]   operands
 * output_         result
 */
class PrimConcat : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kConcat; }

protected:
    SimValue compute_output() override;
};

/**
 * @brief 地址读
 *
 * inputs_[0]       address
 * inputs_[1..N]    word nodes
 * output_          selected word
 */
class PrimAddressRead : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kAddressRead; }

protected:
    SimValue compute_output() override;
};

/// O(1) 地址写: inputs_[0]=addr, inputs_[1]=wdata, inputs_[2..N]=word nodes
/// word 用 set_input_raw 加入 inputs_, 不注册 fanout (word 变化不应触发写 prim)

/**
 * @brief 地址写
 *
 * inputs_[0]       address
 * inputs_[1]       wdata
 * inputs_[2..N]    word nodes
 */
class PrimAddressWrite : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kAddressWrite; }
    /// 添加 word 节点 (只存引用, 不建立 fanout 边)
    void set_words(const ZVector<Node *> &words)
    {
        usize base = inputs_.size();
        inputs_.resize(base + words.size());
        for (usize i = 0; i < words.size(); ++i)
            inputs_[base + i] = words[i];
    }
    SimValue eval(Time now) override;

protected:
    SimValue compute_output() override { return SimValue(1); }
};

} // namespace xsim
