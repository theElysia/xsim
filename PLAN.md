# xsim 实现计划

## 测试

```
单元: 302 passed, 0 failed
  test_value           41  SimValue 存储层
  test_logic_4        165  4 值真值表穷举
  test_logic_2         73  2 值逻辑 (XSIM_VALUE_2)
  test_netlist         36  Node/Module/Prim
  test_scheduler       39  调度器 + 三级时间轮
  test_checkpoint       9  网表 dump/load 往返
  test_clone            9  Module::clone() + Simulation
  test_stub_checkpoint  3  Stub + Checkpoint 分离编译

回归: 32 passed, 0 failed ✓
CTest: 39 tests (4-value) / 33 tests (2-value)
```

## 架构总览

```
SV 文件 → Compiler(slang) → Elaborator → Module(Node+Prim) → Scheduler → VCD
          ─────────────── 前端 ───────────  ────────── 内核 ──────────
```

| 层 | 状态 | 说明 |
|------|------|------|
| value/ | ✅ | SimValue 24B/16B, 4 值/2 值逻辑运算 |
| netlist/ | ✅ | Node + Module + Memory + Interface, 端口映射 |
| prim/ | ✅ | 43 原语, 含逻辑/算术/比较/移位/MUX/时序/转换/Memory/系统 |
| kernel/ | ✅ | 三级时间轮 + StratifiedQueue(Active/Inactive/NBA) + delta cycle |
| frontend/ | ✅ | Compiler + Elaborator, SV 子集 |
| output/ | ✅ | VCD + SDF + Checkpoint |

## 已完成阶段

| Phase | 内容 |
|-------|------|
| 0 | 基础设施: SimValue, adapt.h, logger.h |
| 1 | 原语 + 调度: 43 prim, IEEE 1364 分层队列, 三级时间轮, delta cycle |
| 2 | 前端基础: Compiler(slang), Elaborator, assign, 门级, 表达式, 子模块, generate |
| 3 | 过程块: always_comb/ff, initial, if/else, case/casez/casex, for, NBA, Memory |
| 4 | SV 核心: 惯性延迟, $display/$monitor/$strobe/$time/$random, 动态索引, $dumpvars, repeat |
| 5 | 网表优化: 常数折叠, Buf 消除, 死节点清理 |
| 6 | 高级特性: specify, SDF, interface(基础), parameter 传递 |
| 7 | 收尾: 2 值模式, timescale 转换, WHEEL_GRAN 可配 |
| 8.1 | Checkpoint: dump/load 二进制网表, PrimType 枚举, serialize_extra |
| 8.2 | 多 TB: Module::clone(), Scheduler::reset(), Simulation 包装类 |
| 8.3 | 分离编译: --save/--load/--gen-stub, Elaborator loaded module |

## Bug 修复

| # | 描述 |
|---|------|
| B1 | 子模块 DFF 不触发 (port Buf 方向) |
| B2 | width mismatch 断言 |
| B3 | VCD Time-0 中间值缺失 |
| B5 | `compare_eq` 不同位宽 crash — 零扩展 |
| B6 | `bitwise_or/xor/not` Z→X 传播错误 |
| B7 | DFF active-low reset 位宽 mask 缺失 |
| B8 | DFF 捕获值位宽不匹配 — `trunc_to_width()` |
| B9 | `always @(posedge clk or negedge rst_n)` 不支持 |
| B10 | slang timescale 未使用 — `to_fs()` 转换 |
| B11 | WHEEL_GRAN 硬编码 — 构造函数参数 |
| B12 | `always @(posedge clk)` 中的 `$finish` 被忽略 — DFF 触发器机制 |
| B13 | `always @(posedge clk)` 中的 `$display` time-0 求值 — DFF 门控触发器 |
| B14 | for-loop `i = i + 1` 模式 step=0 死循环 — `extract_int` 支持 BinaryOp |
| B15 | wire 声明初始化 `wire x = expr;` 被忽略 — `build_signals` 处理 `getInitializer` |
| B16 | `a[7:0]` 编译期 `bit_select` 读取 X — 改用运行时 `PrimShr` |
| B17 | `{a, b}` 编译期 `concat` 读取 X — 改用运行时 `PrimBitWrite` 链 |
| B18 | `&a`/`\|a`/`^a` 始终返回 X — `reduce_result` 未清除 `valX` |
| B19 | 常数折叠错误删除有 `initial_events` 的 Prim — 增加 `init_targets` 检查 |
| B20 | edge-triggered `case` 无 DFF 创建 — 新增 DFF + MUX 链 |
| B21 | `&&`/`||` 逻辑运算符不支持 — 新增 OrReduce+And/Or 组合 |
| B22 | `~&`/`~|`/`~^` 归约 NAND/NOR/XNOR 不支持 — 新增专用 PrimNandReduce/NorReduce/XnorReduce |
| B23 | initial 块 `#N` 不走 timescale — 改用 `to_fs()` |
| B24 | `&&`/`\|\|`/`!`/`-a` 用组合 Prim (多余事件传播) — 4 个专用 Prim |

