---
name: xsim
description: xsim 事件驱动仿真器项目上下文。在本项目中实现功能时使用。
---

# xsim 项目技能

## 加载时

你正在开发 **xsim**，一个 C++20 事件驱动数字电路仿真器。
项目使用：

- **slang**（位于 `libs/slang/`）作为 SystemVerilog 前端 — 以 git
  submodule 形式存在，通过 CMake `add_subdirectory` 源码构建。
- **2 值 / 4 值** 可切换逻辑，通过 `XSIM_VALUE_4` 宏控制。
- **IEEE 1364** 分层事件队列用于仿真调度。
- **VCD** 输出用于波形查看（GTKWave/Surfer）。
- **iverilog** 和 **verilator** 作为交叉验证参考。

## 项目规范

- 头文件在 `include/` 下，使用 `#pragma once`。
- 实现在 `src/` 下。
- 命名空间：`xsim`。
- 日志使用 `ZLOG_DEBUG/INFO/ERROR(fmt, ...)`。
- 断言使用 `ZASSERT(expr)`。
- **所有文档和注释均使用中文。**

## 写代码时

- 匹配 `include/adapt.h` 和 `include/logger.h` 中的现有风格。
- 新类型使用 `Z*` 别名体系（`ZVector<T>`、`ZString` 等）。
- 查阅 `PLAN.md` 了解实施路线图和当前阶段。
- 查阅 `KNOWLEDGE.md` 了解积累的经验和踩坑记录。

## 记录经验时

当遇到并解决了一个非显而易见的问题（构建问题、C++20 怪癖、
IEEE 1364 边界情况、slang API 陷阱等），将其记录到 `KNOWLEDGE.md`
的相应类别下。包含：

- **问题：** 哪里出错了或哪里容易混淆
- **原因：** 根本原因
- **解决方案：** 什么方法有效，附代码片段
- **日期：** 发现时间
