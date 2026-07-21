/**
 * @file compiler.h
 * @brief Compiler — slang 驱动的 SystemVerilog 编译前端
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 职责:
 *   - 管理 slang::Compilation 生命周期
 *   - 解析 SV 源文件 → slang SyntaxTree
 *   - 获取 elaborated RootSymbol
 *   - 提供顶层模块遍历接口
 *
 * 使用:
 *   Compiler c;
 *   c.add_file("top.sv");
 *   c.add_file("sub.sv");
 *   c.compile();
 *   for (auto& mod : c.top_modules()) { ... }
 */
#pragma once

#include "adapt.h"

// 前向声明 slang 类型
namespace slang::syntax { class SyntaxTree; }
namespace slang::ast {
class Compilation;
class RootSymbol;
class InstanceSymbol;
}

namespace xsim {

class Module;

/**
 * @brief SV 编译前端 — 封装 slang Compilation
 */
class Compiler {
public:
    Compiler();
    ~Compiler();

    /// 添加源文件
    void add_file(const ZString &path);

    /// 添加源代码字符串（用于测试）
    void add_source(const ZString &name, const ZString &source);

    /// 添加预编译模块 (checkpoint 加载), compile 时传递给 elaborator
    void add_loaded_module(ZString name, Module *m);

    /// 执行编译与 elaboration
    /// @return true 成功，false 有错误
    bool compile();

    /// 获取编译诊断信息
    ZString diagnostics();

    /// 是否有错误
    bool has_errors() const;

    /// 已编译完成的顶层模块数
    usize top_module_count() const;

    /// 获取第 i 个顶层模块对应的 xsim Module
    /// 调用前需 compile() 成功
    const Module &top_module(usize i) const;

    /// 获取所有顶层模块
    const ZVector<ZUniquePtr<Module>> &top_modules() const { return modules_; }

private:
    /// 从 slang RootSymbol 构建 xsim Module 树
    void build_modules();

    class Impl;
    ZUniquePtr<Impl> impl_;                  ///< slang 内部状态
    ZVector<ZUniquePtr<Module>> modules_;    ///< 编译产出的顶层模块
    ZHashMap<ZString, Module *> loaded_modules_; ///< checkpoint 预编译模块
};

} // namespace xsim
