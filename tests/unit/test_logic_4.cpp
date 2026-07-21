/**
 * @file test_logic.cpp
 * @brief 值运算层单元测试（穷举 4 值真值表）
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 */
#include "test_common.h"

// ============================================================================
// 辅助: 构造单 bit SimValue
// ============================================================================

/// 创建单 bit 指定值的 SimValue
SimValue make_bit(SimBit b) {
    SimValue v(1);
    switch (b) {
    case SimBit::k0: v.val = 0; v.valX = 0; break;
    case SimBit::k1: v.val = 1; v.valX = 0; break;
    case SimBit::kZ: v.val = 0; v.valX = 1; break;
    case SimBit::kX: v.val = 1; v.valX = 1; break;
    }
    return v;
}

/// 检查单 bit SimValue 的值
bool check_bit(const SimValue &v, SimBit expected) {
    return v.width() == 1 && v.bit(0) == expected;
}

// ============================================================================
// 按位逻辑 — 穷举 4×4 真值表
// ============================================================================

/// IEEE 1364 AND truth table
///    0 1 X Z
/// 0  0 0 0 0
/// 1  0 1 X X
/// X  0 X X X
/// Z  0 X X X
SimBit and_truth(SimBit a, SimBit b) {
    if (a == SimBit::k0 || b == SimBit::k0) return SimBit::k0;
    if (a == SimBit::k1 && b == SimBit::k1) return SimBit::k1;
    return SimBit::kX;
}

/// IEEE 1364 OR truth table
///    0 1 X Z
/// 0  0 1 X X
/// 1  1 1 1 1
/// X  X 1 X X
/// Z  X 1 X X
SimBit or_truth(SimBit a, SimBit b) {
    if (a == SimBit::k1 || b == SimBit::k1) return SimBit::k1;
    if (a == SimBit::k0 && b == SimBit::k0) return SimBit::k0;
    return SimBit::kX;
}

/// IEEE 1364 XOR truth table
///    0 1 X Z
/// 0  0 1 X X
/// 1  1 0 X X
/// X  X X X X
/// Z  X X X X
SimBit xor_truth(SimBit a, SimBit b) {
    if (a == SimBit::kX || a == SimBit::kZ || b == SimBit::kX || b == SimBit::kZ) return SimBit::kX;
    return (a == b) ? SimBit::k0 : SimBit::k1;
}

SimBit not_truth(SimBit a) {
    switch (a) {
    case SimBit::k0: return SimBit::k1;
    case SimBit::k1: return SimBit::k0;
    default:         return SimBit::kX;  // X or Z
    }
}

void test_bitwise_truth_tables() {
    ZLOG_RAW("--- test_bitwise_truth_tables ---");

    SimBit values[] = {SimBit::k0, SimBit::k1, SimBit::kX, SimBit::kZ};

    // AND: 4×4 穷举
    for (auto a : values) {
        for (auto b : values) {
            SimValue va = make_bit(a);
            SimValue vb = make_bit(b);
            SimValue vr = bitwise_and(va, vb);
            SimBit expected = and_truth(a, b);
            CHECK(check_bit(vr, expected));
        }
    }

    // OR: 4×4 穷举
    for (auto a : values) {
        for (auto b : values) {
            SimValue va = make_bit(a);
            SimValue vb = make_bit(b);
            SimValue vr = bitwise_or(va, vb);
            SimBit expected = or_truth(a, b);
            CHECK(check_bit(vr, expected));
        }
    }

    // XOR: 4×4 穷举
    for (auto a : values) {
        for (auto b : values) {
            SimValue va = make_bit(a);
            SimValue vb = make_bit(b);
            SimValue vr = bitwise_xor(va, vb);
            SimBit expected = xor_truth(a, b);
            CHECK(check_bit(vr, expected));
        }
    }

    // NOT: 4 值
    for (auto a : values) {
        SimValue va = make_bit(a);
        SimValue vr = bitwise_not(va);
        SimBit expected = not_truth(a);
        CHECK(check_bit(vr, expected));
    }
}

// ============================================================================
// NAND/NOR/XNOR — 通过 AND/OR/XOR + NOT 验证
// ============================================================================

