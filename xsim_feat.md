# xsim 项目实现状态调查

> 日期: 2026-07-20 | 方法: 全量代码审查 + 测试运行

---

## 1. 值系统 (value/)

### SimValue — 24B 内联/指针双模式

```
struct SimValue { u64 val; u64 valX; u32 width_; };
// width_ ≤ 64 → val/valX 内联
// width_ > 64  → val/valX 为堆指针
// 4 值编码: 00=0, 01=1, 10=Z, 11=X
```

| 操作 | 状态 | 文件 |
|------|------|------|
| 构造 (默认/内联/指针) | ✅ | `include/value/value.h` + `.inl` |
| 复制/移动 | ✅ | 同上 |
| `eq()` 相等比较 | ✅ | 同上 |
| `set_all(val, valX)` 全设置 | ✅ | 同上 |
| `write_word(i, v, vx)` | ✅ | 同上 |
| `bit(i)` 单 bit 读取 | ✅ | 同上 |
| `word_val(i)` / `word_valX(i)` | ✅ | 同上 |
| `to_string()` | ✅ | 同上 |

### logic 运算层

| 类别 | 函数 | 状态 |
|------|------|------|
| 结构化 | `bit_select`, `concat` | ✅ |
| 按位逻辑 | `bitwise_and/or/xor/not/nand/nor/xnor` | ✅ |
| 归约 | `and_reduce/or_reduce/xor_reduce` | ✅ |
| 比较 (4 值) | `eq/neq/lt/gt/lte/gte` | ✅ |
| 移位 | `shl/shr/ashr` | ✅ |
| 选择 | `select(cond, a, b)` | ✅ |
| 算术 | `add/sub/mul/div/mod` | ✅ |

**边界情况:** width=0/1/64/65, 跨字, X 传播均覆盖 ✅

---

## 2. 网表 (netlist/)

| 类 | 状态 | 说明 |
|----|------|------|
| `Node` | ✅ | SimValue + VarType + NodeType + drivers/fanouts |
| `Module` | ✅ | 工厂方法 create_node/create_prim, 端口映射, 子模块管理 |
| `Memory` | ✅ | 每 word 为独立 Node, 与 Module 关联 |
| `VarType` | ✅ | kLogic/kLogicSigned/kReal/kShortReal |

---

## 3. 原语 (prim/) — 29 个, 全实现

### 组合逻辑 (11)

| 原语 | 头文件 | 实现 | 说明 |
|------|--------|------|------|
| `PrimAnd` | prim_logic.h | ✅ | N 输入按位 AND |
| `PrimOr` | prim_logic.h | ✅ | N 输入按位 OR |
| `PrimXor` | prim_logic.h | ✅ | N 输入按位 XOR |
| `PrimNot` | prim_logic.h | ✅ | 单输入按位 NOT |
| `PrimNand` | prim_logic.h | ✅ | N 输入按位 NAND |
| `PrimNor` | prim_logic.h | ✅ | N 输入按位 NOR |
| `PrimXnor` | prim_logic.h | ✅ | N 输入按位 XNOR |
| `PrimBuf` | prim_logic.h | ✅ | 单输入缓冲 (直通) |
| `PrimAndReduce` | prim_logic.h | ✅ | 归约 AND (&) |
| `PrimOrReduce` | prim_logic.h | ✅ | 归约 OR (\|) |
| `PrimXorReduce` | prim_logic.h | ✅ | 归约 XOR (^) |

### 选择 (1)

| 原语 | 状态 | 说明 |
|------|------|------|
| `PrimMux` | ✅ | 2:1 MUX (cond, a, b) |

### 算术 (5)

| 原语 | 状态 | 说明 |
|------|------|------|
| `PrimAdd` | ✅ | VarType 感知 (real/signed/logic) |
| `PrimSub` | ✅ | 同上 |
| `PrimMul` | ✅ | 同上 |
| `PrimDiv` | ✅ | 限制: output ≤ 64 bit |
| `PrimMod` | ✅ | 限制: output ≤ 64 bit |

### 比较 (6)

| 原语 | 状态 | 说明 |
|------|------|------|
| `PrimEq/PrimNeq` | ✅ | 含 X 传播 |
| `PrimLt/PrimGt` | ✅ | 有符号扩展 |
| `PrimLte/PrimGte` | ✅ | 有符号扩展 |

