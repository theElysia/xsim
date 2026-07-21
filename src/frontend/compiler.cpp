/**
 * @file compiler.cpp
 * @brief Compiler 实现 — slang 编译前端
 */
#include "frontend/compiler.h"
#include "frontend/elaborator.h"
#include "netlist/module.h"
#include "logger.h"

// slang headers
#include <slang/ast/Compilation.h>
#include <slang/ast/Symbol.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/diagnostics/DiagnosticEngine.h>
#include <slang/syntax/SyntaxTree.h>
#include <slang/util/Bag.h>

using namespace slang;

namespace xsim {

// ============================================================================
// Compiler::Impl — 封装 slang 内部对象
// ============================================================================

class Compiler::Impl {
public:
    ast::Compilation compilation;
    ZVector<std::shared_ptr<syntax::SyntaxTree>> trees;

    Impl() : compilation() {}

    void add_file(const ZString &path) {
        std::string path_str(path);
        auto result = syntax::SyntaxTree::fromFile(path_str);
        if (result) {
            auto tree = *result;
            compilation.addSyntaxTree(tree);
            trees.push_back(std::move(tree));
        } else {
            ZLOG_ERROR("无法读取文件: {}", path_str);
        }
    }

    void add_source(const ZString &name, const ZString &source) {
        // fromText(text, name, path) — 传入空 Bag 消除歧义
        auto tree = syntax::SyntaxTree::fromText(
            source, slang::Bag(), name, name);
        compilation.addSyntaxTree(tree);
        trees.push_back(std::move(tree));
    }

    bool compile() {
        (void)compilation.getRoot();
        auto &diags = compilation.getAllDiagnostics();
        // 检查是否有真正错误（warning 不计）
        bool has_error = false;
        for (auto &d : diags) {
            if (d.isError()) { has_error = true; break; }
        }
        return !has_error;
    }

    ZString diagnostics() {
        auto &diags = compilation.getAllDiagnostics();
        if (diags.empty()) return "no errors";
        auto s = slang::DiagnosticEngine::reportAll(
            *compilation.getSourceManager(), diags);
        return ZString(s);
    }

    bool has_errors() const { return compilation.hasIssuedErrors(); }
};

// ============================================================================
// Compiler
// ============================================================================

Compiler::Compiler() : impl_(ZUniquePtr<Impl>(new Impl())) {}

Compiler::~Compiler() = default;

void Compiler::add_file(const ZString &path) {
    impl_->add_file(path);
}

void Compiler::add_source(const ZString &name, const ZString &source) {
    impl_->add_source(name, source);
}

bool Compiler::compile() {
    if (!impl_->compile()) {
        ZLOG_ERROR("编译器错误:\n{}", impl_->diagnostics());
        return false;
    }
    build_modules();
    return true;
}

ZString Compiler::diagnostics() {
    return impl_->diagnostics();
}

bool Compiler::has_errors() const {
    return impl_->has_errors();
}

usize Compiler::top_module_count() const {
    return modules_.size();
}

const Module &Compiler::top_module(usize i) const {
    return *modules_[i];
}

// ============================================================================
// build_modules — 遍历 slang AST 构建 xsim Module
// ============================================================================

/// 构建顶层模块及其子模块（Elaborator 递归处理子模块）
static void build_module(const ast::InstanceSymbol &inst, ZVector<ZUniquePtr<Module>> &mods,
                          const slang::SourceManager *sm,
                          const ZHashMap<ZString, Module *> *loaded,
                          u64 time_scale_fs) {
    auto &body = inst.body;
    auto mod = ZUniquePtr<Module>(new Module(ZString(inst.name)));

    ZLOG_RAW("Module: {}", inst.name);

    Elaborator elab(*mod, sm, loaded, time_scale_fs);
    elab.elaborate_body(body);  // 内部递归处理子模块

    mods.push_back(std::move(mod));
}

void Compiler::add_loaded_module(ZString name, Module *m) {
    loaded_modules_[std::move(name)] = m;
}

void Compiler::build_modules() {
    modules_.clear();
    auto &root = impl_->compilation.getRoot();
    const ZHashMap<ZString, Module *> *loaded =
        loaded_modules_.empty() ? nullptr : &loaded_modules_;

    // 辅助: TimeScale → fs 因子
    auto scale_to_fs = [](const slang::TimeScale &ts) -> u64 {
        u64 unit_fs = 1;
        switch (ts.base.unit) {
        case slang::TimeUnit::Seconds:      unit_fs = 1'000'000'000'000'000ull; break;
        case slang::TimeUnit::Milliseconds: unit_fs = 1'000'000'000'000ull; break;
        case slang::TimeUnit::Microseconds: unit_fs = 1'000'000'000ull; break;
        case slang::TimeUnit::Nanoseconds:  unit_fs = 1'000'000ull; break;
        case slang::TimeUnit::Picoseconds:  unit_fs = 1'000ull; break;
        case slang::TimeUnit::Femtoseconds: unit_fs = 1; break;
        }
        u64 mag = 1;
        switch (ts.base.magnitude) {
        case slang::TimeScaleMagnitude::One:     mag = 1; break;
        case slang::TimeScaleMagnitude::Ten:     mag = 10; break;
        case slang::TimeScaleMagnitude::Hundred: mag = 100; break;
        }
        return unit_fs * mag;
    };

    for (auto &member : root.members()) {
        // 编译单元 (每个文件): 递归处理其中的模块
        if (member.kind == ast::SymbolKind::CompilationUnit) {
            auto &cu = member.as<ast::CompilationUnitSymbol>();
            u64 cu_scale = 1;
            if (cu.timeScale) cu_scale = scale_to_fs(*cu.timeScale);
            for (auto &cu_member : cu.members()) {
                if (cu_member.kind == ast::SymbolKind::Instance) {
                    auto &inst = cu_member.as<ast::InstanceSymbol>();
                    if (!inst.isModule()) continue;
                    // scope 级别 timescale 优先 (可能有嵌套覆盖)
                    auto ts = inst.body.getTimeScale();
                    u64 ts_fs = ts ? scale_to_fs(*ts) : cu_scale;
                    build_module(inst, modules_, impl_->compilation.getSourceManager(), loaded, ts_fs);
                }
            }
        }
        // 也可能直接是顶层模块
        if (member.kind == ast::SymbolKind::Instance) {
            auto &inst = member.as<ast::InstanceSymbol>();
            if (!inst.isModule()) continue;
            u64 ts_fs = 1;
            auto ts = inst.body.getTimeScale();
            if (ts) ts_fs = scale_to_fs(*ts);
            build_module(inst, modules_, impl_->compilation.getSourceManager(), loaded, ts_fs);
        }
    }

    ZLOG_RAW("编译完成, 共 {} 个模块", modules_.size());
}

} // namespace xsim
