/**
 * @file test_logic_2.cpp
 * @brief 值运算层单元测试 — 2 值模式 (无 X/Z, 精简真值表)
 *
 * 运行方式: cmake -DXSIM_VALUE_2=ON ...
 * 2 值模式下 valX 编译期消除 (static constexpr=0), SimValue 16B.
 * 测试: 按位逻辑/归约/比较/移位/MUX/算术 — 纯已知值穷举.
 */
#include "test_common.h"

// ============================================================================
// 辅助
// ============================================================================

SimValue make_bit2(bool b) {
    SimValue v(1);
    v.set_all(0, 0);
    v.val = b ? 1 : 0;
    return v;
}

bool check_bit2(const SimValue &v, bool expected) {
    return v.width() == 1 && v.word_val(0) == (expected ? 1ull : 0ull);
}

// ============================================================================
// 按位逻辑 — 2 值穷举
// ============================================================================

void test_bitwise_2() {
    ZLOG_RAW("--- test_bitwise_2 ---");

    bool vals[] = {false, true};

    // AND
    for (auto a : vals) for (auto b : vals) {
        SimValue va = make_bit2(a), vb = make_bit2(b);
        SimValue r = bitwise_and(va, vb);
        CHECK(check_bit2(r, a && b));
    }

    // OR
    for (auto a : vals) for (auto b : vals) {
        SimValue va = make_bit2(a), vb = make_bit2(b);
        SimValue r = bitwise_or(va, vb);
        CHECK(check_bit2(r, a || b));
    }

    // XOR
    for (auto a : vals) for (auto b : vals) {
        SimValue va = make_bit2(a), vb = make_bit2(b);
        SimValue r = bitwise_xor(va, vb);
        CHECK(check_bit2(r, a != b));
    }

    // NOT
    for (auto a : vals) {
        SimValue va = make_bit2(a);
        SimValue r = bitwise_not(va);
        CHECK(check_bit2(r, !a));
    }

    // NAND/NOR/XNOR
    for (auto a : vals) for (auto b : vals) {
        SimValue va = make_bit2(a), vb = make_bit2(b);
        CHECK(check_bit2(bitwise_nand(va, vb), !(a && b)));
        CHECK(check_bit2(bitwise_nor(va, vb),  !(a || b)));
        CHECK(check_bit2(bitwise_xnor(va, vb), a == b));
    }
}

// ============================================================================
// 多 bit 按位逻辑
// ============================================================================

void test_bitwise_multi_2() {
    ZLOG_RAW("--- test_bitwise_multi_2 ---");

    // 8-bit: 0x5A & 0x0F = 0x0A
    SimValue a(8), b(8);
    a.set_all(0, 0); a.val = 0x5A;
    b.set_all(0, 0); b.val = 0x0F;
    CHECK_EQ(bitwise_and(a, b).word_val(0), 0x0Aull);

    // 8-bit: 0x5A | 0x0F = 0x5F
    CHECK_EQ(bitwise_or(a, b).word_val(0), 0x5Full);

    // 8-bit: 0x5A ^ 0x0F = 0x55
    CHECK_EQ(bitwise_xor(a, b).word_val(0), 0x55ull);

    // 8-bit: ~0x5A = 0xA5
    CHECK_EQ(bitwise_not(a).word_val(0) & 0xFF, 0xA5ull);

    // 64-bit boundary
    SimValue v64(64), ones(64);
    v64.set_all(1, 0);
    ones.set_all(1, 0);
    SimValue r_and = bitwise_and(v64, ones);
    CHECK_EQ(r_and.word_val(0), ~0ull);
}

// ============================================================================
// 归约
// ============================================================================

void test_reduction_2() {
    ZLOG_RAW("--- test_reduction_2 ---");

    // AND 归约: all 1s → 1
    SimValue a(4);
    a.set_all(1, 0);
    CHECK(and_reduce(a) == SimBit::k1);

    // AND 归约: one 0 → 0
    a.val = 0xD;  // 1101
    CHECK(and_reduce(a) == SimBit::k0);

    // OR 归约: all 0s → 0
    SimValue b(4);
    b.set_all(0, 0);
    CHECK(or_reduce(b) == SimBit::k0);

    // OR 归约: one 1 → 1
    b.val = 0x2;
    CHECK(or_reduce(b) == SimBit::k1);

    // XOR 归约: 4'b1010 → 0 (even)
    SimValue c(4);
    c.set_all(0, 0); c.val = 0xA;
    CHECK(xor_reduce(c) == SimBit::k0);

    // XOR 归约: 4'b1011 → 1 (odd)
    c.val = 0xB;
    CHECK(xor_reduce(c) == SimBit::k1);

    // Wide signal (128-bit)
    SimValue w(128);
    w.set_all(1, 0);
    CHECK(and_reduce(w) == SimBit::k1);
    w.word_val_ref(1) = 0;  // introduce a 0
    CHECK(and_reduce(w) == SimBit::k0);
}

// ============================================================================
// 比较
// ============================================================================