### 1. 组件综合测试 (`bench/bench_components.sv`)

- 8 个不同步长计数器 + 组合逻辑链（加/XOR/AND 各 7 级）
- MUX 树、比较器、移位器、乘法器
- case/nested if-else/ternary
- 归约、拼接、位选
- 可配周期数（sed 替换 `CYCLES_GOES_HERE`）

**性能结果:**

| Cycles | iverilog sim | xsim sim | xsim/iv | xsim delta |
|--------|:---:|:---:|:---:|:---:|
| 50k | 442ms | 531ms | 1.20x | 506,275 |
| 200k | 1,760ms | 2,073ms | 1.18x | 2,025,025 |

xsim 编译速度远快于 iverilog（0.4ms vs 20ms），仿真慢 ~15-20%。

### 2. RISC-V CPU (`bench/picorv32/`)

| 项目 | 内容 |
|------|------|
| 来源 | YosysHQ/picorv32, 单文件 3049 行 Verilog, 8 模块 |
| 状态 | ✅ 编译通过; ⚠️ 仿真运行但 memory 写入路径有 bug (edge-triggered dynamic memory write) |
| 新增支持 | `&&`/`||` 逻辑运算符, `~&`/`~|`/`~^` 归约 NAND/NOR/XNOR |
| TB | `tb_simple.sv` — 6 条指令循环, iverilog 验证通过 |

### 3. 后续候选

| Benchmark | 说明 |
|-----------|------|
| DarkRISCV | 3 级流水线 RV32I, 更小 |
| SERV | 位串行最小 RISC-V, 极端测试 |
| 手工门级网表 | 纯 Prim 搭建, 测调度器上限 |

## 性能优化

**现状:** 200k 周期 2,025,025 delta cycle，比 iverilog 慢 18%。每周期 ~10 delta cycle。

**可疑瓶颈 (按影响从高到低):**

| # | 方向 | 预期收益 | 说明 |
|---|------|:---:|------|
| O1 | `process_event` 内 Event/Fanout 分配 | ⭐⭐⭐ | 每 delta 数千 kEval，每次 schedule_eval 创建 Event |
| O2 | `PrimBase::eval()` 临时 SimValue | ⭐⭐ | compute_output 返回新 SimValue，宽信号堆分配 |
| O3 | `StratifiedQueue` 容器 | ⭐⭐ | active/inactive/nba 用 ZVector，drain 时复制 |
| O4 | Buf 传播链 | ⭐⭐ | Buf 消除后仍有大量组合链逐级传播 |
| O5 | `SimValue::eq()` 逐字比较 | ⭐ | 内联模式每次完整 u64 比较 |
| O6 | TimingWheel overflow map | ⭐ | 延时 > L1 范围时 O(logN) |

**思路：**
- O1: 用对象池复用 Event；fanout 用 intrusive list 避免 vector 分配
- O2: compute_output 写回 output node 避免临时 SimValue 返回
- O3: 用环形 buffer 或静态数组代替 ZVector
- O4: 编译期合并连续 Buf 链为单步
- O5: 用 XOR 快速判断变化 (u64 diff = val^other.val; if(diff) changed)

## 待实现

| 优先级 | 功能 | 说明 |
|--------|------|------|
| ⭐⭐ | 多驱动决议 | tri/wand/wor (6.3b) |
| ⭐ | `while` 循环 | 需运行时求值 |
| ⭐ | $setup/$hold | timing checks |

## 不实现

| 功能 | 原因 |
|------|------|
| fork/join | 需多线程架构, RTL 中不用 |
| disable | 需命名块栈 |
| wait | 需运行时条件求值 |
| bit/enum/struct/union | 数据类型工作量过大 |
| interface 精化 | 基础已够用 |
| DPI | 需 FFI 支持 |

## 构建 & 测试

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug -DXSIM_BUILD_TESTS=ON -DXSIM_BUILD_FRONTEND=ON
cmake --build build -j$(nproc)
cd build && ctest -j$(nproc)
```
