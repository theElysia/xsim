/**
 * @file prim_mux.cpp
 * @brief MUX 原语实现
 */
#include "prim/prim_mux.h"
#include "value/logic.h"

namespace xsim {

SimValue PrimMux::compute_output() {
    ZASSERT(inputs_.size() >= 3);
    return select(inputs_[0]->value(), inputs_[1]->value(), inputs_[2]->value());
}

} // namespace xsim
