# xsim 知识库

开发过程中积累的经验、模式、踩坑记录。

> **规范：** 每条记录包含「问题 / 原因 / 解决方案 / 日期」。按类别分组。

---

## 设计讨论：SimValue 存储方案选型

- **日期：** 2026-07-19
- **讨论范围：** 4 值信号，任意位宽，如何存储既高效又灵活

### 候选方案

| 方案 | 描述 |
|------|------|
| A (AOS) | `ZVector<struct {u64 val; u64 valX;}>` — val/valX 交织 |
| B (SOA) | `struct { ZVector<u64> val; ZVector<u64> valX; }` — 两份独立向量 |
| C (packed) | `ZVector<u64>` — 双位编码交织在同一 u64 内 |
| D (混合) | 内联 vector 或内联固定数组 + 堆扩展 |
| D₂ (选定) | 内联 u64×2 + 裸指针扩展，无虚函数，无 vector |

### 关键洞察

1. **窄信号（≤64 位）占 95%+**：控制信号 1bit，数据总线 32/64bit。内联路径覆盖绝大部分操作。
2. **事件驱动是稀疏更新**：瓶颈不在 SIMD 吞吐，在于单信号读取和变化比较的延迟。
3. **延迟在驱动层，不在存储层**：不同 bit 不同延迟通过 Event 的 bit_mask 实现，SimValue 只管存储。
4. **多态不可取**：虚函数表开销（每信号 +8B vtable ptr + 间接跳转）在百万级信号规模下不可接受。

### 最终方案：内联/指针双模式（24B）

D₂ 的改良版 —— 将 `val_lo`/`ext_val` 合并为 `val`，以 `width_ > 64` 为判别：

```cpp
struct SimValue {
    u64 val   = 0;  // ≤64: 值; >64: 指针指向堆数组
    u64 valX  = 0;  // ≤64: 值; >64: 指针指向堆数组
    u32 width_ = 0; // >64 = 指针模式
};
static_assert(sizeof(SimValue) == 24);
// 布局: 8+8+4+4(pad) = 24B
```

**相比 D₂ 的改进:**
- 40B → 24B（40% 缩小），百万信号从 40MB → 24MB
- `val`/`valX` 兼作值和指针，消除 4 个独立成员（`val_lo`, `valX_lo`, `ext_val`, `ext_valX`）
- `width_ > 64` 即判别，无需单独 `ext_words_`
- 指针模式下 `arr[0]` 即低 64 位，`word_val(i)` 不再需要 `i==0` 特殊分支
- `width_` 用 `u32`，与尾部 padding 对齐后零空间增长

**组织方式:** 全内联 `.h` + `.inl`，无 `.cpp`。SimValue 是热路径核心，每个方法调用都应允许编译器直接内联。

**2 值模式推迟:** 2 值模式下 `valX` 字段和 `valX` 堆数组应完全消除（而非仅置 0），但这需要逻辑运算层也同步做双版本——纯置 0 无性能收益。此优化放到项目末期 (`#ifdef XSIM_VALUE_2`→全链路去 valX)。

## slang 集成经验

- **日期：** 2026-07-19

### API 要点

```
Compilation                   入口: addSyntaxTree() → getRoot()
RootSymbol                    Scope, 顶层 instances
InstanceBodySymbol            Scope, members() 迭代 + getPortList()
PortSymbol                    direction + internalSymbol
NetSymbol / VariableSymbol    信号声明 → 类型映射
ContinuousAssignSymbol        getAssignment() → AssignmentExpression
PrimitiveInstanceSymbol       getPortConnections(), primitiveType.name
ProceduralBlockSymbol         procedureKind: always/initial/always_comb/always_ff
BinaryExpression              BinaryOperator op, left(), right()
Type                          方法: isFloating(), isSigned(), getBitWidth()
```

### 踩坑记录

1. **`SyntaxTree::fromText` 重载歧义** — ZString(std::string) 可隐式转 `std::string_view` 和 `slang::Bag`，导致 3 参数和 4 参数版本冲突。解决: 传入空 `slang::Bag()` 显式选择 4 参数版本。

