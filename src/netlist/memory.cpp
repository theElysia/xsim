/**
 * @file memory.cpp
 * @brief Memory 实现
 */
#include "netlist/memory.h"
#include "netlist/module.h"

namespace xsim {

Memory::Memory(ZString name, u32 word_width, u32 depth, Module &mod)
    : name_(std::move(name)), word_width_(word_width) {
    words_.reserve(depth);
    for (u32 i = 0; i < depth; ++i) {
        ZString wn = name_ + "[" + std::to_string(i) + "]";
        Node *n = mod.create_node(std::move(wn), word_width, NodeType::kReg);
        words_.push_back(n);
    }
}

} // namespace xsim