void test_nand_nor_xnor() {
    ZLOG_RAW("--- test_nand_nor_xnor ---");

    SimBit values[] = {SimBit::k0, SimBit::k1, SimBit::kX, SimBit::kZ};

    for (auto a : values) {
        for (auto b : values) {
            SimValue va = make_bit(a);
            SimValue vb = make_bit(b);

            SimValue nand_v = bitwise_nand(va, vb);
            SimBit nand_expected = not_truth(and_truth(a, b));
            CHECK(check_bit(nand_v, nand_expected));

            SimValue nor_v = bitwise_nor(va, vb);
            SimBit nor_expected = not_truth(or_truth(a, b));
            CHECK(check_bit(nor_v, nor_expected));

            SimValue xnor_v = bitwise_xnor(va, vb);
            SimBit xnor_expected = not_truth(xor_truth(a, b));
            CHECK(check_bit(xnor_v, xnor_expected));
        }
    }
}

// ============================================================================
// 多 bit 按位逻辑
// ============================================================================

void test_bitwise_multi_bit() {
    ZLOG_RAW("--- test_bitwise_multi_bit ---");

    // 8-bit AND: 0x5A & 0x0F = 0x0A
    SimValue a(8), b(8);
    a.set_all(0, 0); a.val = 0x5A;  // 0101_1010
    b.set_all(0, 0); b.val = 0x0F;  // 0000_1111

    SimValue r = bitwise_and(a, b);
    CHECK_EQ(r.val, 0x0Aull);
    CHECK_EQ(r.valX, 0ull);

    // 8-bit OR with X: 0xF0 | X = upper nibble 1, lower nibble X
    SimValue c(8);
    c.set_all(0, 0); c.val = 0xF0;
    SimValue d = make_bit(SimBit::kX);  // single X, width mismatch

    // same width
    SimValue d8(8);
    d8.set_all(0, 0); d8.val = 0x00; d8.valX = 0xFF;  // all X
    SimValue r2 = bitwise_or(c, d8);
    CHECK_EQ(r2.val, 0xFFull);   // upper nibble 1, lower nibble X biases to 1
    CHECK_EQ(r2.valX, 0x0Full);  // only lower nibble was X
}

// ============================================================================
// 归约
// ============================================================================

void test_reduction() {
    ZLOG_RAW("--- test_reduction ---");

    // AND 归约: 4'b1111 → 1
    SimValue a(4);
    a.set_all(1, 0);
    CHECK(and_reduce(a) == SimBit::k1);

    // AND 归约: 4'b1101 → 0
    a.val = 0xD;  // 1101
    CHECK(and_reduce(a) == SimBit::k0);

    // AND 归约: bit1=0 支配 → 结果必为 0（即使 bit0=X）
    
    CHECK(and_reduce(a) == SimBit::k0);

    // OR 归约: 4'b0000 → 0
    SimValue b(4);
    b.set_all(0, 0);
    CHECK(or_reduce(b) == SimBit::k0);

    // OR 归约: 4'b0010 → 1
    b.val = 0x2;
    CHECK(or_reduce(b) == SimBit::k1);

    // XOR 归约: 4'b1010 → 0 (even parity)
    SimValue c(4);
    c.set_all(0, 0); c.val = 0xA;
    CHECK(xor_reduce(c) == SimBit::k0);

    // XOR 归约: 4'b1011 → 1 (odd parity)
    c.val = 0xB;
    CHECK(xor_reduce(c) == SimBit::k1);

    // XOR 归约: 含 X → X
    c.val = 0xA; c.valX = 0x1;
    CHECK(xor_reduce(c) == SimBit::kX);

    // 宽信号归约
    SimValue w(128);
    w.set_all(1, 0);
    CHECK(and_reduce(w) == SimBit::k1);
    w.word_val_ref(1) = 0;  // 某 bit 为 0
    CHECK(and_reduce(w) == SimBit::k0);
}

// ============================================================================
// 比较
// ============================================================================

void test_comparison() {
    ZLOG_RAW("--- test_comparison ---");

    SimValue a(8), b(8), c(8);
    a.set_all(0, 0); a.val = 0x42;
    b.set_all(0, 0); b.val = 0x42;
    c.set_all(0, 0); c.val = 0x10;

    // 相等
    CHECK(eq_ieee(a, b) == SimBit::k1);
    CHECK(eq_ieee(a, c) == SimBit::k0);

    // 不等
    CHECK(neq_ieee(a, c) == SimBit::k1);
    CHECK(neq_ieee(a, b) == SimBit::k0);

    // 比较
    CHECK(lt(c, a) == SimBit::k1);
    CHECK(lt(a, c) == SimBit::k0);
    CHECK(gt(a, c) == SimBit::k1);

    CHECK(lte(a, b) == SimBit::k1);
    CHECK(gte(a, b) == SimBit::k1);

    // 含 X → 结果 X
    SimValue x8(8);
    x8.set_all(0, 0); 
    x8.valX = 0x01;  // LSB = X
    CHECK(eq_ieee(a, x8) == SimBit::kX);
    CHECK(lt(a, x8) == SimBit::kX);
}

