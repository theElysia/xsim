# xsim — SystemVerilog Feature Support

## 模块结构 (Compilation Units)

| 特性 | 状态 | 说明 |
|------|:--:|------|
| `module` / `endmodule` | ✅ | |
| `input` / `output` / `inout` 端口 | ✅ | 含位宽声明 |
| 子模块实例化 (命名端口连接) | ✅ | 递归 elaborate, PortDir 感知 |
| 子模块实例化 (位置端口连接) | ✅ | slang 展开 |
| `parameter #(WIDTH=8)` | ✅ | slang 常量折叠后 xsim 获取位宽 |
| 实例化参数覆盖 `#(.WIDTH(16))` | ✅ | 位宽正确传播 |
| `localparam` | ✅ | slang 常量折叠 |
| `generate` / `if-generate` / `for-generate` | ✅ | slang 展开后递归遍历 |
| `interface` / `modport` (基础) | ✅ | 信号级展开, `HierarchicalValue` 解析 |
| `package` / `program` / `clocking` | ❌ | |
| `config` / `library` | ❌ | |
| 多文件编译 | ✅ | 命令行传入多个 `.sv` 文件 |
| 分离编译 (Stub + Checkpoint) | ✅ | `--save` / `--load` / `--gen-stub` |

## 数据类型

| SV 类型 | xsim 内部 | 位宽 | 状态 |
|---------|----------|------|:--:|
| `logic [N-1:0]` | `VarType::kLogic` | N | ✅ |
| `logic signed [N-1:0]` | `VarType::kLogicSigned` | N | ✅ |
| `wire` | `NodeType::kWire` | N | ✅ |
| `reg` | `NodeType::kReg` | N | ✅ |
| `integer` | `kLogicSigned` | 32 | ✅ |
| `int` | `kLogicSigned` | 32 | ✅ |
| `byte` | `kLogicSigned` | 8 | ✅ |
| `longint` | `kLogicSigned` | 64 | ✅ |
| `time` | `kLogic` | 64 | ✅ |
| `real` (f64) | `VarType::kReal` | 64 | ✅ |
| `shortreal` (f32) | `VarType::kShortReal` | 32 | ✅ |
| `bit` | — | — | ❌ |
| `enum` / `struct` / `union` | — | — | ❌ |
| `string` | — | — | ❌ |
| 动态/关联数组, 队列 | — | — | ❌ |

## 表达式 & 运算符

所有运算符支持 4 值语义 (X/Z 传播遵循 IEEE 1364) 和 VarType 感知。

| 类别 | 运算符 | 状态 |
|------|--------|:--:|
| 按位 | `&` `\|` `^` `~` | ✅ |
| 按位 | `~&` (nand) `~\|` (nor) `~^` `^~` (xnor) | ✅ |
| 算术 | `+` `-` `*` `/` `%` | ✅ (mul/div/mod ≤ 64bit) |
| 比较 | `==` `!=` `<` `>` `<=` `>=` | ✅ |
| Case 比较 | `===` `!==` | ✅ |
| 逻辑 | `!` `&&` `\|\|` | ✅ |
| 移位 | `<<` `>>` `<<<` `>>>` | ✅ (算术移位含符号扩展) |
| 归约 | `&` `\|` `^` `~&` `~\|` `~^` | ✅ |
| 条件 | `? :` | ✅ |
| 拼接 | `{}` `{{}}` | ✅ |
| 位选 | `a[idx]` (常量) | ✅ |
| 位选 | `a[idx]` (动态索引) | ✅ PrimShr + 截断 |
| 域选 | `a[msb:lsb]` (常量) | ✅ |
| 域选 | `a[i+:W]` / `a[i-:W]` (动态) | ✅ |

## 过程块

| 语句 | 状态 | 说明 |
|------|:--:|------|
| `assign` (连续赋值) | ✅ | Buf 驱动, 支持 `#N` 惯性延迟 |
| `always_comb` | ✅ | if/else→Mux 链, case/casez/casex→Mux 链 |
| `always @(posedge clk)` | ✅ | 单边沿 DFF |
| `always @(posedge clk or negedge rst_n)` | ✅ | 异步复位 + NBA |
| `always_ff @(posedge/negedge)` | ✅ | 边沿检测 + 异步复位 + NBA |
| `always_ff @(posedge clk) #N q <= d` | ✅ | DFF 延迟 |
| `always @(*)` / `always @(信号)` | ✅ | (via always_comb/ff 路径) |
| `initial` | ✅ | #N 延迟控制, 多时刻 |
| `if` / `else` | ✅ | 嵌套 PrimMux |
| `case` / `casez` / `casex` | ✅ | casez: Z don't-care; casex: X/Z don't-care |
| `for (i=0; i<N; i++)` | ✅ | 静态展开 (步长需 `i++`/`++i`) |
| `repeat(N)` | ✅ | 编译期展开 |
| `forever #N clk = ~clk` | ✅ | 自激时钟电路 |
| `#N` 延迟控制 | ✅ | initial / always_ff 内 |
| `begin` / `end` (顺序块) | ✅ | |
| `<=` (NBA) | ✅ | |
| `while` | ❌ | 需运行时求值 |
| `forever` (通用) | ❌ | 需运行时循环 |
| `fork` / `join` | ❌ | 需多线程架构 |
| `wait` | ❌ | 需运行时条件求值 |
| `disable` | ❌ | 需命名块栈 |

