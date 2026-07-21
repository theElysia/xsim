/**
 * @file test_checkpoint.cpp
 * @brief Checkpoint round-trip 测试
 *
 * 验证:
 *   1. 简单 Module → dump → load → 结构一致
 *   2. 带 Prims + 连接的 Module
 *   3. 带 Memory 的 Module
 *   4. 带子模块的 Module
 *   5. 仿真一致性: 保存→加载→仿真结果相同
 */
#include "kernel/scheduler.h"
#include "netlist/module.h"
#include "output/netlist_dump.h"
#include "prim/prim_arithmetic.h"
#include "prim/prim_bitwrite.h"
#include "prim/prim_display.h"
#include "prim/prim_logic.h"
#include "prim/prim_memory.h"
#include "prim/prim_sequential.h"
#include "prim/prim_time.h"

#include <cassert>
#include <cstdio>
#include <string>

using namespace xsim;

static int tests = 0;
static int passed = 0;

#define TEST(name)                    \
    do                                \
    {                                 \
        tests++;                      \
        std::printf("  %-50s", name); \
    } while (0)
#define PASS()                 \
    do                         \
    {                          \
        passed++;              \
        std::printf("PASS\n"); \
    } while (0)
#define FAIL(msg)                       \
    do                                  \
    {                                   \
        std::printf("FAIL: %s\n", msg); \
        return;                         \
    } while (0)

// ============================================================================
// Test 1: 简单模块 (只有 Nodes, 无 Prims)
// ============================================================================
static void test_simple_module()
{
    TEST("simple module (nodes only)");

    Module m("top");
    m.create_node("a", 8);
    m.create_node("b", 8);
    m.create_node("c", 1);

    m.save("/tmp/xsim_test_simple.xsim");
    auto loaded = Module::load("/tmp/xsim_test_simple.xsim");
    assert(loaded);

    if (loaded->name() != "top")
        FAIL("name mismatch");
    if (loaded->nodes().size() != 3)
        FAIL("node count mismatch");
    if (!loaded->find_node("a"))
        FAIL("node a missing");
    if (!loaded->find_node("b"))
        FAIL("node b missing");
    if (!loaded->find_node("c"))
        FAIL("node c missing");

    std::remove("/tmp/xsim_test_simple.xsim");
    PASS();
}

// ============================================================================
// Test 2: 带 Prims 和连接的模块
// ============================================================================
static void test_prims_connections()
{
    TEST("prims with connections");

    Module m("top");
    Node *a = m.create_node("a", 8);
    Node *b = m.create_node("b", 8);
    Node *y = m.create_node("y", 8);

    auto *gate = m.create_prim<PrimAnd>();
    gate->set_input(0, a);
    gate->set_input(1, b);
    gate->set_output(y);

    a->value().set_all(0, 0);
    a->value().val = 0x0F;
    b->value().set_all(0, 0);
    b->value().val = 0x33;

    m.save("/tmp/xsim_test_prims.xsim");
    auto loaded = Module::load("/tmp/xsim_test_prims.xsim");
    assert(loaded);

    if (loaded->prims().size() != 1)
        FAIL("prim count mismatch");

    PrimBase *lg = loaded->prims()[0].get();
    if (lg->prim_type() != PrimType::kAnd)
        FAIL("prim type mismatch");
    if (lg->input_count() != 2)
        FAIL("input count mismatch");
    if (!lg->input(0) || lg->input(0)->name() != "a")
        FAIL("input 0 mismatch");
    if (!lg->input(1) || lg->input(1)->name() != "b")
        FAIL("input 1 mismatch");
    if (!lg->output() || lg->output()->name() != "y")
        FAIL("output mismatch");

    // Verify driver/fanout rebuilt
    if (lg->output()->driver_count() != 1)
        FAIL("driver count mismatch");

    std::remove("/tmp/xsim_test_prims.xsim");
    PASS();
}

