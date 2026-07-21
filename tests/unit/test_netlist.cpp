/**
 * @file test_netlist.cpp
 * @brief 网表层单元测试（Node / Module / Primitive）
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 */
#include "netlist/node.h"
#include "netlist/module.h"
#include "prim/prim_logic.h"
#include "prim/prim_sequential.h"
#include "test_common.h"

// ============================================================================
// Node
// ============================================================================

void test_node_basic() {
    ZLOG_RAW("--- test_node_basic ---");

    Node n("test_wire", 8, NodeType::kWire);
    CHECK(n.name() == "test_wire");
    CHECK_EQ(n.width(), 8u);
    CHECK(n.value().width() == 8u);
    CHECK(n.driver_count() == 0u);

    // 更新值
    SimValue v(8);
    v.set_all(1, 0);  // 全 1
    bool changed = n.update_value(v);
    CHECK(changed);
    CHECK_EQ(n.value().val, 0xFFull);

    // 相同值不触发变化
    changed = n.update_value(v);
    CHECK(!changed);
}

void test_node_update_value() {
    ZLOG_RAW("--- test_node_update_value ---");

    Node n("sig", 4);
    SimValue v(4);

    v.set_all(0, 0); v.val = 0xA;   // 1010
    bool c1 = n.update_value(v);
    CHECK(c1);  // X→known, 变化

    // 位级部分更新
    SimValue v2(4);
    v2.set_all(0, 0); v2.val = 0xB;  // 1011
    bool c2 = n.update_value(v2);
    CHECK(c2);  // bit0 从 0→1, 变化

    // X bit 引入
    SimValue v3(4);
    v3.set_all(0, 0); v3.val = 0xB; v3.valX = 0x4;  // bit2=X
    bool c3 = n.update_value(v3);
    CHECK(c3);  // bit2 变化
}

// ============================================================================
// Module
// ============================================================================

void test_module_create() {
    ZLOG_RAW("--- test_module_create ---");

    Module m("top");

    // 创建节点
    Node *a = m.create_node("a", 8);
    Node *b = m.create_node("b", 8);
    Node *y = m.create_node("y", 8);

    CHECK(a != nullptr);
    CHECK(b != nullptr);
    CHECK(y != nullptr);
    CHECK(a->name() == "a");
    CHECK(m.find_node("b") == b);
    CHECK(m.find_node("no_exist") == nullptr);

    // 添加端口
    m.add_port("a", a, PortDir::kInput);
    m.add_port("y", y, PortDir::kOutput);
    CHECK(m.find_port("a") != nullptr);
    CHECK(m.find_port("y") != nullptr);
}

// ============================================================================
// 组合原语
// ============================================================================

void test_prim_and() {
    ZLOG_RAW("--- test_prim_and ---");

    Module m("and_test");
    Node *a = m.create_node("a", 4);
    Node *b = m.create_node("b", 4);
    Node *y = m.create_node("y", 4);

    PrimAnd *gate = m.create_prim<PrimAnd>();
    gate->set_input(0, a);
    gate->set_input(1, b);
    gate->set_output(y);

    // 设输入
    a->value().set_all(0, 0); a->value().val = 0x5;  // 0101
    b->value().set_all(0, 0); b->value().val = 0xF;  // 1111
    y->update_value(gate->eval(0));

    CHECK_EQ(y->value().val, 0x5ull);  // 0101 & 1111 = 0101

    // 引入 X
    a->value().val = 0x5; a->value().valX = 0x2;  // bit1=X
    y->update_value(gate->eval(0));
    CHECK_EQ(y->value().bit(1), SimBit::kX);  // X & 1 = X
    CHECK_EQ(y->value().bit(0), SimBit::k1);  // 1 & 1 = 1
}

void test_prim_or_xor() {
    ZLOG_RAW("--- test_prim_or_xor ---");

    Module m("or_test");
    Node *a = m.create_node("a", 4);
    Node *b = m.create_node("b", 4);
    Node *y = m.create_node("y", 4);

    PrimOr *gate = m.create_prim<PrimOr>();
    gate->set_input(0, a);
    gate->set_input(1, b);
    gate->set_output(y);

    a->value().set_all(0, 0); a->value().val = 0x5;  // 0101
    b->value().set_all(0, 0); b->value().val = 0xA;  // 1010
    y->update_value(gate->eval(0));
    CHECK_EQ(y->value().val, 0xFull);  // 0101 | 1010 = 1111
}

void test_prim_not_buf() {
    ZLOG_RAW("--- test_prim_not_buf ---");

    Module m("not_test");
    Node *a = m.create_node("a", 8);
    Node *yn = m.create_node("yn", 8);
    Node *yb = m.create_node("yb", 8);

    PrimNot *not_gate = m.create_prim<PrimNot>();
    not_gate->set_input(0, a);
    not_gate->set_output(yn);

    PrimBuf *buf_gate = m.create_prim<PrimBuf>();
    buf_gate->set_input(0, a);
    buf_gate->set_output(yb);

    a->value().set_all(0, 0); a->value().val = 0xA5;
    yn->update_value(not_gate->eval(0));
    yb->update_value(buf_gate->eval(0));

    CHECK_EQ(yn->value().val, static_cast<u64>(~0xA5 & 0xFF));
    CHECK_EQ(yb->value().val, 0xA5ull);
}

// ============================================================================
// 宽信号组合逻辑
// ============================================================================

