/**
 * @file memory.h
 * @brief Memory — 二维数组 (reg [W-1:0] mem [0:D-1])
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 每个 word 是独立 Node，兼容现有连接体系。
 * Memory 提供按址索引视图，以及基于 PrimMux/PrimEq 的读写原语构建。
 */
#pragma once
#include "netlist/node.h"

namespace xsim {

class Module;

class Memory {
public:
    /// @param name 内存名称
    /// @param word_width 每个 word 的位宽
    /// @param depth word 数量
    /// @param mod 所属模块（创建 word Node）
    Memory(ZString name, u32 word_width, u32 depth, Module &mod);

    /// checkpoint 加载用: 使用已有的 word Node 列表
    Memory(ZString name, u32 word_width, ZVector<Node *> words)
        : name_(std::move(name)), word_width_(word_width), words_(std::move(words)) {}

    const ZString &name() const { return name_; }
    u32 word_width() const { return word_width_; }
    u32 depth() const { return static_cast<u32>(words_.size()); }

    /// 第 i 个 word 的 Node
    Node *word(usize i) { return i < words_.size() ? words_[i] : nullptr; }
    const Node *word(usize i) const { return i < words_.size() ? words_[i] : nullptr; }

    /// 所有 word Node 的只读视图
    const ZVector<Node *> &words() const { return words_; }

private:
    ZString name_;
    u32 word_width_;
    ZVector<Node *> words_;
};

} // namespace xsim