### 移位 (3)

| 原语 | 状态 | 说明 |
|------|------|------|
| `PrimShl/PrimShr` | ✅ | 逻辑移位, inputs_[1] 为移位量 |
| `PrimAshr` | ✅ | 算术右移 |

### 时序 (2)

| 原语 | 状态 | 说明 |
|------|------|------|
| `PrimDff` | ✅ | posedge/negedge + 异步复位 (rst_n/rst), NBA |
| `PrimLatch` | ✅ | 电平敏感锁存 |

### 转换 (4)

| 原语 | 状态 | 说明 |
|------|------|------|
| `PrimRealtobits` | ✅ | real → 64-bit 位模式 |
| `PrimBitstoreal` | ✅ | 64-bit → real |
| `PrimShortrealtobits` | ✅ | shortreal → 32-bit |
| `PrimBitstoshortreal` | ✅ | 32-bit → shortreal |

### Memory + BitWrite (3)

| 原语 | 状态 | 说明 |
|------|------|------|
| `PrimAddressMux` | ✅ | O(1) 地址解码读取 |
| `PrimAddrWrite` | ✅ | 每 word 地址比较写入 |
| `PrimBitWrite` | ✅ | 原位替换 bits[msb:lsb] |

### 基础设施

| 类 | 状态 | 说明 |
|----|------|------|
| `PrimBase` | ✅ | eval(now), set_input/output, use_nba, delay 成员 |
| `PrimDelay` | ✅ | uniform/inertial/transport 结构已定义, **但调度器未使用** |

---

## 4. 内核 (kernel/)

### TimingWheel — 三级分层时间轮

```
L1: 4096 slot × 1    → 0..4095        (门延迟/时钟, O(1) 插入+提取)
L2: 1024 slot × 4K   → 4096..~4M      (中长延迟)
L3: 1024 slot × 4M   → ~4M..~4G       (极长延迟)
溢出: ZTreeMap<Time, ZVector<Event>>   (兜底)
```

| 操作 | 复杂度 | 实现 |
|------|--------|------|
| `schedule(Event, Time)` | O(1) | 位移+掩码 + delta 判级 |
| `next_batch(Time&)` | O(1) 摊还 | bitset (`__builtin_ctzll`) 跳空 + cascade |
| `empty()` | O(1) | 计数器快速判空 |
| `next_time()` | O(1) | L1 精确 / overflow 精确 / 其他近似 |
| `cascade_l2(l2_idx)` | O(N_slot) | epoch 过滤防碰撞 |
| `cascade_l3(l3_idx)` | O(N_slot) | epoch 过滤 |

### StratifiedQueue — IEEE 1364 分层队列

| 层 | 状态 | 说明 |
|----|------|------|
| Active | ✅ | `push_active` / `drain_active` |
| Inactive | ✅ | `push_inactive` / `promote_inactive` |
| NBA | ✅ | `push_nba` / `promote_nba` |
| Monitor | ⚠️ 未实现 | 注释说明 "作为回调处理", 无独立队列 |

### Scheduler — 主循环

| 功能 | 状态 | 说明 |
|------|------|------|
| `delta_cycle()` | ✅ | Active → Inactive → NBA 升迁 |
| `run()` | ✅ | 主循环: 取下一批 → delta cycles → 时间回调 |
| `init_design()` | ✅ | 递归求值所有原语 + 处理 initial events |
| `schedule_eval()` | ✅ | delay=0 → active, delay>0 → timing wheel |
| `schedule_update()` | ✅ | 同上 |
| `schedule_finish()` | ✅ | 同上 |
| `process_event(kEval)` | ✅ | 求值 → 检测变化 → fanout (或 NBA) |
| `process_event(kUpdate)` | ✅ | 更新值 → 检测变化 → fanout |
| `process_event(kFinish)` | ✅ | 设置 finished_ 标志 |
| **惯性延迟** | ❌ | PrimBase 有 delay 成员但 `eval()` 直接写输出, 不经过延迟调度 |
| **NBA 恢复旧值** | ✅ | `use_nba` → push_nba + 恢复旧值 |