## 门级原语

| 原语 | 状态 |
|------|:--:|
| `and` / `nand` / `or` / `nor` / `xor` / `xnor` | ✅ |
| `not` / `buf` | ✅ |

## 时序

| 特性 | 状态 | 说明 |
|------|:--:|------|
| 惯性延迟 `assign #N` | ✅ | scheduler `pending_until_` 惯性取消 |
| specify 块 `(a=>y)=N` | ✅ | 路径延迟→PrimDelay |
| SDF 反标 (IOPATH) | ✅ | `(min:typ:max)` 三元组, 反标到 PrimDelay |
| NBA (`<=`) | ✅ | IEEE 1364 分层队列 |
| `#N` 延迟控制 | ✅ | initial / always_ff 内 |
| timing checks (`$setup`/`$hold`) | ❌ | |
| `specparam` | ❌ | |

## 系统函数

### 输出 & 调试

| 函数 | 状态 | 格式化 |
|------|:--:|------|
| `$display` / `$write` | ✅ | `%d` `%b` `%h` `%x` `%c` |
| `$monitor` | ✅ | 信号变化时打印 |
| `$strobe` | ✅ | 时间步结束时打印 |

### 文件 I/O

| 函数 | 状态 | 说明 |
|------|:--:|------|
| `$fopen` / `$fdisplay` / `$fclose` | ✅ | 全局文件表, fd 索引 |
| `$readmemh` / `$readmemb` | ✅ | Memory 初始化 |

### 仿真控制

| 函数 | 状态 | 说明 |
|------|:--:|------|
| `$time` | ✅ | PrimTime + `g_sim_time` |
| `$random` | ✅ | LCG (seed 可设) |
| `$finish` / `$stop` | ✅ | |
| `$dumpvars` / `$dumpon` / `$dumpoff` | ✅ | VCD 选择性记录 |

### 类型转换

| 函数 | 状态 |
|------|:--:|
| `$realtobits` / `$bitstoreal` | ✅ |
| `$shortrealtobits` / `$bitstoshortreal` | ✅ |

## Memory (二维数组)

| 特性 | 状态 | 说明 |
|------|:--:|------|
| `reg [7:0] mem [0:15]` | ✅ | 自动检测 unpacked array→Memory |
| 读 `mem[addr]` | ✅ | `PrimAddressRead` O(1) |
| 写 `mem[addr] = val` | ✅ | `PrimAddressWrite` O(1) |
| `$readmemh` / `$readmemb` | ✅ | 文件→Memory 批量加载 |

## 网表优化

`Module::optimize()` — 3-pass:

| Pass | 内容 |
|------|------|
| 0 | 常数折叠 (iterative constant propagation) |
| 1 | Buf 消除 (无延迟 Buf 短路) |
| 2 | 死节点清理 (fanout=0 的 `__tmp` 节点) |

## 2 值模式 (`-DXSIM_VALUE_2=ON`)

编译期选项, 消除 X/Z 存储和计算:

| 项目 | 4 值模式 | 2 值模式 |
|------|---------|---------|
| `SimValue` 大小 | 24B | 16B |
| `valX` | `u64` 成员 | `static constexpr = 0` |
| 逻辑函数 | 6-op X 传播 | 精简 1-op |
| `eq()` | 比较 val + valX | 只比较 val |
| DFF 边沿检测 | 含 X 条件 | 纯位运算 |
| 回归测试 | 32 全部通过 | 32 全部通过 |

## 不支持 (成本≫收益)

| 功能 | 原因 |
|------|------|
| `fork/join` | 需多线程架构, RTL 中不用 |
| `disable` | 需命名块栈 + 提前退出 |
| `wait` | 需运行时条件求值 |
| `while` / 通用 `forever` | 需运行时循环 |
| `bit` / `enum` / `struct` / `union` | 数据类型工作量过大 |
| `string` / 动态数组 / 队列 | 超出 RTL 仿真范围 |
| `clocking` / `program` | 验证专用, 非 RTL 核心 |
| multi-driver 决议 | tri/wand/wor, 待实现 |
| `defparam` | 过时特性 |
| `DPI` | 需 FFI 支持 |
