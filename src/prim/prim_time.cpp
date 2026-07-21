/**
 * @file prim_time.cpp
 * @brief PrimTime / PrimRandom 实现
 */
#include "prim/prim_time.h"

namespace xsim {

// ---- Random serialization ----
void PrimRandom::serialize_extra(ZVector<u8> &out) const {
    out.insert(out.end(), reinterpret_cast<const u8 *>(&seed_),
               reinterpret_cast<const u8 *>(&seed_) + 8);
}
void PrimRandom::deserialize_extra(const u8 *&data, u32 &remaining) {
    seed_ = *reinterpret_cast<const u64 *>(data); data += 8; remaining -= 8;
}
// ----

// 由 Scheduler::run() 在时间推进时更新
extern Time g_sim_time;

SimValue PrimTime::compute_output() {
    SimValue v(64);
    v.set_all(0, 0);
    v.val = g_sim_time;
    return v;
}

PrimRandom::PrimRandom(int seed) : seed_(static_cast<u64>(seed)) {}

SimValue PrimRandom::compute_output() {
    // LCG: X_{n+1} = (1103515245 * X_n + 12345) mod 2^31
    seed_ = (1103515245ull * seed_ + 12345ull) & 0x7FFFFFFFull;
    SimValue v(32);
    v.set_all(0, 0);
    v.val = seed_;
    return v;
}

} // namespace xsim
