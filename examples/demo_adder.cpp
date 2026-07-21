/**
 * @file demo_adder.cpp
 * @brief 手写网表示例: 4-bit 全加器 + DFF 计数器，端到端测试
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @date 2026-07-19
 *
 * 构建并运行:
 *   cmake -B build -DXSIM_BUILD_EXAMPLES=ON
 *   cmake --build build
 *   ./build/xsim_demo
 */
#include "netlist/module.h"
#include "prim/prim_logic.h"
#include "prim/prim_arithmetic.h"
#include "prim/prim_sequential.h"
#include "kernel/scheduler.h"
#include "logger.h"

using namespace xsim;

// ============================================================================
// 构建: 1-bit 半加器
//   s = a ^ b
//   c = a & b
// ============================================================================
void build_half_adder(Module &m, Node *a, Node *b, Node *s, Node *c_out) {
    // s = a ^ b
    auto *xor_gate = m.create_prim<PrimXor>();
    xor_gate->set_input(0, a);
    xor_gate->set_input(1, b);
    xor_gate->set_output(s);

    // c_out = a & b
    auto *and_gate = m.create_prim<PrimAnd>();
    and_gate->set_input(0, a);
    and_gate->set_input(1, b);
    and_gate->set_output(c_out);
}

// ============================================================================
// 构建: 1-bit 全加器 (2 个半加器 + 1 个 OR)
//   s  = a ^ b ^ cin
//   cout = (a & b) | (cin & (a ^ b))
// ============================================================================
void build_full_adder(Module &m, Node *a, Node *b, Node *cin,
                      Node *s, Node *cout) {
    Node *s1  = m.create_node("fa_s1", 1);
    Node *c1  = m.create_node("fa_c1", 1);
    Node *c2  = m.create_node("fa_c2", 1);

    build_half_adder(m, a, b, s1, c1);           // s1=a^b, c1=a&b
    build_half_adder(m, s1, cin, s, c2);          // s=s1^cin, c2=s1&cin

    auto *or_gate = m.create_prim<PrimOr>();       // cout = c1 | c2
    or_gate->set_input(0, c1);
    or_gate->set_input(1, c2);
    or_gate->set_output(cout);
}

// ============================================================================
// 构建: 4-bit 行波进位加法器
// ============================================================================
void build_ripple_adder_4bit(Module &m,
                             Node *a[4], Node *b[4],
                             Node *s[4], Node *cout) {
    Node *carry[5];
    for (int i = 0; i < 5; ++i)
        carry[i] = m.create_node("carry" + ZString(1, '0' + i), 1);

    // carry[0] = 0
    carry[0]->value().set_all(0, 0);

    for (int i = 0; i < 4; ++i) {
        ZString name = "fa" + ZString(1, '0' + i);
        build_full_adder(m, a[i], b[i], carry[i], s[i], carry[i + 1]);
    }
    // cout = carry[4]
    auto *buf = m.create_prim<PrimBuf>();
    buf->set_input(0, carry[4]);
    buf->set_output(cout);
}

// ============================================================================
// 构建: 4-bit 同步计数器 (4 DFF + 常数 +1 + 反馈)
// ============================================================================
void build_counter_4bit(Module &m, Node *clk, Node *rst,
                        Node *q[4]) {
    // q 初始为 0
    for (int i = 0; i < 4; ++i) {
        q[i]->value().set_all(0, 0);
    }

    // T flip-flop 实现的 4-bit 同步计数器:
    //   D_i = q_i ^ (enable_i)
    //   enable_0 = 1 (always toggle)
    //   enable_1 = q_0 (toggle when q_0=1)
    //   enable_2 = q_0 & q_1
    //   enable_3 = q_0 & q_1 & q_2

    Node *en[4];
    en[0] = m.create_node("en0", 1);
    en[0]->value().set_all(1, 0);  // always 1

    for (int i = 0; i < 4; ++i) {
        Node *d = m.create_node("d" + ZString(1, '0' + i), 1);
        // d = q[i] ^ en[i]
        auto *xor_gate = m.create_prim<PrimXor>();
        xor_gate->set_input(0, q[i]);
        xor_gate->set_input(1, en[i]);
        xor_gate->set_output(d);

        auto *dff = m.create_prim<PrimDff>(EdgeType::kPosedge);
        dff->set_clk(clk);
        dff->set_d(d);
        dff->set_rst(rst);
        dff->set_output(q[i]);

        // 生成下一级 enable
        if (i < 3) {
            en[i + 1] = m.create_node("en" + ZString(1, '0' + i + 1), 1);
            auto *and_gate = m.create_prim<PrimAnd>();
            and_gate->set_input(0, en[i]);
            and_gate->set_input(1, q[i]);
            and_gate->set_output(en[i + 1]);
        }
    }
}

// ============================================================================
// 辅助: 设置单 bit 节点值
// ============================================================================
void set_bit(Node *n, u8 val) {
    n->value().set_all(val & 1, 0);
}

