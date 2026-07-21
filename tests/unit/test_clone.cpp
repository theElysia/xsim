/**
 * @file test_clone.cpp
 * @brief Module::clone() + Simulation 单元测试
 */
#include "netlist/module.h"
#include "kernel/scheduler.h"
#include "kernel/simulation.h"
#include "prim/prim_logic.h"
#include "prim/prim_arithmetic.h"
#include "prim/prim_sequential.h"
#include "prim/prim_memory.h"

#include <cassert>
#include <cstdio>
#include <string>

using namespace xsim;

static int tests = 0, passed = 0;

#define TEST(name) do { tests++; std::printf("  %-55s", name); } while(0)
#define PASS() do { passed++; std::printf("PASS\n"); } while(0)
#define FAIL(msg) do { std::printf("FAIL: %s\n", msg); return; } while(0)

// ============================================================================
// Test 1: clone 简单模块 (只有 nodes)
// ============================================================================
static void test_clone_simple() {
    TEST("clone simple module (nodes only)");
    Module m("top");
    m.create_node("a", 8);
    m.create_node("b", 8);
    Node *c = m.create_node("c", 1);
    c->value().set_all(0, 0); c->value().val = 1;

    auto cloned = m.clone();
    if (cloned->name() != "top") FAIL("name mismatch");
    if (cloned->nodes().size() != 3) FAIL("node count");
    Node *cc = cloned->find_node("c");
    if (!cc) FAIL("node c missing");
    if (cc->value().word_val(0) != 1) FAIL("value not copied");

    // Verify independence
    cc->value().val = 0;
    if (c->value().word_val(0) != 1) FAIL("not independent (original modified)");

    PASS();
}

// ============================================================================
// Test 2: clone 带 Prims + 连接
// ============================================================================
static void test_clone_prims() {
    TEST("clone with prims and connections");
    Module m("top");
    Node *a = m.create_node("a", 8);
    Node *b = m.create_node("b", 8);
    Node *y = m.create_node("y", 8);

    auto *gate = m.create_prim<PrimAnd>();
    gate->set_input(0, a); gate->set_input(1, b);
    gate->set_output(y);

    a->value().set_all(0, 0); a->value().val = 0x0F;
    b->value().set_all(0, 0); b->value().val = 0x33;

    auto cloned = m.clone();
    if (cloned->prims().size() != 1) FAIL("prim count");

    PrimBase *cg = cloned->prims()[0].get();
    if (cg->prim_type() != PrimType::kAnd) FAIL("prim type");
    if (cg->input_count() != 2) FAIL("input count");
    if (!cg->input(0) || cg->input(0)->name() != "a") FAIL("input 0 name");
    if (!cg->input(1) || cg->input(1)->name() != "b") FAIL("input 1 name");
    if (!cg->output() || cg->output()->name() != "y") FAIL("output name");

    // Verify independence: change clone input, original unchanged
    cg->input(0)->value().set_all(1, 0);
    if (a->value().word_val(0) != 0x0F) FAIL("not independent");

    PASS();
}

// ============================================================================
// Test 3: clone Dff (额外状态)
// ============================================================================
static void test_clone_dff() {
    TEST("clone Dff with extra state");
    Module m("top");
    Node *clk = m.create_node("clk", 1);
    Node *d = m.create_node("d", 8);
    Node *q = m.create_node("q", 8);

    auto *dff = m.create_prim<PrimDff>(EdgeType::kNegedge);
    dff->set_clk(clk); dff->set_d(d); dff->set_output(q);
    dff->use_nba = true;

    auto cloned = m.clone();
    if (cloned->prims().size() != 1) FAIL("prim count");

    PrimDff *cd = dynamic_cast<PrimDff *>(cloned->prims()[0].get());
    if (!cd) FAIL("not PrimDff");
    if (!cd->use_nba) FAIL("use_nba not copied");

    PASS();
}

// ============================================================================
// Test 4: clone Memory
// ============================================================================
static void test_clone_memory() {
    TEST("clone with memory");
    Module m("top");
    Node *addr = m.create_node("addr", 4);
    Node *wdata = m.create_node("wdata", 8);
    Node *rdata = m.create_node("rdata", 8);

    auto *mem = m.create_memory("mem", 8, 16);
    auto *reader = m.create_prim<PrimAddressRead>();
    reader->set_input(0, addr);
    for (u32 i = 0; i < mem->depth(); ++i)
        reader->set_input(i + 1, mem->word(i));
    reader->set_output(rdata);

    auto cloned = m.clone();
    if (cloned->memories().size() != 1) FAIL("memory count");
    if (cloned->memories()[0]->depth() != 16) FAIL("memory depth");
    if (cloned->prims().size() != 1) FAIL("prim count");

    // Verify reader is properly connected
    PrimBase *cr = cloned->prims()[0].get();
    if (cr->input_count() != 17) FAIL("reader input count");
    if (cr->input(1) != cloned->memories()[0]->word(0)) FAIL("word not connected");

    PASS();
}

