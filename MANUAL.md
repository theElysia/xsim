# xsim Manual

## 目录

- [1. 命令行用法](#1-命令行用法)
- [2. C++ API — 手写网表仿真](#2-c-api--手写网表仿真)
- [3. C++ TB — Checkpoint 工作流](#3-c-tb--checkpoint-工作流)
- [4. Simulation 包装类](#4-simulation-包装类)
- [5. 参考：API 速查](#5-参考api-速查)

---

## 1. 命令行用法

### 基本仿真

```bash
xsim simulate [options] <file.sv...>
```

### 选项

| 选项 | 说明 | 默认值 |
|------|------|--------|
| `-t, --top <name>` | Top module 名 | 最后一个模块 |
| `-o, --output <path>` | VCD 波形文件 | `wave.vcd` |
| `--timescale <scale>` | VCD timescale (如 `1ns`) **仅影响波形, 不改变仿真精度** | `1ps` |
| `--sdf <path>` | SDF 反标文件 | — |
| `--save <path>` | 保存 checkpoint | — |
| `--gen-stub <path>` | 生成 SV stub 文件 | — |
| `--load <path>` | 加载 checkpoint 模块 (可多次使用) | — |
| `-h, --help` | 显示帮助 | — |

### 示例

```bash
# 基本仿真
xsim simulate design.sv tb.sv

# 指定 top module + VCD + SDF
xsim simulate -t my_testbench design.sv tb.sv -o wave.vcd --sdf delay.sdf

# 分离编译 DUT + TB
xsim simulate --top dut --save dut.xsim --gen-stub dut_stub.sv dut.sv
xsim simulate dut_stub.sv tb.sv --load dut.xsim -o wave.vcd

# 多 TB: 同一个 DUT checkpoint, 不同的 TB
xsim simulate dut_stub.sv tb_alu.sv   --load dut.xsim -o alu.vcd
xsim simulate dut_stub.sv tb_shift.sv --load dut.xsim -o shift.vcd
```

### 编译模式

| 模式 | cmake 选项 | 说明 |
|------|-----------|------|
| 4 值 (默认) | `-DXSIM_VALUE_2=OFF` | 0/1/X/Z 全支持, SimValue 24B |
| 2 值 | `-DXSIM_VALUE_2=ON` | 纯 0/1, SimValue 16B, 更快 |

```bash
# 4-value build
cmake -B build -DCMAKE_BUILD_TYPE=Release -DXSIM_BUILD_FRONTEND=ON -DXSIM_BUILD_TESTS=ON
cmake --build build -j$(nproc)

# 2-value build
cmake -B build_2v -DCMAKE_BUILD_TYPE=Release -DXSIM_BUILD_FRONTEND=ON -DXSIM_BUILD_TESTS=ON -DXSIM_VALUE_2=ON
cmake --build build_2v -j$(nproc)
```

### 仿真精度与 timescale

xsim 内部时间单位统一为 **fs（飞秒）**。SV 中的 `#N` 延迟会根据 slang 解析出的 `timescale 自动转换为 fs：

| SV timescale | `#1` 含义 | 内部 fs |
|-------------|----------|---------|
| `` `timescale 1ns/1ps `` | 1 ns | 1,000,000 fs |
| `` `timescale 1ps/1fs `` | 1 ps | 1,000 fs |
| 无 timescale 声明 | 1 fs (裸单位) | 1 fs |

时间轮粒度 `gran` 可从 slang precision 自动推导，或通过 Scheduler 构造函数传入：

```cpp
// 默认 1ps 粒度
Scheduler sched;

// 指定 1ns 粒度 (更粗, 仿真更快)
Scheduler sched(1'000'000);
```

`gran` 越小，L1 覆盖的时间跨度越短：`L1 覆盖 = 4096 × gran`。

| gran | L1 覆盖 | 适用场景 |
|------|--------|---------|
| `1000` (1ps, 默认) | 4 ns | 典型数字电路 |
| `1` (1fs) | 4 ps | 飞秒精度模拟 |
| `1000000` (1ns) | 4 ms | 门级仿真, 快 |

`--timescale` **仅影响 VCD 波形文件的时间单位显示**，不改变内部精度。

---

## 2. C++ API — 手写网表仿真

### 最小示例: 4-bit 加法器

```cpp
#include "netlist/module.h"
#include "kernel/scheduler.h"
#include "prim/prim_arithmetic.h"

using namespace xsim;

int main() {
    // 1. 创建模块
    Module m("adder");
    Node *a = m.create_node("a", 4);
    Node *b = m.create_node("b", 4);
    Node *y = m.create_node("y", 4);

    // 2. 创建原语 (加法)
    auto *add = m.create_prim<PrimAdd>();
    add->set_input(0, a);
    add->set_input(1, b);
    add->set_output(y);

    // 3. 设置激励
    a->value().set_all(0, 0); a->value().val = 5;
    b->value().set_all(0, 0); b->value().val = 3;

    // 4. 运行仿真
    Scheduler sched;
    sched.init_design(m);
    sched.run();

    // 5. 读取结果: 5 + 3 = 8
    printf("result: %llu\n", y->value().word_val(0));  // 8
}
```

编译:
```bash
g++ -std=c++20 -I include adder.cpp -L build -lxsim -o adder
```

### 创建基本电路元件

```cpp
// 逻辑门
auto *gate = m.create_prim<PrimAnd>();     // 按位 AND
auto *gate = m.create_prim<PrimOr>();      // 按位 OR
auto *gate = m.create_prim<PrimXor>();     // 按位 XOR
auto *gate = m.create_prim<PrimNot>();     // 按位 NOT
auto *gate = m.create_prim<PrimBuf>();     // Buffer

// 归约
auto *r = m.create_prim<PrimAndReduce>();  // &a → 1-bit
auto *r = m.create_prim<PrimOrReduce>();   // |a → 1-bit

// 算术
auto *a = m.create_prim<PrimAdd>();        // a + b
auto *a = m.create_prim<PrimSub>();        // a - b

// 比较
auto *c = m.create_prim<PrimEq>();         // a == b → 1-bit
auto *c = m.create_prim<PrimLt>();         // a < b → 1-bit

// 移位
auto *s = m.create_prim<PrimShl>();        // a << amt
auto *s = m.create_prim<PrimAshr>();       // a >>> amt (算术)

// MUX (2:1, cond 1-bit)
auto *mux = m.create_prim<PrimMux>();      // cond ? a : b

// 时序
auto *dff = m.create_prim<PrimDff>(EdgeType::kPosedge);  // posedge DFF
dff->set_clk(clk_node);
dff->set_d(d_node);
dff->set_rst(rst_node);  // optional async reset

// 延迟
dff->use_nba = true;                     // NBA 输出
gate->set_delay(PrimDelay::uniform(1000)); // 1ps 延迟 (1000 fs)
```

### 带 VCD 输出的仿真

```cpp
#include "output/vcd_writer.h"

int main() {
    // ... 创建 Module, Prims, 设置激励 ...

    VcdWriter vcd("wave.vcd", "1ps");
    for (auto &n : m.nodes())
        if (n->name().find("__tmp") == ZString::npos)
            vcd.add_signal(n->name(), n.get());
    vcd.write_header(m.name());

    Scheduler sched;
    sched.set_time_callback([&](Time t) { vcd.dump_time(t); });
    sched.init_design(m);
    vcd.dump_initial();
    vcd.dump_time(0);
    sched.run();
    vcd.close();
}
```

### Memory (二维数组)

```cpp
// 创建 16-word × 8-bit memory
auto *mem = m.create_memory("mem", 8, 16);

// 读: PrimAddressRead
auto *reader = m.create_prim<PrimAddressRead>();
reader->reserve_inputs(mem->depth() + 1);
reader->set_input(0, addr_node);        // addr
for (u32 i = 0; i < mem->depth(); ++i)  // word nodes
    reader->set_input(i + 1, mem->word(i));
reader->set_output(rdata_node);

// 写: PrimAddressWrite
auto *writer = m.create_prim<PrimAddressWrite>();
writer->set_input(0, addr_node);        // addr
writer->set_input(1, wdata_node);       // write data
writer->set_words(mem->words());         // word nodes

// 批量加载
// via $readmemh: elaborator handles this automatically
```

---

## 3. C++ TB — Checkpoint 工作流

### 模式 1: 纯 C++ TB

```cpp
#include "netlist/module.h"
#include "kernel/simulation.h"

using namespace xsim;

int main() {
    // 加载预编译的 DUT
    auto dut = Module::load("alu.xsim");

    // 创建仿真
    Simulation sim(*dut);
    sim.set_signal("a", 5);
    sim.set_signal("b", 3);
    sim.set_signal("op", 0);  // 0=add
    sim.run();

    printf("result: %llu\n", sim.get_signal("y"));  // 8
}
```

### 模式 2: SV DUT + C++ 激励

```bash
# 终端 1: 编译 SV DUT
xsim simulate --save alu.xsim alu.sv
```

```cpp
// C++ 激励程序
auto dut = Module::load("alu.xsim");
Simulation sim(*dut);

// 批量测试向量
struct TestVec { u64 a, b, op, expected; };
TestVec vecs[] = {
    {5, 3, 0, 8},    // add
    {10, 4, 1, 6},   // sub
    {3, 7, 2, 21},   // mul
};

for (auto &v : vecs) {
    Simulation s = sim.fork();  // 深拷贝
    s.set_signal("a", v.a);
    s.set_signal("b", v.b);
    s.set_signal("op", v.op);
    s.run();
    assert(s.get_signal("y") == v.expected);
}
```

### 模式 3: SV DUT + SV TB (分离编译)

```bash
# 一次性: 编译 DUT, 生成 stub
xsim simulate --top alu --save alu.xsim --gen-stub alu_stub.sv alu.sv

# 每次换 TB: 用 stub 编译, load DUT checkpoint
xsim simulate alu_stub.sv tb_arithmetic.sv --load alu.xsim -o arith.vcd
xsim simulate alu_stub.sv tb_random.sv     --load alu.xsim -o random.vcd
```

`alu_stub.sv` 自动生成:
```sv
// Auto-generated stub for module 'alu'
module alu(
    input  [7:0] a,
    input  [7:0] b,
    input  [1:0] op,
    output [7:0] y
);
endmodule
```

TB 中使用:
```sv
module tb;
    logic [7:0] a, b, y;
    logic [1:0] op;
    alu u_alu(.a(a), .b(b), .op(op), .y(y));  // 无 #() override
    initial begin
        a = 5; b = 3; op = 0;
        #1 $display("y=%d", y);  // y=8
    end
endmodule
```

---

## 4. Simulation 包装类

位于 `include/kernel/simulation.h`。

### 构造

```cpp
// 非拥有模式 (外部管理 Module 生命周期)
Module m("top");
Simulation sim(m);

// 拥有模式 (Simulation 管理 Module 生命周期)
auto mod = Module::load("dut.xsim");
Simulation sim(std::move(mod));
```

### 方法

```cpp
class Simulation {
public:
    // 激励注入 (在 run() 前调用)
    void set_signal(const ZString &name, u64 val, u64 valX = 0);
    Node *find_signal(const ZString &name) const;
    void schedule_update(Node *target, const SimValue &val, Time delay);

    // 生命周期
    void run(VcdWriter *vcd = nullptr);  // init_design + delta_cycle
    void reset();                         // 清空调度器, 保留网表
    Simulation fork() const;              // 深拷贝网表 + 新调度器

    // 读取结果 (run() 后)
    u64 get_signal(const ZString &name) const;
    const SimValue &get_value(const ZString &name) const;

    // 访问器
    Module &module();
    Scheduler &scheduler();
    Time current_time() const;
    u64 delta_count() const;
};
```

### fork() 详解

`fork()` 深拷贝整个网表树 (Module::clone())，返回独立的 Simulation:

```cpp
Simulation base(dut);
base.set_signal("rst", 1);
base.run();

// Fork 独立复制, 不共享任何状态
Simulation s1 = base.fork();
s1.set_signal("data", 0xFF);
s1.run();

Simulation s2 = base.fork();
s2.set_signal("data", 0x00);
s2.run();

// s1 和 s2 完全独立, 互不影响
```

`fork()` 的 cost 等同于 `Module::clone()` — O(Nodes+Prims) 深拷贝。

---

## 5. 参考：API 速查

### SimValue (值存储)

```cpp
SimValue v(8);                    // 8-bit, 初始 X
v.set_all(val, valX);             // 全宽度赋值
v.val = 0x42;                     // 直接写 (inline 模式)
u64 w0 = v.word_val(0);           // 读第 0 个 u64 字
v.word_val_ref(1) = 0xFF;        // 写第 1 个 u64 字 (pointer 模式)
bool eq = v.eq(other);            // 全宽度比较
SimBit b = v.bit(3);              // 读第 3 bit (SimBit::k0/k1/kZ/kX)
u32 w = v.width();                // 位宽
usize nw = v.num_words();         // u64 字数
ZString s = v.to_string();        // 调试: "01XZ..."
```

### Module (网表容器)

```cpp
Module m("name");
Node *n = m.create_node("sig", width, NodeType::kWire, VarType::kLogic);
Node *found = m.find_node("sig");
auto *prim = m.create_prim<PrimAnd>();  // 创建原语
Memory *mem = m.create_memory("mem", word_width, depth);
m.add_port("clk", clk_node, PortDir::kInput);
m.add_submodule(std::move(sub));
m.optimize();                           // 常数折叠 + Buf 消除
auto cloned = m.clone();                // 深拷贝
m.save("path.xsim");                    // checkpoint
auto loaded = Module::load("path.xsim"); // 加载 checkpoint
```

### Scheduler (仿真内核)

```cpp
Scheduler sched;
sched.init_design(top_module);          // 初始化 + 初始求值
sched.schedule_update(node, val, msb, lsb, delay); // 注入事件
sched.set_time_callback([](Time t) { ... });       // VCD 回调
sched.add_monitor(format, args);                  // $monitor
sched.run();                                       // 主循环
sched.reset();                                     // 清空状态 (重用)
Time t = sched.current_time();
u64 dc = sched.delta_count();
```

### VcdWriter (波形)

```cpp
VcdWriter vcd("wave.vcd", "1ps");
vcd.add_signal("top.clk", clk_node);
vcd.add_signal("top.data", data_node);
vcd.write_header("top");
vcd.dump_initial();
vcd.dump_time(t);
vcd.close();
```

### 原语分类速查

| 类别 | 类名 | 输入 |
|------|------|------|
| 逻辑 | `PrimAnd/Or/Xor` | 2 |
| 逻辑 | `PrimNot/Buf` | 1 |
| 归约 | `PrimAndReduce/OrReduce/XorReduce` | 1→1bit |
| 算术 | `PrimAdd/Sub/Mul/Div/Mod` | 2 |
| 比较 | `PrimEq/Neq/Lt/Gt/Lte/Gte` | 2→1bit |
| Case比较 | `PrimCaseEq/CaseNeq` | 2→1bit |
| 移位 | `PrimShl/Shr/Ashr` | 2 |
| 选择 | `PrimMux` | 3 (cond,a,b) |
| 时序 | `PrimDff` | 2-3 (clk,d[,rst]) |
| 时序 | `PrimLatch` | 2 (en,d) |
| 转换 | `PrimRealtobits/Bitstoreal/...` | 1 |
| Memory | `PrimAddressRead` | N+1 (addr + words) |
| Memory | `PrimAddressWrite` | 2 (addr,wdata) + words |
| 位操作 | `PrimBitWrite` | 2 (base,new_val) + range |
| 系统 | `PrimDisplay/Time/Random` | 可变 |
| 文件 | `PrimFopen/Fdisplay/Fclose` | 可变 |