void toggle_clk(Node *clk, Scheduler &sched, PrimDff *dffs[], int count,
                int dff_count) {
    for (int cycle = 0; cycle < count; ++cycle) {
        // posedge
        set_bit(clk, 1);
        for (int i = 0; i < dff_count; ++i)
            sched.schedule_eval(dffs[i], 0);
        sched.run();

        // negedge (DFF 只在 posedge 触发，这里用来分隔)
        set_bit(clk, 0);
        sched.run();
    }
}

// ============================================================================
// main
// ============================================================================
int main() {
    ZLOG_RAW("=== xsim Demo: 4-bit Ripple Adder + Counter ===");

    // ---- Part 1: 组合逻辑加法器 ----
    {
        ZLOG_RAW("--- Part 1: 4-bit Adder ---");
        Module m("adder_top");

        Node *a[4], *b[4], *s[4];
        Node *cout = m.create_node("cout", 1);

        for (int i = 0; i < 4; ++i) {
            char na[4] = {'a', (char)('0' + i), 0};
            char nb[4] = {'b', (char)('0' + i), 0};
            char ns[4] = {'s', (char)('0' + i), 0};
            a[i] = m.create_node(na, 1);
            b[i] = m.create_node(nb, 1);
            s[i] = m.create_node(ns, 1);
        }

        build_ripple_adder_4bit(m, a, b, s, cout);

        // 测试: 3 + 5 = 8 (0b0011 + 0b0101 = 0b1000)
        set_bit(a[0], 1); set_bit(a[1], 1); set_bit(a[2], 0); set_bit(a[3], 0);  // 3
        set_bit(b[0], 1); set_bit(b[1], 0); set_bit(b[2], 1); set_bit(b[3], 0);  // 5

        Scheduler sched;
        sched.init_design(m);
        sched.run();

        ZLOG_RAW("  3 + 5 = {}{}{}{} (cout={})",
                 s[3]->value().val, s[2]->value().val,
                 s[1]->value().val, s[0]->value().val,
                 cout->value().val);
        // 期望: s=1000 (8), cout=0
        bool ok = (s[0]->value().val == 0 && s[1]->value().val == 0 &&
                   s[2]->value().val == 0 && s[3]->value().val == 1 &&
                   cout->value().val == 0);
        ZLOG_RAW("  Result: {}", ok ? "PASS" : "FAIL");

        // 测试: 15 + 1 = 16 (0b1111 + 0b0001 = 0b0000, cout=1)
        set_bit(a[0], 1); set_bit(a[1], 1); set_bit(a[2], 1); set_bit(a[3], 1);
        set_bit(b[0], 1); set_bit(b[1], 0); set_bit(b[2], 0); set_bit(b[3], 0);

        sched = Scheduler();
        sched.init_design(m);
        sched.run();

        ZLOG_RAW("  15 + 1 = {}{}{}{} (cout={})",
                 s[3]->value().val, s[2]->value().val,
                 s[1]->value().val, s[0]->value().val,
                 cout->value().val);
        ok = (s[0]->value().val == 0 && s[1]->value().val == 0 &&
              s[2]->value().val == 0 && s[3]->value().val == 0 &&
              cout->value().val == 1);
        ZLOG_RAW("  Result: {}", ok ? "PASS" : "FAIL");
    }

    // ---- Part 2: 4-bit 同步计数器 ----
    {
        ZLOG_RAW("--- Part 2: 4-bit Counter ---");
        Module m("counter_top");

        Node *clk = m.create_node("clk", 1);
        Node *rst = m.create_node("rst", 1);
        Node *q[4];
        for (int i = 0; i < 4; ++i) {
            char n[4] = {'q', (char)('0' + i), 0};
            q[i] = m.create_node(n, 1);
        }

        build_counter_4bit(m, clk, rst, q);

        Scheduler sched;
        sched.init_design(m);
        sched.run();

        // 初始: clk=0, rst=1 → Q=0000
        set_bit(clk, 0);
        set_bit(rst, 1);
        sched = Scheduler();
        sched.schedule_eval(m.prims().back().get(), 0);  // trigger all
        sched.run();

        ZLOG_RAW("  After rst=1: q={}{}{}{}",
                 q[3]->value().val, q[2]->value().val,
                 q[1]->value().val, q[0]->value().val);

        // 释放复位
        set_bit(rst, 0);
        sched = Scheduler();
        sched.init_design(m);
        sched.run();

        // 跑 10 个时钟周期
        ZLOG_RAW("  Counting 10 cycles...");
        for (int cycle = 0; cycle < 10; ++cycle) {
            set_bit(clk, 1);
            sched = Scheduler();
            sched.init_design(m);
            sched.run();

            set_bit(clk, 0);
            sched = Scheduler();
            sched.init_design(m);
            sched.run();

            ZLOG_RAW("    cycle {}: q={}{}{}{}",
                     cycle,
                     q[3]->value().val, q[2]->value().val,
                     q[1]->value().val, q[0]->value().val);
        }
    }

    ZLOG_RAW("=== Demo Complete ===");
    return 0;
}