void test_prim_wide_signal() {
    ZLOG_RAW("--- test_prim_wide_signal ---");

    Module m("wide_test");
    Node *a = m.create_node("a", 128);
    Node *b = m.create_node("b", 128);
    Node *y = m.create_node("y", 128);

    PrimAnd *gate = m.create_prim<PrimAnd>();
    gate->set_input(0, a);
    gate->set_input(1, b);
    gate->set_output(y);

    a->value().set_all(1, 0);   // 全 1
    b->value().set_all(0, 0);   // 全 0
    y->update_value(gate->eval(0));

    CHECK_EQ(y->value().word_val(0), 0ull);
    CHECK_EQ(y->value().word_val(1), 0ull);
}

// ============================================================================
// DFF
// ============================================================================

void test_dff_posedge() {
    ZLOG_RAW("--- test_dff_posedge ---");

    Module m("dff_test");
    Node *clk = m.create_node("clk", 1);
    Node *d   = m.create_node("d", 8);
    Node *q   = m.create_node("q", 8);

    PrimDff *dff = m.create_prim<PrimDff>(EdgeType::kPosedge);
    dff->set_clk(clk);
    dff->set_d(d);
    dff->set_output(q);

    // 初始化: Q = X
    CHECK_EQ(q->value().bit(0), SimBit::kX);

    // clk=0, d=0x42
    clk->value().set_all(0, 0);
    d->value().set_all(0, 0); d->value().val = 0x42;
    q->update_value(dff->eval(0));
    // 无 posedge, Q 应保持
    CHECK_EQ(q->value().bit(0), SimBit::kX);

    // posedge: clk 0→1
    clk->value().set_all(1, 0);
    q->update_value(dff->eval(0));
    CHECK_EQ(q->value().val, 0x42ull);

    // 再次 posedge, d=0xAB
    clk->value().set_all(0, 0);
    q->update_value(dff->eval(0));
    clk->value().set_all(1, 0);
    d->value().val = 0xAB;
    q->update_value(dff->eval(0));
    CHECK_EQ(q->value().val, 0xABull);
}

void test_dff_negedge() {
    ZLOG_RAW("--- test_dff_negedge ---");

    Module m("dff_negedge");
    Node *clk = m.create_node("clk", 1);
    Node *d   = m.create_node("d", 8);
    Node *q   = m.create_node("q", 8);

    PrimDff *dff = m.create_prim<PrimDff>(EdgeType::kNegedge);
    dff->set_clk(clk);
    dff->set_d(d);
    dff->set_output(q);

    // clk 1→0 (negedge)
    clk->value().set_all(1, 0);
    d->value().set_all(0, 0); d->value().val = 0x77;
    q->update_value(dff->eval(0));
    clk->value().set_all(0, 0);
    q->update_value(dff->eval(0));
    CHECK_EQ(q->value().val, 0x77ull);
}

// ============================================================================
// Fanout 连接
// ============================================================================

void test_fanout_connection() {
    ZLOG_RAW("--- test_fanout_connection ---");

    Module m("fanout_test");
    Node *a = m.create_node("a", 4);
    Node *y1 = m.create_node("y1", 4);
    Node *y2 = m.create_node("y2", 4);

    // 两个门共享输入 a
    PrimNot *g1 = m.create_prim<PrimNot>();
    g1->set_input(0, a);
    g1->set_output(y1);

    PrimBuf *g2 = m.create_prim<PrimBuf>();
    g2->set_input(0, a);
    g2->set_output(y2);

    // a 的 fanout 应包含两个门
    CHECK(a->fanouts().size() == 2u);

    a->value().set_all(0, 0); a->value().val = 0x3;  // 0011
    y1->update_value(g1->eval(0));
    y2->update_value(g2->eval(0));

    CHECK_EQ(y1->value().val, 0xCull);  // ~0011 = 1100 (4-bit)
    CHECK_EQ(y2->value().val, 0x3ull);  // buf
}

// ============================================================================
// Latch
// ============================================================================

void test_latch() {
    ZLOG_RAW("--- test_latch ---");

    Module m("latch_test");
    Node *en = m.create_node("en", 1);
    Node *d  = m.create_node("d", 8);
    Node *q  = m.create_node("q", 8);

    PrimLatch *latch = m.create_prim<PrimLatch>();
    latch->set_en(en);
    latch->set_d(d);
    latch->set_output(q);

    // en=1, d=0x55 → 透明
    en->value().set_all(1, 0);
    d->value().set_all(0, 0); d->value().val = 0x55;
    q->update_value(latch->eval(0));
    CHECK_EQ(q->value().val, 0x55ull);

    // en=0, d=0xAA → 保持
    en->value().set_all(0, 0);
    d->value().val = 0xAA;
    q->update_value(latch->eval(0));
    CHECK_EQ(q->value().val, 0x55ull);  // 保持旧值
}

int main() {
    ZLOG_RAW("========== Netlist Unit Tests =========");

    test_node_basic();
    test_node_update_value();
    test_module_create();
    test_prim_and();
    test_prim_or_xor();
    test_prim_not_buf();
    test_prim_wide_signal();
    test_dff_posedge();
    test_dff_negedge();
    test_fanout_connection();
    test_latch();

    ZLOG_RAW("=======================================");
    ZLOG_RAW("Passed: {}, Failed: {}", g_passed, g_failed);
    return g_failed > 0 ? 1 : 0;
}
