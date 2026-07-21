# xsim — 事件驱动 SystemVerilog 仿真器

C++20 事件驱动数字电路仿真器。slang SystemVerilog 前端，IEEE 1364 分层事件队列，三级时序轮，VCD 波形输出。可选 2 值/4 值模式，支持 checkpoint 持久化和 C++ TB API。

## 构建

```bash
git submodule update --init

# 4-value mode (default, 0/1/X/Z)
cmake -B build -DCMAKE_BUILD_TYPE=Release -DXSIM_BUILD_FRONTEND=ON

# 2-value mode (0/1 only, 16B SimValue, faster)
cmake -B build -DCMAKE_BUILD_TYPE=Release -DXSIM_BUILD_FRONTEND=ON -DXSIM_VALUE_2=ON

cmake --build build -j$(nproc)
```

**依赖:** CMake 3.20+, GCC 11+ / Clang 14+, slang (submodule)

**可执行文件:** `build/bin/xsim`

## 快速开始

```bash
# 基本仿真
./build/bin/xsim design.sv tb.sv

# 指定 top + VCD
./build/bin/xsim -t my_tb design.sv tb.sv -o wave.vcd

# 查看波形
gtkwave wave.vcd
```

### 分离编译 (DUT + TB)

```bash
# 一次性: 编译 DUT → checkpoint + stub
./build/bin/xsim --save alu.xsim --gen-stub alu_stub.sv alu.sv

# 每次换 TB: stub + load checkpoint
./build/bin/xsim alu_stub.sv tb_arith.sv --load alu.xsim -o arith.vcd
./build/bin/xsim alu_stub.sv tb_random.sv --load alu.xsim -o random.vcd
```

## 模式

| 模式 | cmake 选项 | SimValue | 值系统 | 单元测试 | SV 回归 |
|------|-----------|----------|--------|---------|---------|
| 4-value (default) | — | 24B | 0/1/X/Z, IEEE 1364 X 传播 | 7 | 32 |
| 2-value | `-DXSIM_VALUE_2=ON` | 16B | 0/1, valX 编译期消除 | 1 | 32 |

## 架构

```
SV 文件 → Compiler(slang) → Elaborator → Module(Node+Prim) → Scheduler → VCD
          ─────────────── 前端 ───────────  ────────── 内核 ──────────
```

| 层 | 文件 | 职责 |
|----|------|------|
| **value/** | `SimValue` 24B/16B, 4 值运算, 算术/移位/比较 | 值存储 + 运算 |
| **netlist/** | `Node`, `Module`, `Memory`, `Interface` | 网表结构 |
| **prim/** | 43 原语 (logic/arithmetic/compare/shift/mux/sequential/convert/memory+system) | 功能单元 |
| **kernel/** | `TimingWheel` (三级 4096/1024/1024), `StratifiedQueue`, `Scheduler` | 事件调度 |
| **frontend/** | `Compiler` + `Elaborator` (slang → xsim) | SV 编译 |
| **output/** | `VcdWriter`, `SdfReader`, `NetlistDump` | 波形 + 反标 + checkpoint |

**SimValue:** `{u64 val; u64 valX; u32 width_}` — `width_≤64` 内联, `>64` 指针模式。4 值编码: `00=0, 01=1, 10=Z, 11=X`。

**调度器:** IEEE 1364 分层队列 (Active→Inactive→NBA), delta cycle。三级时间轮: L1 4ns, L2 4μs, L3 4ms, overflow map 兜底。

## CLI 选项

| 选项 | 说明 | 默认 |
|------|------|------|
| `-t, --top <name>` | Top module | 最后一个模块 |
| `-o, --output <path>` | VCD 输出 | `wave.vcd` |
| `--timescale <scale>` | VCD timescale (仅波形显示, 非仿真精度) | `1ps` |
| `--sdf <path>` | SDF 反标 | — |
| `--save <path>` | 保存 checkpoint | — |
| `--gen-stub <path>` | 生成 SV stub | — |
| `--load <path>` | 加载 checkpoint 模块 (可多次) | — |

## C++ API: 最小示例

```cpp
#include "netlist/module.h"
#include "kernel/scheduler.h"
#include "prim/prim_arithmetic.h"

using namespace xsim;

Module m("adder");
Node *a = m.create_node("a", 4);
Node *b = m.create_node("b", 4);
Node *y = m.create_node("y", 4);

auto *add = m.create_prim<PrimAdd>();
add->set_input(0, a); add->set_input(1, b); add->set_output(y);

a->value().set_all(0, 0); a->value().val = 5;
b->value().set_all(0, 0); b->value().val = 3;

Scheduler sched;
sched.init_design(m);
sched.run();
// y = 8
```

## C++ API: Checkpoint + TB

```cpp
#include "netlist/module.h"
#include "kernel/simulation.h"

auto dut = Module::load("alu.xsim");
Simulation sim(*dut);
sim.set_signal("a", 5);
sim.set_signal("b", 3);
sim.run();
u64 result = sim.get_signal("y");  // 8

// Batch: fork independent simulations
for (auto &vec : test_vectors) {
    Simulation s = sim.fork();
    s.set_signal("a", vec.a);
    s.set_signal("b", vec.b);
    s.run();
    assert(s.get_signal("y") == vec.expected);
}
```

## 测试

```bash
cmake -B build -DXSIM_BUILD_TESTS=ON -DXSIM_BUILD_FRONTEND=ON
cmake --build build -j$(nproc)
cd build && ctest -j$(nproc)

# 4-value: 39 tests (7 unit + 32 SV regress)
# 2-value: 33 tests (1 unit + 32 SV regress)
```

| 单元测试 | 断言数 | 内容 |
|---------|--------|------|
| `test_value` | 41 | SimValue 存储层 |
| `test_logic_4` | 165 | 4 值真值表穷举 |
| `test_logic_2` | 73 | 2 值逻辑 (XSIM_VALUE_2) |
| `test_netlist` | 36 | Node/Module/Prim |
| `test_scheduler` | 39 | 调度器 + 时间轮 |
| `test_checkpoint` | 9 | 网表 dump/load 往返 |
| `test_clone` | 9 | Module::clone() + Simulation |
| `test_stub_checkpoint` | 3 | Stub + Checkpoint 分离编译 |

## 文档

| 文件 | 内容 |
|------|------|
| [MANUAL.md](MANUAL.md) | CLI 用法, C++ TB 编写, API 速查 |
| [FEATURES.md](FEATURES.md) | SV 特性支持详细清单 |
| [PLAN.md](PLAN.md) | 实现计划与架构记录 |

## 参考

- **slang** ([sv-lang.com](https://sv-lang.com)) — SystemVerilog 前端
- **iverilog** (v12.0) — 交叉验证
- **verilator** (v5.045) — API 设计参考
