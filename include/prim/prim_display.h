/**
 * @file prim_display.h
 * @brief PrimDisplay — $display/$write 系统函数
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-20
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * inputs_[0..N] = 格式参数 (信号节点), format_ = 格式字符串
 * eval 时: 解析 format_, 用输入节点当前值替换格式符, 输出到 stdout
 */
#pragma once
#include "prim/prim_base.h"

namespace xsim {

/// 格式字符串 + 参数值 → 最终输出 (scheduler $monitor 也需要)
ZString format_display(const ZString &fmt, const ZVector<Node *> &args);

class PrimDisplay : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kDisplay; }
    void set_format(ZString fmt) { format_ = std::move(fmt); }
    bool is_newline() const { return newline_; }
    void set_newline(bool nl) { newline_ = nl; }

protected:
    SimValue compute_output() override;
    void serialize_extra(ZVector<u8> &out) const override;
    void deserialize_extra(const u8 *&data, u32 &remaining) override;

private:
    ZString format_;
    bool newline_ = true;  ///< $display 追加 \n, $write 不追加
    bool fired_ = false;   ///< 只执行一次
};

} // namespace xsim
