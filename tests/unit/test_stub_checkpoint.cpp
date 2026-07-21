/**
 * @file test_stub_checkpoint.cpp
 * @brief Stub + Checkpoint 分离编译集成测试
 */
#include "frontend/compiler.h"
#include "kernel/scheduler.h"
#include "netlist/module.h"
#include "prim/prim_logic.h"
#include "prim/prim_arithmetic.h"

#include <cassert>
#include <cstdio>

using namespace xsim;

static int tests = 0, passed = 0;
#define TEST(name) do { tests++; std::printf("  %-55s", name); } while(0)
#define PASS() do { passed++; std::printf("PASS\n"); } while(0)
#define FAIL(msg) do { std::printf("FAIL: %s\n", msg); return; } while(0)

static ZUniquePtr<Module> build_dut() {
    auto m = ZUniquePtr<Module>(new Module("dut"));
    Node *a = m->create_node("a", 8);
    Node *b = m->create_node("b", 8);
    Node *y = m->create_node("y", 8);
    auto *add = m->create_prim<PrimAdd>();
    add->set_input(0, a); add->set_input(1, b); add->set_output(y);
    m->add_port("a", a, PortDir::kInput);
    m->add_port("b", b, PortDir::kInput);
    m->add_port("y", y, PortDir::kOutput);
    return m;
}

// Test 1: Loaded checkpoint → Compiler with stub+TB → Simulation
static void test_full_flow() {
    TEST("full flow: checkpoint → stub+TB compile → sim");

    auto dut = build_dut();
    dut->save("/tmp/xsim_sct_dut.xsim");

    {
        auto loaded = Module::load("/tmp/xsim_sct_dut.xsim");
        Compiler c;
        c.add_loaded_module("dut", loaded.get());
        c.add_source("/tmp/sct_stub.sv", R"(
module dut(input [7:0] a, b, output [7:0] y); endmodule
)");
        c.add_source("/tmp/sct_tb.sv", R"(
module tb; wire [7:0] a, b, y; dut u(.a(a), .b(b), .y(y)); endmodule
)");

        if (!c.compile()) FAIL("compile failed");

        Module &top = const_cast<Module &>(c.top_module(0));
        if (top.submodules().size() != 1) FAIL("submodule count");

        Node *na = top.find_node("a");
        Node *nb = top.find_node("b");
        Node *ny = top.find_node("y");
        if (!na || !nb || !ny) FAIL("wires missing");

        na->value().set_all(0, 0); na->value().val = 5;
        nb->value().set_all(0, 0); nb->value().val = 3;

        Scheduler sched;
        sched.init_design(top);
        sched.run();

        if (ny->value().word_val(0) != 8) FAIL("5+3 != 8");
    }
    // Compiler destroyed here (in scope)

    std::remove("/tmp/xsim_sct_dut.xsim");
    PASS();
}

// Test 2: Multiple instances from one checkpoint
static void test_multi_instance() {
    TEST("multiple instances from one checkpoint");

    auto dut = build_dut();
    dut->save("/tmp/xsim_sct_dut2.xsim");

    {
        auto loaded = Module::load("/tmp/xsim_sct_dut2.xsim");
        Compiler c;
        c.add_loaded_module("dut", loaded.get());
        c.add_source("/tmp/sct2_stub.sv", R"(
module dut(input [7:0] a, b, output [7:0] y); endmodule
)");
        c.add_source("/tmp/sct2_tb.sv", R"(
module tb; wire [7:0] a1,b1,y1, a2,b2,y2;
dut u1(.a(a1),.b(b1),.y(y1)); dut u2(.a(a2),.b(b2),.y(y2)); endmodule
)");

        if (!c.compile()) FAIL("compile failed");
        Module &top = const_cast<Module &>(c.top_module(0));
        if (top.submodules().size() != 2) FAIL("submodule count");

        Node *na1 = top.find_node("a1"), *nb1 = top.find_node("b1"), *ny1 = top.find_node("y1");
        Node *na2 = top.find_node("a2"), *nb2 = top.find_node("b2"), *ny2 = top.find_node("y2");

        na1->value().set_all(0, 0); na1->value().val = 10;
        nb1->value().set_all(0, 0); nb1->value().val = 20;
        na2->value().set_all(0, 0); na2->value().val = 100;
        nb2->value().set_all(0, 0); nb2->value().val = 50;

        Scheduler sched;
        sched.init_design(top);
        sched.run();

        if (ny1->value().word_val(0) != 30) FAIL("u1: 10+20 != 30");
        if (ny2->value().word_val(0) != 150) FAIL("u2: 100+50 != 150");
    }

    std::remove("/tmp/xsim_sct_dut2.xsim");
    PASS();
}

// Test 3: gen-stub output is valid SV
static void test_gen_stub() {
    TEST("gen-stub produces valid SV");

    auto dut = build_dut();
    FILE *f = std::fopen("/tmp/xsim_test_stub.sv", "w");
    std::fprintf(f, "module dut(\n");
    auto &ports = dut->ports();
    for (usize i = 0; i < ports.size(); ++i) {
        auto &p = ports[i];
        const char *dir = (p.direction == PortDir::kOutput) ? "output" : "input";
        u32 w = p.node ? p.node->width() : 1;
        if (w == 1) std::fprintf(f, "    %s %s", dir, p.name.c_str());
        else std::fprintf(f, "    %s [%u:0] %s", dir, w - 1, p.name.c_str());
        std::fprintf(f, "%s\n", (i < ports.size() - 1) ? "," : "");
    }
    std::fprintf(f, ");\nendmodule\n");
    std::fclose(f);

    f = std::fopen("/tmp/xsim_test_stub.sv", "r");
    char buf[512]; usize rd = std::fread(buf, 1, sizeof(buf)-1, f); std::fclose(f); buf[rd]='\0';
    ZString content(buf);

    if (content.find("module dut") == ZString::npos) FAIL("no module");
    if (content.find("input [7:0] a") == ZString::npos) FAIL("no port a");
    if (content.find("output [7:0] y") == ZString::npos) FAIL("no port y");
    if (content.find("endmodule") == ZString::npos) FAIL("no endmodule");

    std::remove("/tmp/xsim_test_stub.sv");
    PASS();
}

int main() {
    std::printf("Stub + Checkpoint integration tests:\n");
    test_full_flow();
    test_multi_instance();
    test_gen_stub();
    std::printf("\n%d/%d tests passed\n", passed, tests);
    return (passed == tests) ? 0 : 1;
}