// ============================================================================
// 移位
// ============================================================================

void test_shifts() {
    ZLOG_RAW("--- test_shifts ---");

    // 逻辑左移
    SimValue a(8);
    a.set_all(0, 0); a.val = 0x03;  // 0000_0011
    SimValue s1 = shl(a, 2);
    CHECK_EQ(s1.val, 0x0Cull);  // 0000_1100

    // 左移超出位宽 → 0
    SimValue s2 = shl(a, 10);
    CHECK_EQ(s2.val, 0ull);

    // 逻辑右移
    SimValue s3 = shr(a, 1);
    CHECK_EQ(s3.val, 0x01ull);

    // 右移超出位宽 → 0
    SimValue s4 = shr(a, 10);
    CHECK_EQ(s4.val, 0ull);

    // 算术右移（正数符号位=0）
    SimValue b(8);
    b.set_all(0, 0); b.val = 0x80;  // 1000_0000 (MSB=1)
    SimValue s5 = ashr(b, 3);
    CHECK_EQ(s5.val, 0xF0ull);  // 1111_0000

    // 算术右移（正数符号位=0）
    SimValue c(8);
    c.set_all(0, 0); c.val = 0x40;  // 0100_0000 (MSB=0)
    SimValue s6 = ashr(c, 2);
    CHECK_EQ(s6.val, 0x10ull);  // 0001_0000

    // 算术右移超出位宽 → 全符号位
    SimValue s7 = ashr(b, 10);
    CHECK_EQ(s7.val, 0xFFull);

    // 移位中的 X 传播
    SimValue d(8);
    d.set_all(0, 0); d.val = 0x0F; d.valX = 0x01;  // LSB = X
    SimValue s8 = shl(d, 4);
    CHECK_EQ(s8.valX & 0x10ull, 0x10ull);  // X 移动到 bit 4
}

// ============================================================================
// 移位 — 跨字
// ============================================================================

void test_shift_cross_word() {
    ZLOG_RAW("--- test_shift_cross_word ---");

    SimValue a(100);
    a.set_all(0, 0);
    a.word_val_ref(0) = 0xFFFFFFFFFFFFFFFFull;
    a.word_val_ref(1) = 0xFFull;

    // 左移 40 bit
    SimValue s = shl(a, 40);
    // shift_val(0) should have bits from src[0] shifted left by 40
    CHECK_EQ(s.word_val(0) & ((1ull << 40) - 1), 0ull);  // low 40 bits = 0
    // src[0] bits 0-23 go to bits 40-63
    CHECK_EQ((s.word_val(0) >> 40), (a.word_val(0) & ((1ull << 24) - 1)));

    // 右移 40 bit: word0 = src[0]>>40 | src[1]<<24
    SimValue s2 = shr(a, 40);
    CHECK_EQ(s2.word_val(1), 0ull);
    u64 expected = (a.word_val(0) >> 40) | (a.word_val(1) << (64 - 40));
    CHECK_EQ(s2.word_val(0), expected);
}

// ============================================================================
// 选择 (MUX)
// ============================================================================

