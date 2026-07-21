/**
 * @file test_scheduler.cpp
 * @brief 调度器单元测试（TimingWheel / StratifiedQueue / Scheduler 集成）
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 */
#include "kernel/scheduler.h"
#include "netlist/module.h"
#include "prim/prim_logic.h"
#include "prim/prim_sequential.h"
#include "test_common.h"

// ============================================================================
// TimingWheel
// ============================================================================

void test_timing_wheel_basic()
{
    ZLOG_RAW("--- test_timing_wheel_basic ---");

    TimingWheel tw;
    CHECK(tw.empty());

    // schedule 事件
    Event e1 = Event::make_finish();
    tw.schedule(std::move(e1), 100000); // 100 ps = 100000 fs

    Event e2 = Event::make_finish();
    tw.schedule(std::move(e2), 50000); //  50 ps =  50000 fs

    CHECK(!tw.empty());
    CHECK_EQ(tw.next_time(), 50000u);

    // 拉取最早批次
    Time t;
    auto batch = tw.next_batch(t);
    CHECK_EQ(t, 50000u);
    CHECK_EQ(batch.size(), 1u);

    // 下一批
    batch = tw.next_batch(t);
    CHECK_EQ(t, 100000u);
    CHECK_EQ(batch.size(), 1u);

    CHECK(tw.empty());
}

void test_timing_wheel_same_time()
{
    ZLOG_RAW("--- test_timing_wheel_same_time ---");

    TimingWheel tw;
    tw.schedule(Event::make_finish(), 10000); // 10 ps
    tw.schedule(Event::make_finish(), 10000);
    tw.schedule(Event::make_finish(), 20000); // 20 ps

    Time t;
    auto batch = tw.next_batch(t);
    CHECK_EQ(t, 10000u);
    CHECK_EQ(batch.size(), 2u); // 同时间合并

    batch = tw.next_batch(t);
    CHECK_EQ(t, 20000u);
    CHECK_EQ(batch.size(), 1u);
}

// ============================================================================
// StratifiedQueue
// ============================================================================

void test_stratified_queue()
{
    ZLOG_RAW("--- test_stratified_queue ---");

    StratifiedQueue sq;
    CHECK(!sq.has_events());

    // 入队
    sq.push_active(Event::make_finish());
    sq.push_inactive(Event::make_finish());
    sq.push_nba(Event::make_finish());

    CHECK(sq.has_events());
    CHECK(!sq.active_empty());

    // drain active
    auto active = sq.drain_active();
    CHECK_EQ(active.size(), 1u);
    CHECK(sq.active_empty());
    CHECK(!sq.inactive_empty());

    // promote inactive
    sq.promote_inactive();
    CHECK(!sq.active_empty());
    CHECK(sq.inactive_empty());

    active = sq.drain_active();
    CHECK_EQ(active.size(), 1u);

    // promote nba
    sq.promote_nba();
    CHECK(!sq.active_empty());

    active = sq.drain_active();
    CHECK_EQ(active.size(), 1u);
    CHECK(!sq.has_events());
}

// ============================================================================
// Scheduler 集成: 基本门
// ============================================================================

void test_scheduler_and_gate()
{
    ZLOG_RAW("--- test_scheduler_and_gate ---");

    // 构建: y = a & b
    Module m("top");
    Node *a = m.create_node("a", 8);
    Node *b = m.create_node("b", 8);
    Node *y = m.create_node("y", 8);

    auto *gate = m.create_prim<PrimAnd>();
    gate->set_input(0, a);
    gate->set_input(1, b);
    gate->set_output(y);

    // 设输入
    a->value().set_all(0, 0);
    a->value().val = 0x0F;
    b->value().set_all(0, 0);
    b->value().val = 0xFF;

    // 初始化并运行
    Scheduler sched;
    sched.init_design(m);
    sched.run();

    CHECK_EQ(y->value().val, 0x0Full); // 0x0F & 0xFF = 0x0F

    // 修改输入 a → 触发扇出
    a->value().val = 0x03;
    sched.schedule_eval(gate, 0);
    Scheduler s2;
    // 用新调度器手动跑一个 delta: 先 init 所有原语
    s2.schedule_eval(gate, 0);
    s2.run();

    CHECK_EQ(y->value().val, 0x03ull); // 0x03 & 0xFF = 0x03
}

// ============================================================================
// Scheduler 集成: 门链
// ============================================================================

void test_scheduler_gate_chain()
{
    ZLOG_RAW("--- test_scheduler_gate_chain ---");

    // 构建: a → NOT → n1 → AND(b) → y
    Module m("chain");
    Node *a = m.create_node("a", 4);
    Node *b = m.create_node("b", 4);
    Node *n1 = m.create_node("n1", 4);
    Node *y = m.create_node("y", 4);

    auto *not_gate = m.create_prim<PrimNot>();
    not_gate->set_input(0, a);
    not_gate->set_output(n1);

    auto *and_gate = m.create_prim<PrimAnd>();
    and_gate->set_input(0, n1);
    and_gate->set_input(1, b);
    and_gate->set_output(y);

    a->value().set_all(0, 0);
    a->value().val = 0x5; // 0101
    b->value().set_all(0, 0);
    b->value().val = 0xF; // 1111

    Scheduler sched;
    sched.init_design(m);
    sched.run();

    // n1 = ~a = ~0101 = 1010
    CHECK_EQ(n1->value().val, 0xAu);
    // y = n1 & b = 1010 & 1111 = 1010
    CHECK_EQ(y->value().val, 0xAu);
}

