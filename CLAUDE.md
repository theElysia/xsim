# xsim — 事件驱动数字电路仿真器

C++20 事件驱动数字电路仿真器。slang 做 SystemVerilog 前端，IEEE 1364 分层事件队列调度，VCD 输出。

## 铁律

- **完成任务后必须更新 PLAN.md / CLAUDE.md / KNOWLEDGE.md**，保持文档与代码同步
- **类型与容器：必须使用 `adapt.h` 别名**（`ZVector<T>`、`ZString`、`u32` 等），禁止裸 `std::`
- **日志：必须经过 `logger.h`**（`ZLOG_*` 宏），禁止 `std::cout`/`printf`
- **class vs struct：带方法用 `class`，纯数据用 `struct`**
- **组合 Prim 禁止：** `&a`/`|a` 等归约运算必须用专用 Prim（如 `PrimAndReduce`），禁止用 Reduce+Not 等组合方式（会产生多余 tmp 节点和事件传播）

## 关键设计决策

| 决策     | 选择                                      | 理由                             |
| -------- | ----------------------------------------- | -------------------------------- |
| 语言     | C++20                                     | `std::format`                    |
| 前端     | slang（`libs/slang` submodule）           | 现代 SV 解析器                   |
| 值存储   | 24B 内联/指针双模式（`width_>64` 为判别） | 窄信号零分配，无虚函数           |
| 值系统   | 纯 4 值 `(val,valX)`，2 值推迟至末期      | 2 值需全链路改写                 |
| 时间     | `using Time = u64` fs（飞秒）；时序轮 1tick=1ps=1000fs | 整数 tick，无浮点 |
| 事件模型 | IEEE 1364 分层队列 + delta cycle          | 标准合规                         |
| 输出     | VCD                                       | 可与 iverilog/verilator 交叉验证 |

## 编码规范

**命名：** 类 `PascalCase`，方法 `snake_case`，枚举 `k` 前缀，宏 `XSIM_` 前缀，私有成员尾下划线 `_`
**头文件：** `#pragma once`，放 `include/` 下，实现放 `src/`
**断言：** `ZASSERT(expr)`（debug only），关键检查用 `if`+`ZLOG_ERROR`

## 项目结构

```
include/{value,netlist,prim,kernel,frontend}/  头文件
src/{netlist,prim,kernel,frontend}/            实现
tests/{unit,regress}/                          测试
examples/                                      示例
```

## 核心架构

```
驱动层 (Prim → Event)  ──→  存储层 (Node → SimValue 24B)
延迟在驱动，存储在 Node，打包读写
索引规范化: Node 内部始终 [0,width-1]，前端翻译非规范索引
```

**SimValue (24B):** `u64 val; u64 valX; u32 width_;` — `width_≤64` 内联，`>64` 指针模式
**4 值编码:** `00=0, 01=1, 10=Z, 11=X`（valX=1 即 unknown）

**VarType (在 Node 上):** `kLogic/kLogicSigned/kReal/kShortReal`，位宽不冗余

**调度器:** `TimingWheel(三级: 4096/1024/1024 + overflow map)` → `StratifiedQueue(Active/Inactive/NBA)` → `delta_cycle()` 循环

## slang API 速查

```cpp
auto tree = SyntaxTree::fromFile("foo.sv");
Compilation compilation; compilation.addSyntaxTree(tree);
const RootSymbol& root = compilation.getRoot();
// body.members() 遍历, body.getPortList() 端口
// SymbolKind: Net/Variable/ContinuousAssign/ProceduralBlock/Instance/...
```

## TB 开发工作流

1. **所有 SV testbench 必须先用 iverilog 验证通过**，再给 xsim 跑
2. 若 DUT 有 `` `timescale ``，TB 也必须声明相同 `` `timescale ``（否则 slang 报错）
3. xsim 从 `inst.body.getTimeScale()` 读取每模块的 timescale；无声明时默认 1fs/unit
4. 验证命令：
   ```bash
   iverilog -g2012 -o /tmp/tb.vvp dut.sv tb.sv && vvp /tmp/tb.vvp
   ```

## 参考工具

- **verilator** (`/home/zevick/projects/Yosys/bin/verilator`, v5.045)
- **iverilog** (`/usr/bin/iverilog`, v12.0)