// ============================================================================
// Test 3: SimValue 内联/指针模式
// ============================================================================
static void test_simvalue_modes()
{
    TEST("SimValue inline/pointer modes");

    Module m("top");
    Node *n1 = m.create_node("narrow", 4);
    Node *n2 = m.create_node("wide", 128);

    n1->value().set_all(0, 0);
    n1->value().val = 0xA;
    n2->value().set_all(0, 0);
    n2->value().word_val_ref(0) = 0xDEADBEEFCAFEull;
    n2->value().word_val_ref(1) = 0x1234567890ABCDull;

    m.save("/tmp/xsim_test_value.xsim");
    auto loaded = Module::load("/tmp/xsim_test_value.xsim");
    assert(loaded);

    Node *ln1 = loaded->find_node("narrow");
    Node *ln2 = loaded->find_node("wide");
    if (!ln1 || !ln2)
        FAIL("node missing");

    if (ln1->value().word_val(0) != 0xA)
        FAIL("narrow value mismatch");
    if (ln2->value().word_val(0) != 0xDEADBEEFCAFEull)
        FAIL("wide val[0] mismatch");
    if (ln2->value().word_val(1) != 0x1234567890ABCDull)
        FAIL("wide val[1] mismatch");

    std::remove("/tmp/xsim_test_value.xsim");
    PASS();
}

// ============================================================================
// Test 4: Prim 子类额外状态 (Dff + BitWrite + Display)
// ============================================================================
static void test_prim_extra_state()
{
    TEST("prim extra state (Dff/BitWrite/Display)");

    Module m("top");
    Node *clk = m.create_node("clk", 1);
    Node *d = m.create_node("d", 8);
    Node *q = m.create_node("q", 8);
    Node *base = m.create_node("base", 16);
    Node *nv = m.create_node("nv", 4);
    Node *out = m.create_node("out", 16);

    auto *dff = m.create_prim<PrimDff>(EdgeType::kNegedge);
    dff->set_clk(clk);
    dff->set_d(d);
    dff->set_output(q);

    auto *bw = m.create_prim<PrimBitWrite>();
    bw->set_range(7, 4);
    bw->set_input(0, base);
    bw->set_input(1, nv);

    auto *disp = m.create_prim<PrimDisplay>();
    disp->set_format("test=%d");
    disp->set_input(0, clk);

    m.save("/tmp/xsim_test_extra.xsim");
    auto loaded = Module::load("/tmp/xsim_test_extra.xsim");
    assert(loaded);

    if (loaded->prims().size() != 3)
        FAIL("prim count mismatch");

    // Find Dff
    PrimDff *ldff = nullptr;
    PrimBitWrite *lbw = nullptr;
    PrimDisplay *ldisp = nullptr;
    for (auto &pp : loaded->prims())
    {
        if (pp->prim_type() == PrimType::kDff)
            ldff = dynamic_cast<PrimDff *>(pp.get());
        if (pp->prim_type() == PrimType::kBitWrite)
            lbw = dynamic_cast<PrimBitWrite *>(pp.get());
        if (pp->prim_type() == PrimType::kDisplay)
            ldisp = dynamic_cast<PrimDisplay *>(pp.get());
    }

    if (!ldff)
        FAIL("Dff not found");
    // if (ldff->prev_clk().width() != 1) FAIL("Dff prev_clk width mismatch");
    if (!lbw)
        FAIL("BitWrite not found");
    if (!ldisp)
        FAIL("Display not found");
    if (!ldisp->is_newline())
        FAIL("Display newline mismatch");

    std::remove("/tmp/xsim_test_extra.xsim");
    PASS();
}

// ============================================================================
// Test 5: Memory
// ============================================================================
static void test_memory()
{
    TEST("memory");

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

    auto *writer = m.create_prim<PrimAddressWrite>();
    writer->set_input(0, addr);
    writer->set_input(1, wdata);
    writer->set_words(mem->words());

    m.save("/tmp/xsim_test_mem.xsim");
    auto loaded = Module::load("/tmp/xsim_test_mem.xsim");
    assert(loaded);

    if (loaded->memories().size() != 1)
        FAIL("memory count mismatch");
    if (loaded->memories()[0]->name() != "mem")
        FAIL("memory name mismatch");
    if (loaded->memories()[0]->depth() != 16)
        FAIL("memory depth mismatch");

    std::remove("/tmp/xsim_test_mem.xsim");
    PASS();
}

// ============================================================================
// Test 6: 子模块
// ============================================================================
static void test_submodules()
{
    TEST("submodules");

    Module top("top");
    top.create_node("top_sig", 4);

    auto sub = ZUniquePtr<Module>(new Module("sub"));
    sub->create_node("sub_sig", 8);
    top.add_submodule(std::move(sub));

    top.save("/tmp/xsim_test_sub.xsim");
    auto loaded = Module::load("/tmp/xsim_test_sub.xsim");
    assert(loaded);

    if (loaded->submodules().size() != 1)
        FAIL("submodule count mismatch");
    if (loaded->submodules()[0]->name() != "sub")
        FAIL("submodule name mismatch");
    if (loaded->submodules()[0]->nodes().size() != 1)
        FAIL("sub node count mismatch");

    std::remove("/tmp/xsim_test_sub.xsim");
    PASS();
}

