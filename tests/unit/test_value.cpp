/**
 * @file test_value.cpp
 * @brief SimValue 存储层 + 值运算层单元测试
 */
#include "test_common.h"

void test_construct_default() {
    ZLOG_RAW("--- test_construct_default ---");
    SimValue v;
    CHECK_EQ(v.width(), 0u);
    CHECK(v.is_inline());
    CHECK_EQ(v.num_words(), 0u);
}

void test_construct_inline() {
    ZLOG_RAW("--- test_construct_inline ---");
    SimValue v1(1);
    CHECK_EQ(v1.width(), 1u);
    CHECK(v1.is_inline());
    CHECK_EQ(v1.bit(0), SimBit::kX);

    SimValue v64(64);
    CHECK_EQ(v64.width(), 64u);
    CHECK(v64.is_inline());
    CHECK_EQ(v64.val, ~0ull);
    CHECK_EQ(v64.valX, ~0ull);
}

void test_construct_pointer() {
    ZLOG_RAW("--- test_construct_pointer ---");
    SimValue v65(65);
    CHECK_EQ(v65.width(), 65u);
    CHECK(!v65.is_inline());
    CHECK_EQ(v65.num_words(), 2u);

    SimValue v128(128);
    CHECK_EQ(v128.width(), 128u);
    CHECK_EQ(v128.num_words(), 2u);
}

void test_copy_inline() {
    ZLOG_RAW("--- test_copy_inline ---");
    SimValue a(32);
    a.set_all(0, 0);
    a.val = 0x12345678;
    SimValue b(a);
    CHECK_EQ(b.val, a.val);
    a.val = 0;
    CHECK_EQ(b.val, 0x12345678ull);
}

void test_copy_pointer() {
    ZLOG_RAW("--- test_copy_pointer ---");
    SimValue a(128);
    a.set_all(0, 0);
    a.word_val_ref(1) = 0xDEADBEEF;
    SimValue b(a);
    CHECK_EQ(b.word_val(1), 0xDEADBEEFull);
    a.word_val_ref(1) = 0;
    CHECK_EQ(b.word_val(1), 0xDEADBEEFull);
}

void test_move() {
    ZLOG_RAW("--- test_move ---");
    SimValue a(32);
    a.val = 0xAAAABBBB;
    u64 saved = a.val;
    SimValue b(std::move(a));
    CHECK_EQ(b.val, saved);
    CHECK_EQ(a.width(), 0u);
}

void test_eq() {
    ZLOG_RAW("--- test_eq ---");
    SimValue a(32), b(32);
    a.set_all(0, 0); b.set_all(0, 0);
    CHECK(a.eq(b));
    a.val = 0xFF;
    CHECK(!a.eq(b));
    SimValue c(16);
    c.set_all(0, 0);
    CHECK(!a.eq(c));
}

void test_set_all() {
    ZLOG_RAW("--- test_set_all ---");
    SimValue a(32);
    a.set_all(1, 0);
    CHECK_EQ(a.val, (1ull << 32) - 1);
    a.set_all(1, 1);
    CHECK_EQ(a.valX, (1ull << 32) - 1);
    a.set_all(0, 1);
    CHECK_EQ(a.val, 0ull);
}

void test_write_word() {
    ZLOG_RAW("--- test_write_word ---");
    SimValue v(32);
    v.set_all(0, 0);
    v.write_word(0, 0xFF, 0, 0xFF);
    CHECK_EQ(v.val & 0xFF, 0xFFull);
    v.write_word(0, 0x0F, 0x0F, 0x0F);
    CHECK_EQ(v.bit(0), SimBit::kX);
    CHECK_EQ(v.bit(4), SimBit::k1);
}

void test_bit_select() {
    ZLOG_RAW("--- test_bit_select ---");
    SimValue v(32);
    v.set_all(0, 0); v.val = 0x12345678;
    SimValue lo = bit_select(v, 7, 0);
    CHECK_EQ(lo.width(), 8u);
    CHECK_EQ(lo.val, 0x78ull);
    SimValue hi = bit_select(v, 31, 24);
    CHECK_EQ(hi.val, 0x12ull);

    SimValue vx(128);
    vx.set_all(0, 0);
    vx.word_val_ref(0) = ~0ull;
    vx.word_val_ref(1) = 0xAAAAAAAAAAAAAAAAull;
    SimValue cross = bit_select(vx, 95, 32);
    CHECK_EQ(cross.width(), 64u);
}

void test_concat() {
    ZLOG_RAW("--- test_concat ---");
    SimValue a(16), b(16);
    a.set_all(0, 0); a.val = 0xAAAA;
    b.set_all(0, 0); b.val = 0xBBBB;
    SimValue c = concat(a, b);
    CHECK_EQ(c.width(), 32u);
    CHECK_EQ(c.val, (0xAAAAull << 16) | 0xBBBBull);
}

void test_to_string() {
    ZLOG_RAW("--- test_to_string ---");
    SimValue v(4);
    v.set_all(0, 0); v.val = 0xA;
    CHECK(v.to_string() == "1010");
}

void test_edge_cases() {
    ZLOG_RAW("--- test_edge_cases ---");
    SimValue v0(0);
    CHECK(v0.is_inline());
    SimValue v1(1);
    v1.set_all(1, 0);
    CHECK_EQ(v1.bit(0), SimBit::k1);
    SimValue v65(65);
    v65.set_all(1, 0);
    CHECK(!v65.is_inline());
    CHECK_EQ(v65.bit(64), SimBit::k1);
}

int main() {
    ZLOG_RAW("========== SimValue Unit Tests ==========");
    test_construct_default();
    test_construct_inline();
    test_construct_pointer();
    test_copy_inline();
    test_copy_pointer();
    test_move();
    test_eq();
    test_set_all();
    test_write_word();
    test_bit_select();
    test_concat();
    test_to_string();
    test_edge_cases();
    ZLOG_RAW("=========================================");
    ZLOG_RAW("Passed: {}, Failed: {}", g_passed, g_failed);
    return g_failed > 0 ? 1 : 0;
}