void test_comparison_2() {
    ZLOG_RAW("--- test_comparison_2 ---");

    SimValue a(8), b(8), c(8);
    a.set_all(0, 0); a.val = 0x42;
    b.set_all(0, 0); b.val = 0x42;
    c.set_all(0, 0); c.val = 0x10;

    CHECK(compare_eq(a, b) == SimBit::k1);
    CHECK(compare_eq(a, c) == SimBit::k0);
    CHECK(compare_neq(a, c) == SimBit::k1);
    CHECK(compare_neq(a, b) == SimBit::k0);

    CHECK(compare_lt(c, a, false, false) == SimBit::k1);
    CHECK(compare_lt(a, c, false, false) == SimBit::k0);
    CHECK(compare_gt(a, c, false, false) == SimBit::k1);
    CHECK(compare_lte(a, b, false, false) == SimBit::k1);
    CHECK(compare_gte(a, b, false, false) == SimBit::k1);

    // Signed compare: use width=64 where sign bit is at bit 63
    // (known limitation: narrow signed compare doesn't sign-extend)
    SimValue neg(64), pos(64);
    neg.set_all(1, 0);  // all 1s = -1
    pos.set_all(0, 0); pos.word_val_ref(0) = 1;
    CHECK(compare_lt(neg, pos, true, true) == SimBit::k1);
    CHECK(compare_gt(pos, neg, true, true) == SimBit::k1);

    // Wide compare (64-bit within inline limit)
    SimValue w1(64), w2(64);
    w1.set_all(0, 0); w1.word_val_ref(0) = 1;
    w2.set_all(0, 0); w2.word_val_ref(0) = 2;
    CHECK(compare_lt(w1, w2, false, false) == SimBit::k1);
    CHECK(compare_eq(w1, w2) == SimBit::k0);
}

// ============================================================================
// 移位
// ============================================================================

void test_shifts_2() {
    ZLOG_RAW("--- test_shifts_2 ---");

    SimValue a(8);
    a.set_all(0, 0); a.val = 0x03;
    CHECK_EQ(shl(a, 2).word_val(0), 0x0Cull);
    CHECK_EQ(shl(a, 10).word_val(0), 0ull);
    CHECK_EQ(shr(a, 1).word_val(0), 0x01ull);
    CHECK_EQ(shr(a, 10).word_val(0), 0ull);

    // Arithmetic right shift (negative: MSB=1 → sign extend)
    SimValue b(8);
    b.set_all(0, 0); b.val = 0x80;
    CHECK_EQ(ashr(b, 3).word_val(0) & 0xFF, 0xF0ull);
    CHECK_EQ(ashr(b, 10).word_val(0) & 0xFF, 0xFFull);

    // Arithmetic right shift (positive: MSB=0)
    SimValue c(8);
    c.set_all(0, 0); c.val = 0x40;
    CHECK_EQ(ashr(c, 2).word_val(0) & 0xFF, 0x10ull);

    // Cross-word shift
    SimValue w(100);
    w.set_all(0, 0);
    w.word_val_ref(0) = 0xFFFFFFFFFFFFFFFFull;
    w.word_val_ref(1) = 0xFFull;
    SimValue sl = shl(w, 40);
    CHECK_EQ(sl.word_val(0) & ((1ull << 40) - 1), 0ull);
    SimValue sr = shr(w, 40);
    CHECK_EQ(sr.word_val(1), 0ull);
}

// ============================================================================
// MUX
// ============================================================================

void test_mux_2() {
    ZLOG_RAW("--- test_mux_2 ---");

    SimValue a(4), b(4);
    a.set_all(0, 0); a.val = 0xA;
    b.set_all(0, 0); b.val = 0x5;

    // cond=1 → a
    CHECK_EQ(select_mux(make_bit2(true), a, b).word_val(0), 0xAu);
    // cond=0 → b
    CHECK_EQ(select_mux(make_bit2(false), a, b).word_val(0), 0x5u);
}

// ============================================================================
// 算术
// ============================================================================

void test_arithmetic_2() {
    ZLOG_RAW("--- test_arithmetic_2 ---");

    SimValue a(8), b(8);
    a.set_all(0, 0); a.val = 0x42;
    b.set_all(0, 0); b.val = 0x13;
    CHECK_EQ(add(a, b).word_val(0), 0x55ull);
    CHECK_EQ(sub(a, b).word_val(0), 0x2Full);

    // Overflow truncation
    a.val = 0xF0; b.val = 0x20;
    CHECK_EQ(add(a, b).word_val(0) & 0xFF, 0x10ull);

    // Wide add
    SimValue w1(128), w2(128);
    w1.set_all(0, 0); w1.word_val_ref(0) = 1;
    w2.set_all(0, 0); w2.word_val_ref(0) = 1;
    SimValue r128 = add(w1, w2);
    CHECK_EQ(r128.word_val(0), 2ull);
    CHECK_EQ(r128.word_val(1), 0ull);
}

// ============================================================================
// 边界
// ============================================================================

void test_edge_widths_2() {
    ZLOG_RAW("--- test_edge_widths_2 ---");

    // width=0
    SimValue e0(0);
    CHECK(bitwise_not(e0).width() == 0);

    // width=1
    SimValue v1(1);
    v1.set_all(1, 0);
    CHECK(and_reduce(v1) == SimBit::k1);
    CHECK(bitwise_not(v1).word_val(0) == 0);

    // width=64 (inline boundary)
    SimValue v64(64);
    v64.set_all(1, 0);
    CHECK_EQ(bitwise_and(v64, v64).word_val(0), ~0ull);

    // width=65 (pointer boundary)
    SimValue v65(65);
    v65.set_all(1, 0);
    CHECK(and_reduce(v65) == SimBit::k1);
}

int main() {
    ZLOG_RAW("========== 2-Value Logic Unit Tests ==========");

    test_bitwise_2();
    test_bitwise_multi_2();
    test_reduction_2();
    test_comparison_2();
    test_shifts_2();
    test_mux_2();
    test_arithmetic_2();
    test_edge_widths_2();

    ZLOG_RAW("==============================================");
    ZLOG_RAW("Passed: {}, Failed: {}", g_passed, g_failed);
    return g_failed > 0 ? 1 : 0;
}