// ============================================================================
// Scheduler 集成: 带延迟
// ============================================================================

void test_scheduler_with_delay()
{
    ZLOG_RAW("--- test_scheduler_with_delay ---");

    Module m("delay_test");
    Node *a = m.create_node("a", 8);
    Node *y = m.create_node("y", 8);

    auto *buf = m.create_prim<PrimBuf>();
    buf->set_input(0, a);
    buf->set_output(y);
    buf->set_delay(PrimDelay::uniform(1000000)); // 1μs = 1_000_000 fs

    a->value().set_all(0, 0);
    a->value().val = 0x42;

    Scheduler sched;
    sched.init_design(m);
    sched.run();
    // 惯性延迟: Buf delay=1_000_000 → 初始值在 time=1_000_000 生效
    CHECK_EQ(y->value().val, 0x42ull);
    CHECK_EQ(sched.current_time(), 1000000u);

    // 修改输入 → 惯性延迟调度
    a->value().val = 0xAB;
    sched.schedule_eval(buf, 0);
    sched.run();

    CHECK_EQ(y->value().val, 0xABull);
    CHECK_EQ(sched.current_time(), 2000000u);
}

// ============================================================================
// Scheduler 集成: DFF
// ============================================================================

void test_scheduler_dff()
{
    ZLOG_RAW("--- test_scheduler_dff ---");

    Module m("dff");
    Node *clk = m.create_node("clk", 1);
    Node *d = m.create_node("d", 8);
    Node *q = m.create_node("q", 8);

    auto *dff = m.create_prim<PrimDff>(EdgeType::kPosedge);
    dff->set_clk(clk);
    dff->set_d(d);
    dff->set_output(q);

    // 初始: clk=0, d=0x55
    clk->value().set_all(0, 0);
    d->value().set_all(0, 0);
    d->value().val = 0x55;

    Scheduler sched;
    sched.init_design(m);
    sched.run();
    // 初始无 posedge，Q 保持 X
    CHECK_EQ(q->value().bit(0), SimBit::kX);

    // posedge: clk 0→1
    clk->value().set_all(1, 0);
    sched.schedule_eval(dff, 0);
    sched.run();
    CHECK_EQ(q->value().val, 0x55ull);
}

// ============================================================================
// 多 delta cycle
// ============================================================================

void test_scheduler_multi_delta()
{
    ZLOG_RAW("--- test_scheduler_multi_delta ---");

    // 环形: NOT1(y=a) → NOT2(z=y) → z 驱动回 a (实际不应该，只是测试多 delta)
    // 简化: 两个 NOT 串联，检测 signal 稳定
    Module m("multi_delta");
    Node *a = m.create_node("a", 4);
    Node *y = m.create_node("y", 4);
    Node *z = m.create_node("z", 4);

    auto *n1 = m.create_prim<PrimNot>();
    n1->set_input(0, a);
    n1->set_output(y);

    auto *n2 = m.create_prim<PrimNot>();
    n2->set_input(0, y);
    n2->set_output(z);

    a->value().set_all(0, 0);
    a->value().val = 0x5; // 0101

    Scheduler sched;
    sched.init_design(m);
    sched.run();

    // n1: ~0101 = 1010; n2: ~1010 = 0101
    CHECK_EQ(y->value().val, 0xAu);
    CHECK_EQ(z->value().val, 0x5ull);

    // 确认 delta 被推进了
    // init_design 先求值 n1 (a变化→调度n2)→n2求值 → 至少 2 个 active 处理
    CHECK(sched.delta_count() > 1u);
}

// ============================================================================
// Stratum 顺序: active → inactive → nba
// ============================================================================

void test_stratum_ordering()
{
    ZLOG_RAW("--- test_stratum_ordering ---");

    Module m("stratum");
    Node *a = m.create_node("a", 4);
    Node *y = m.create_node("y", 4);

    auto *buf = m.create_prim<PrimBuf>();
    buf->set_input(0, a);
    buf->set_output(y);

    a->value().set_all(0, 0);
    a->value().val = 0x1;

    Scheduler sched;
    sched.init_design(m);
    sched.run();
    CHECK_EQ(y->value().val, 0x1ull);

    // active 中同时有 update 和 eval → eval 应先看到新值
    a->value().val = 0x2;
    // 同时调度 a 的更新 和 buf 的求值
    SimValue v2(4);
    v2.set_all(0, 0);
    v2.val = 0x2;
    sched.schedule_update(a, v2, 3, 0, 0); // 全宽度更新 a
    sched.schedule_eval(buf, 0);           // 求值 buf
    sched.run();

    CHECK_EQ(y->value().val, 0x2ull);
}

int main()
{
    ZLOG_RAW("========== Scheduler Unit Tests =========");

    test_timing_wheel_basic();
    test_timing_wheel_same_time();
    test_stratified_queue();
    test_scheduler_and_gate();
    test_scheduler_gate_chain();
    test_scheduler_with_delay();
    test_scheduler_dff();
    test_scheduler_multi_delta();
    test_stratum_ordering();

    ZLOG_RAW("=========================================");
    ZLOG_RAW("Passed: {}, Failed: {}", g_passed, g_failed);
    return g_failed > 0 ? 1 : 0;
}
