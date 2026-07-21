/**
 * @file node.cpp
 * @brief Node 实现
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 */
#include "netlist/node.h"

namespace xsim {

Node::Node(ZString name, u32 width, NodeType ntype, VarType vtype)
    : name_(std::move(name)), value_(width), node_type_(ntype), var_type_(vtype) {}

bool Node::update_value(const SimValue &new_value) {
    ZASSERT(new_value.width() == value_.width());
    if (value_.eq(new_value)) return false;
    value_ = new_value;
    return true;
}

} // namespace xsim