---

## 5. 前端 (frontend/)

### Compiler

| 功能 | 状态 |
|------|------|
| slang SyntaxTree 加载 | ✅ |
| Compilation 构建 | ✅ |
| 顶层模块遍历 | ✅ |

### Elaborator — 语句处理

`walk_statement()` 中 switch 覆盖:

| StatementKind | 状态 | 说明 |
|---------------|------|------|
| `Block` | ✅ | 递归遍历 body |
| `List` | ✅ | 遍历 list |
| `ExpressionStatement` | ✅ | 构建表达式 (含赋值) |
| `Timed` | ⚠️ 仅 initial | `#N` 延迟在 initial 中处理, always_comb/ff 中穿透 |
| `Conditional` (if/else) | ✅ | collect_assigns + PrimMux |
| `ForLoop` | ⚠️ 部分 | 静态展开 (start/stop/step 常量), 限制: step=`i++`/`++i` |
| `Case` | ✅ | PrimEq + PrimMux 链 (含 default) |
| `WhileLoop` | ❌ | 未实现 |
| `RepeatLoop` | ❌ | 未实现 |
| `ForeverLoop` | ❌ | 未实现 |
| `DoWhile` | ❌ | 未实现 |
| `Foreach` | ❌ | 未实现 |
| `Return` | ❌ | function 不支持 |
| `Break/Continue` | ❌ | 未实现 |
| `Disable` | ❌ | 命名块禁用 |
| `Wait` | ❌ | 电平等待 |
| `Fork` | ❌ | 并行块 |

### Elaborator — 表达式处理

`build_expression()` 中 switch 覆盖:

| ExpressionKind | 状态 | 说明 |
|----------------|------|------|
| `NamedValue` | ✅ | 符号引用 → find_or_create_node |
| `BinaryOp` | ✅ | 全 16 种 BinaryOperator → 对应 Prim |
| `UnaryOp` | ✅ | 7 种 (Not/And/Or/Xor/Plus/Minus/LogicNot) |
| `Assignment` | ✅ | LHS bit/range select 检测 → PrimBitWrite; 否则 Buf |
| `Call` | ⚠️ 部分 | $finish/$display/$readmemh 识别; $monitor/$time/$random 未实现 |
| `StringLiteral` | ⚠️ 穿透 | 创建 temp node, 不求值 |
| `RealLiteral` | ⚠️ 穿透 | 同上 |
| `Conversion` | ✅ | 穿透到 operand |
| `IntegerLiteral` | ✅ | 提取 SVInt → node value |
| `ConditionalOp` | ✅ | `?:` → PrimMux |
| `Concatenation` | ✅ | compile-time 求值 |
| `Replication` | ✅ | compile-time 求值 (常量 count) |
| `RangeSelect` | ⚠️ 常量 | `a[msb:lsb]` 仅常量索引 |
| `ElementSelect` | ⚠️ 常量 | `a[idx]` 仅常量索引 |
| `MinTypMax` | ❌ | 未实现 |
| `NewArray/NewClass` | ❌ | 未实现 |

### Elaborator — 过程块处理

| ProceduralBlockKind | 状态 | 说明 |
|---------------------|------|------|
| `AlwaysComb` | ✅ | 直接 walk_statement |
| `AlwaysFF` | ✅ | 时序提取 (事件列表) → DFF |
| `Initial` | ✅ | #N 延迟记录 / 无延迟直接展开 |

### Elaborator — 结构

| 功能 | 状态 | 说明 |
|------|------|------|
| 端口映射 (PortSymbol) | ✅ | direction 感知, Buf 方向正确 |
| 子模块实例化 | ✅ | 递归 elaborate_body |
| GenerateBlock (if-generate) | ✅ | 递归 elaborate_scope |
| GenerateBlockArray (for-generate) | ✅ | 遍历 entries |
| 门原语实例化 | ✅ | and/nand/or/nor/xor/xnor/not/buf |
| 连续赋值 (assign) | ✅ | Buf 驱动 |
| Memory 自动检测 | ❌ | Memory 类存在, 但不从 unpacked array 自动创建 |
| interface/modport | ❌ | 未实现 |
| parameter 传递 | ❌ | 未实现 |