void test_select_mux() {
    ZLOG_RAW("--- test_select_mux ---");

    // 单 bit cond=1 → 选 a
    SimValue cond1 = make_bit(SimBit::k1);
    SimValue a(4), b(4);
    a.set_all(0, 0); a.val = 0xA;
    b.set_all(0, 0); b.val = 0x5;
    SimValue r1 = select(cond1, a, b);
    CHECK_EQ(r1.val, 0xAu);

    // 单 bit cond=0 → 选 b
    SimValue cond0 = make_bit(SimBit::k0);
    SimValue r0 = select(cond0, a, b);
    CHECK_EQ(r0.val, 0x5u);

    // cond=X, a[i]!=b[i] → X; a[i]==b[i] → 该值
    // a=1010, b=0101 → all diff → result should be all X
    SimValue condX = make_bit(SimBit::kX);
    SimValue rX = select(condX, a, b);
    CHECK_EQ(rX.valX, 0xFull);  // all X (all diff)
    CHECK_EQ(rX.val, 0xFull);   // X bias = 1

    // cond=X, a=1010, b=1010 → all same → result = same
    SimValue b2(4);
    b2.set_all(0, 0); b2.val = 0xA;
    SimValue rX2 = select(condX, a, b2);
    CHECK_EQ(rX2.val, 0xAu);
    CHECK_EQ(rX2.valX, 0ull);

    // cond=X, partial match
    // a=1111, b=1100 → bit3:same, bit2:same, bit1:diff, bit0:diff
    a.val = 0xF;
    b.set_all(0, 0); b.val = 0xC;
    SimValue rX3 = select(condX, a, b);
    CHECK_EQ(rX3.bit(3), SimBit::k1);  // same=1 → 1
    CHECK_EQ(rX3.bit(2), SimBit::k1);  // same=1 → 1
    CHECK_EQ(rX3.bit(1), SimBit::kX);  // diff → X
    CHECK_EQ(rX3.bit(0), SimBit::kX);  // diff → X
}

// ============================================================================
// 算术
// ============================================================================

void test_arithmetic() {
    ZLOG_RAW("--- test_arithmetic ---");

    // 8-bit add
    SimValue a(8), b(8);
    a.set_all(0, 0); a.val = 0x42;
    b.set_all(0, 0); b.val = 0x13;
    SimValue r = add(a, b);
    CHECK_EQ(r.val, 0x55ull);
    CHECK_EQ(r.valX, 0ull);

    // 8-bit sub
    r = sub(a, b);
    CHECK_EQ(r.val, 0x2Full);  // 0x42 - 0x13 = 0x2F

    // 溢出（截断）
    a.val = 0xF0; b.val = 0x20;
    r = add(a, b);
    CHECK_EQ(r.val, 0x10ull);  // 0xF0 + 0x20 = 0x110 → 0x10 (8-bit)

    // X 传播
    SimValue x8(8);
    x8.set_all(0, 0); 
    x8.valX = 0x01;  // LSB = X
    r = add(a, x8);
    CHECK_EQ(r.val, ~0ull & 0xFF);   // 全 1
    CHECK_EQ(r.valX, 0xFFull);       // 全 X

    r = sub(a, x8);
    CHECK_EQ(r.valX, 0xFFull);       // 全 X

    // 跨字 add
    SimValue w128a(128), w128b(128);
    w128a.set_all(0, 0); w128a.word_val_ref(0) = 1;
    w128b.set_all(0, 0); w128b.word_val_ref(0) = 1;
    SimValue r128 = add(w128a, w128b);
    CHECK_EQ(r128.word_val(0), 2ull);
    CHECK_EQ(r128.word_val(1), 0ull);
}

// ============================================================================
// 边界: width=0, 1, 64, 65, 128
// ============================================================================

void test_edge_widths() {
    ZLOG_RAW("--- test_edge_widths ---");

    // width=0
    SimValue e0(0);
    CHECK(bitwise_not(e0).width() == 0);
    SimValue e0b(0);
    CHECK(bitwise_and(e0, e0b).width() == 0);
    CHECK(eq_ieee(e0, e0b) == SimBit::k1);

    // width=1
    SimValue v1(1);
    v1.set_all(1, 0);
    CHECK(and_reduce(v1) == SimBit::k1);
    CHECK(or_reduce(v1) == SimBit::k1);
    CHECK(bitwise_not(v1).bit(0) == SimBit::k0);

    // width=64 (内联边界)
    SimValue v64(64), v64b(64);
    v64.set_all(1, 0);
    v64b.set_all(1, 0);
    SimValue r64 = bitwise_and(v64, v64b);
    CHECK_EQ(r64.val, ~0ull);
    CHECK_EQ(r64.valX, 0ull);

    // width=65 (指针边界)
    SimValue v65(65);
    v65.set_all(1, 0);
    CHECK(and_reduce(v65) == SimBit::k1);
}

int main() {
    ZLOG_RAW("========== Logic Unit Tests ==========");

    test_bitwise_truth_tables();
    test_nand_nor_xnor();
    test_bitwise_multi_bit();
    test_reduction();
    test_comparison();
    test_shifts();
    test_shift_cross_word();
    test_select_mux();
    test_arithmetic();
    test_edge_widths();

    ZLOG_RAW("======================================");
    ZLOG_RAW("Passed: {}, Failed: {}", g_passed, g_failed);
    return g_failed > 0 ? 1 : 0;
}