// ============================================================================
// Test 7: 仿真一致性 (round-trip sim)
// ============================================================================
static void test_simulation_consistency()
{
    TEST("simulation consistency (round-trip)");

    // 8-bit adder: a + b → sum (using Xor+And)
    Module m("adder");
    Node *a = m.create_node("a", 8);
    Node *b = m.create_node("b", 8);
    Node *sum = m.create_node("sum", 8);
    Node *carry = m.create_node("carry", 8);

    // sum = a ^ b (bitwise XOR)
    auto *xor1 = m.create_prim<PrimXor>();
    xor1->set_input(0, a);
    xor1->set_input(1, b);
    xor1->set_output(sum);

    // carry = a & b (bitwise AND)
    auto *and1 = m.create_prim<PrimAnd>();
    and1->set_input(0, a);
    and1->set_input(1, b);
    and1->set_output(carry);

    a->value().set_all(0, 0);
    a->value().val = 5;
    b->value().set_all(0, 0);
    b->value().val = 3;

    // Save
    m.save("/tmp/xsim_test_sim.xsim");

    // Load and simulate
    auto loaded = Module::load("/tmp/xsim_test_sim.xsim");
    assert(loaded);

    Scheduler sched;
    sched.init_design(*loaded);
    sched.run();

    Node *lsum = loaded->find_node("sum");
    Node *lcarry = loaded->find_node("carry");
    if (!lsum || !lcarry)
        FAIL("node missing after load");

    // 5 ^ 3 = 6 (0110), 5 & 3 = 1 (0001)
    u64 sum_val = lsum->value().word_val(0);
    u64 carry_val = lcarry->value().word_val(0);
    if (sum_val != 6)
    {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "sum expected 6, got %llu", (unsigned long long)sum_val);
        FAIL(buf);
    }
    if (carry_val != 1)
    {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "carry expected 1, got %llu", (unsigned long long)carry_val);
        FAIL(buf);
    }

    std::remove("/tmp/xsim_test_sim.xsim");
    PASS();
}

// ============================================================================
// Test 8: Ports
// ============================================================================
static void test_ports()
{
    TEST("ports");

    Module m("top");
    Node *a = m.create_node("a", 8);
    Node *b = m.create_node("b", 8);
    m.add_port("a", a, PortDir::kInput);
    m.add_port("b", b, PortDir::kOutput);

    m.save("/tmp/xsim_test_ports.xsim");
    auto loaded = Module::load("/tmp/xsim_test_ports.xsim");
    assert(loaded);

    if (loaded->ports().size() != 2)
        FAIL("port count mismatch");
    if (loaded->ports()[0].name != "a")
        FAIL("port 0 name mismatch");
    if (loaded->ports()[0].direction != PortDir::kInput)
        FAIL("port 0 dir mismatch");
    if (loaded->ports()[1].name != "b")
        FAIL("port 1 name mismatch");
    if (loaded->ports()[1].direction != PortDir::kOutput)
        FAIL("port 1 dir mismatch");

    std::remove("/tmp/xsim_test_ports.xsim");
    PASS();
}

// ============================================================================
// Test 9: $time/$random Prim 状态
// ============================================================================
static void test_random_state()
{
    TEST("PrimRandom state preservation");

    Module m("top");
    auto *rnd = m.create_prim<PrimRandom>(42);
    Node *out = m.create_node("rand_out", 32);
    rnd->set_output(out);

    m.save("/tmp/xsim_test_rnd.xsim");
    auto loaded = Module::load("/tmp/xsim_test_rnd.xsim");
    assert(loaded);

    // Both should produce same first random number
    Scheduler s1, s2;
    s1.init_design(m);
    s1.run();
    u64 v1 = m.find_node("rand_out")->value().word_val(0);

    s2.init_design(*loaded);
    s2.run();
    u64 v2 = loaded->find_node("rand_out")->value().word_val(0);

    if (v1 != v2)
        FAIL("random seed not preserved");

    std::remove("/tmp/xsim_test_rnd.xsim");
    PASS();
}

int main()
{
    std::printf("Checkpoint round-trip tests:\n");

    test_simple_module();
    test_prims_connections();
    test_simvalue_modes();
    test_prim_extra_state();
    test_memory();
    test_submodules();
    test_ports();
    test_random_state();
    test_simulation_consistency();

    std::printf("\n%d/%d tests passed\n", passed, tests);
    return (passed == tests) ? 0 : 1;
}