// ============================================================================
// Test 5: clone 子模块
// ============================================================================
static void test_clone_submodule() {
    TEST("clone with submodules");
    Module top("top");
    top.create_node("top_sig", 4);

    auto sub = ZUniquePtr<Module>(new Module("sub"));
    sub->create_node("sub_sig", 8);
    top.add_submodule(std::move(sub));

    auto cloned = top.clone();
    if (cloned->submodules().size() != 1) FAIL("submodule count");
    if (cloned->submodules()[0]->name() != "sub") FAIL("submodule name");
    if (cloned->submodules()[0]->nodes().size() != 1) FAIL("sub node count");

    PASS();
}

// ============================================================================
// Test 6: clone ports
// ============================================================================
static void test_clone_ports() {
    TEST("clone ports");
    Module m("top");
    Node *a = m.create_node("a", 8);
    m.add_port("a", a, PortDir::kInput);

    auto cloned = m.clone();
    if (cloned->ports().size() != 1) FAIL("port count");
    if (cloned->ports()[0].name != "a") FAIL("port name");
    if (cloned->ports()[0].direction != PortDir::kInput) FAIL("port dir");

    PASS();
}

// ============================================================================
// Test 7: Simulation 基本使用
// ============================================================================
static void test_simulation_basic() {
    TEST("Simulation basic usage");
    Module m("top");
    Node *a = m.create_node("a", 8);
    Node *b = m.create_node("b", 8);
    Node *y = m.create_node("y", 8);

    auto *add = m.create_prim<PrimAdd>();
    add->set_input(0, a); add->set_input(1, b);
    add->set_output(y);

    Simulation sim(m);
    sim.set_signal("a", 5);
    sim.set_signal("b", 3);
    sim.run();

    if (sim.get_signal("y") != 8)
        FAIL("5+3 should be 8");

    PASS();
}

// ============================================================================
// Test 8: Simulation fork (克隆 + 独立仿真)
// ============================================================================
static void test_simulation_fork() {
    TEST("Simulation fork (independent runs)");
    Module m("top");
    Node *a = m.create_node("a", 8);
    Node *b = m.create_node("b", 8);
    Node *y = m.create_node("y", 8);

    auto *add = m.create_prim<PrimAdd>();
    add->set_input(0, a); add->set_input(1, b);
    add->set_output(y);

    Simulation sim1(m);
    sim1.set_signal("a", 5);
    sim1.set_signal("b", 3);

    Simulation sim2 = sim1.fork();
    sim2.set_signal("b", 10);

    sim1.run();
    sim2.run();

    if (sim1.get_signal("y") != 8)
        FAIL("sim1: 5+3 should be 8");
    if (sim2.get_signal("y") != 15)
        FAIL("sim2: 5+10 should be 15");

    PASS();
}

// ============================================================================
// Test 9: Simulation reset + re-run
// ============================================================================
static void test_simulation_reset() {
    TEST("Simulation reset and re-run");
    Module m("top");
    Node *a = m.create_node("a", 8);
    Node *b = m.create_node("b", 8);
    Node *y = m.create_node("y", 8);

    auto *add = m.create_prim<PrimAdd>();
    add->set_input(0, a); add->set_input(1, b);
    add->set_output(y);

    Simulation sim(m);

    // First run
    sim.set_signal("a", 1); sim.set_signal("b", 2);
    sim.run();
    if (sim.get_signal("y") != 3) FAIL("first run: 1+2 should be 3");

    // Reset + re-run with different values
    sim.set_signal("a", 10); sim.set_signal("b", 20);
    sim.run();
    if (sim.get_signal("y") != 30) FAIL("second run: 10+20 should be 30");

    PASS();
}

int main() {
    std::printf("Clone + Simulation tests:\n");

    test_clone_simple();
    test_clone_prims();
    test_clone_dff();
    test_clone_memory();
    test_clone_submodule();
    test_clone_ports();
    test_simulation_basic();
    test_simulation_fork();
    test_simulation_reset();

    std::printf("\n%d/%d tests passed\n", passed, tests);
    return (passed == tests) ? 0 : 1;
}