### Elaborator — 系统函数

| 函数 | 状态 | 说明 |
|------|------|------|
| `$finish` / `$stop` | ✅ | 设置模块 finish 标志 |
| `$display` / `$write` | ⚠️ 识别 | 构建参数表达式但不进行格式化输出 |
| `$readmemh` / `$readmemb` | ✅ | 从 hex 文件加载 Memory |
| `$realtobits` 等 | ✅ | 专用 Prim |
| `$monitor` | ❌ | 未实现 |
| `$time` | ❌ | 未实现 |
| `$random` | ❌ | 未实现 |
| `$strobe` | ❌ | 未实现 |
| `$dumpvars/$dumpon/$dumpoff` | ❌ | VCD API 存在但未与 $dump* 集成 |

---

## 6. VCD 输出 (output/)

| 功能 | 状态 | 说明 |
|------|------|------|
| 头部 (`$date/$version/$timescale`) | ✅ | |
| 层次声明 (`$scope/$upscope`) | ✅ | |
| 信号声明 (`$var wire`) | ✅ | |
| `$dumpvars` 初始值 | ✅ | |
| 值变化转储 (`#time`) | ✅ | 4 值支持 (0/1/X/Z) |
| 符号自动分配 | ✅ | ASCII 33+ |
| Time-0 中间值 | ❌ | delta cycle 中间值缺失 (Bug B3) |

---

## 7. 测试覆盖

### 单元测试 (280 pass, 0 fail)

| 文件 | 用例 | 覆盖 |
|------|------|------|
| `test_value.cpp` | 41 | 构造/复制/移动/eq/set_all/write_word/bit_select/concat/边界 |
| `test_logic.cpp` | 165 | 4 值真值表/多 bit/归约/比较/移位/MUX/算术/X 传播 |
| `test_netlist.cpp` | 36 | Node/Module/Prim/DFF/扇出/Latch |
| `test_scheduler.cpp` | 38 | TimingWheel/StratifiedQueue/门链/延迟/DFF/multi-delta/分层顺序 |

### 回归测试 (21 个 SV 文件)

| 状态 | 数量 | 详情 |
|------|------|------|
| ✅ Pass | 17 | always_comb, and_gate, and_gate_tb, bitselect_lhs, case_if, comprehensive, counter, dff_direct, dff_test, for_step_test, for_test, generate_step, generate_test, hierarchy, mux_direct, simple_types, tb_display, timed_test |
| ⏱️ Timeout | 1 | `for_loop.sv` — slang hang (非 i++ 步长) |
| ❌ Compile Error | 3 | `case_if_tb.sv`, `dff_tb.sv`, `sub_dff_simple.sv` — 子模块端口 slang 解析错误 |

---

## 8. 各层实现百分比

```
value/      ████████████████████ 100%
netlist/    ████████████████████ 100%
prim/       ████████████████████ 100%  (29/29)
kernel/     ████████████████████ 100%  (含三级时间轮)
output/     ███████████████████░  90%  (缺 Time-0 中间值)
frontend/   ████████████████░░░░  85%
  - 表达式   ███████████████████░  95%
  - 语句     ███████████████░░░░░  75%
  - 系统函数 ██████████░░░░░░░░░░  50%
  - 结构     ██████████████░░░░░░  70%
```

---

## 9. 关键限制与已知问题

1. **惯性延迟未实现:** PrimDelay 结构已定义, PrimBase 有 `delay_` 成员, 但 `eval()` 直接写输出 — 延迟路径未接入调度器
2. **动态索引仅常量:** `a[i]` / `a[msb:lsb]` 中索引必须是 IntegerLiteral, 变量索引 ❌
3. **Memory 未自动检测:** PrimAddressMux/PrimAddrWrite 已就绪, 但 Elaborator 不会从 unpacked array 自动创建 Memory
4. **$display 不格式化:** 识别但不输出, 参数的运行时值不可见
5. **for 循环 slang 限制:** step 必须为 `i++`/`++i`, `i=i+1`/`i+=1` 导致 slang hang (slang bug)
6. **while/repeat/forever/fork/disable 全未实现**
7. **parameter/interface 未支持**
8. **VCD Time-0 中间值缺失** (Bug B3)