2. **`SyntaxTree::fromFile` 返回 `TreeOrError`** — 是 `tl::expected<shared_ptr<...>, error>`，需要 `*result` 解引用获取 shared_ptr。

3. **符号类型需要对应头文件** — `RootSymbol` 在 `CompilationUnitSymbols.h`，`NetType` 在 `types/NetType.h`，`Type::isFloating()` 等需要 `types/AllTypes.h`。仅靠 `Compilation.h` 的前向声明不够。

4. **PortSymbol::internalSymbol** — 端口通过 `internalSymbol` 关联内部 Net/Variable，不是直接的 name 匹配。`getPortList()` 返回的是已连接的符号。

5. **ContinuousAssign::getAssignment()** — 返回 `AssignmentExpression`: `.left()` = lhs, `.right()` = rhs。assign 本身不是 BinaryExpression。

6. **IntegerLiteral::getValue() → SVInt** — 用 `*sv.getRawPtr()` 取低 64 bit，不提供 `.integer()` 方法。

### 表达式树构建策略

二元运算符→Prim 映射用 `switch(op)` 直译。临时中间节点用 `__tmpN` 命名，宽度从表达式 `type->getBitWidth()` 推断。assign 的 lhs 如果是已声明信号直接用；rhs 构建临时子图后用 Buf 驱动到 lhs。

### 当前限制

- 表达式不支持 Concatenation/Replication/Conditional (?:)
- 过程块 (always/initial) 仅 stub
- 子模块实例化未实现
- 系统函数 ($display/$finish) 未注册

---

## 时序轮: 三级分层时间轮

- **日期：** 2026-07-20
- **设计：** 经典分层时间轮 (Hierarchical Timing Wheel)，Linux 内核同款
- **参数 (constexpr, 2 的幂):**
  ```
  L1: 4096 slot × 1 unit  → 覆盖 0..4095        (门延迟/时钟)
  L2: 1024 slot × 4K      → 覆盖 4096..~4M      (中长延迟)
  L3: 1024 slot × 4M      → 覆盖 ~4M..~4G       (极长延迟)
  溢出: ZTreeMap<Time, ZVector<Event>>           (兜底)
  ```
- **核心操作:**
  - schedule: O(1) — 位移+掩码定位 slot，delta 判级
  - next_batch: O(1) 摊还 — bitset (`__builtin_ctzll`) 跳空 slot，L1 命中直接返回
  - cascade: L1 窗空→L2 slot 按需展开到 L1 (epoch 过滤防碰撞)，L3→L2 同理
  - 跳跃推进: find_next_bit 跳过空 slot，空窗时 cascade 补位
- **内部结构:** 每 slot 存 `Entry{Time time; Event event;}` 保留精确时间供 cascade 分布
- **接口兼容:** `schedule(Event,Time)` / `next_batch(Time&)` / `empty()` / `next_time()` 不变
- **之前 (v0.1):** `std::map<Time, ZVector<Event>>` — O(log N) 插入/提取

## 索引规范化: 前端负责，内核不感知

- **日期：** 2026-07-19
- **原则：** Node 内部索引始终 `[0, width-1]`，不记录原始 Verilog 索引偏移
- **Verilog `reg [msb:lsb]` 或 `reg [lsb:msb]`：** slang 解析后，前端 Compiler 将其规范化为内部 0-based 索引
- **part-select（如 `a[3:-1]`）的 offset 信息在 Driver/Event 层面（`target_msb/target_lsb`），不在 Node 上
- **参考：** 主流仿真器（VCS/Icarus/Verilator）均采用此模式

---

## 构建 & 集成

<!-- 模板：
### <标题>
- **日期：** YYYY-MM-DD
- **问题：** ...
- **原因：** ...
- **解决方案：** ...
-->

---

## IEEE 1364 调度语义

---

## C++20 踩坑

---

## slang API 笔记

---

## 值系统（4 值逻辑）

---

## VCD 输出

---

## 交叉验证（iverilog/verilator）

---

## 性能笔记
