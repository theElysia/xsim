/**
 * @file frontend_demo.cpp
 * @brief xsim 命令行入口 — 编译 SV → 仿真 → VCD
 *
 * 用法: xsim [options] <file.sv...>
 *   -t, --top <name>      Top module (默认: 最后一个模块)
 *   --timescale <scale>   VCD timescale (默认: 1ps)
 *   -o, --output <path>   VCD 输出文件 (默认: wave.vcd)
 *   --sdf <path>          SDF 反标文件
 *   -h, --help            帮助
 */
#include "frontend/compiler.h"
#include "netlist/module.h"
#include "kernel/scheduler.h"
#include "output/vcd_writer.h"
#include "output/sdf_reader.h"
#include "logger.h"

#include <cstring>

using namespace xsim;

struct Options {
    ZVector<ZString> rtl_files;
    ZString top_name;
    ZString timescale = "1ps";
    ZString vcd_path = "wave.vcd";
    ZString sdf_path;
};

static void show_help(const char *prog) {
    std::printf("xsim — SystemVerilog event-driven simulator\n\n");
    std::printf("Usage: %s [options] <file.sv...>\n\n", prog);
    std::printf("Options:\n");
    std::printf("  -t, --top <name>      Top module (default: last module)\n");
    std::printf("  --timescale <scale>   VCD timescale (default: 1ps)\n");
    std::printf("  -o, --output <path>   VCD output file (default: wave.vcd)\n");
    std::printf("  --sdf <path>          SDF annotation file\n");
    std::printf("  -h, --help            Show this help\n");
    std::printf("\nExamples:\n");
    std::printf("  %s design.sv tb.sv\n", prog);
    std::printf("  %s -t my_testbench design.sv tb.sv -o out.vcd\n", prog);
    std::printf("  %s design.sv --sdf delay.sdf\n", prog);
}

static Options parse_args(int argc, char **argv) {
    Options opts;
    for (int i = 1; i < argc; ++i) {
        ZString arg(argv[i]);
        if (arg == "-h" || arg == "--help") { show_help(argv[0]); std::exit(0); }
        else if (arg == "-t" || arg == "--top") {
            if (i + 1 < argc) opts.top_name = argv[++i];
        } else if (arg == "--timescale") {
            if (i + 1 < argc) opts.timescale = argv[++i];
        } else if (arg == "-o" || arg == "--output") {
            if (i + 1 < argc) opts.vcd_path = argv[++i];
        } else if (arg == "--sdf") {
            if (i + 1 < argc) opts.sdf_path = argv[++i];
        } else if (arg[0] == '-') {
            ZLOG_ERROR("unknown option: {}", arg);
        } else {
            opts.rtl_files.push_back(arg);
        }
    }
    return opts;
}

/// 递归注册模块 + 子模块的所有信号到 VCD
static void add_signals_recursive(VcdWriter &vcd, Module &mod, const ZString &prefix, int level) {
    for (auto &n : mod.nodes()) {
        if (n->name().find("__tmp") != ZString::npos) continue;
        vcd.add_signal(prefix + n->name(), n.get());
    }
    if (level > 0 || level == -1) {  // -1 = unlimited
        for (auto &sub : mod.submodules()) {
            add_signals_recursive(vcd, *sub, prefix + sub->name() + ".", level > 0 ? level - 1 : -1);
        }
    }
}

int main(int argc, char **argv) {
    auto opts = parse_args(argc, argv);

    // ---- 编译 ----
    Compiler c;
    if (opts.rtl_files.empty()) {
        c.add_file("tests/regress/basic/and_gate.sv");
    } else {
        for (auto &f : opts.rtl_files) c.add_file(f);
    }
    if (!c.compile()) { ZLOG_ERROR("compilation failed\n{}", c.diagnostics()); }

    // ---- 选择 top module ----
    int top_idx = static_cast<int>(c.top_module_count()) - 1;
    if (!opts.top_name.empty()) {
        for (usize i = 0; i < c.top_module_count(); ++i) {
            if (c.top_module(i).name() == opts.top_name) { top_idx = static_cast<int>(i); break; }
        }
    }
    if (top_idx < 0) ZLOG_ERROR("no top module found");
    Module &mod = const_cast<Module &>(c.top_module(static_cast<usize>(top_idx)));
    ZLOG_RAW("Top module: {}", mod.name());

    // ---- 优化 ----
    mod.optimize();

    // ---- SDF ----
    if (!opts.sdf_path.empty()) {
        auto iopaths = SdfReader::parse(opts.sdf_path);
        SdfReader::annotate(mod, iopaths);
    }

    // ---- VCD 信号注册 ($dumpvars) ----
    VcdWriter vcd(opts.vcd_path, opts.timescale);
    auto &dv = mod.dumpvars_requests();
    if (dv.empty()) {
        add_signals_recursive(vcd, mod, "", -1);
    } else {
        for (auto &req : dv) {
            // $dumpvars(N, scope): scope 空=当前模块, scope 有值=匹配子模块
            if (req.scope.empty() || req.scope == mod.name()) {
                add_signals_recursive(vcd, mod, "", req.level == 0 ? -1 : req.level);
            } else {
                // 在子模块中查找 scope
                for (auto &sub : mod.submodules()) {
                    if (sub->name() == req.scope) {
                        add_signals_recursive(vcd, *sub, sub->name() + ".",
                                              req.level == 0 ? -1 : req.level);
                        break;
                    }
                }
            }
        }
    }
    vcd.write_header(mod.name());

    // ---- 仿真 ----
    Scheduler sched;
    VcdWriter *vcd_ptr = &vcd;
    sched.set_time_callback([vcd_ptr](Time t) { vcd_ptr->dump_time(t); });
    for (usize i = 0; i < c.top_module_count(); ++i)
        sched.init_design(const_cast<Module &>(c.top_module(i)));
    vcd.dump_initial();
    vcd.dump_time(0);
    sched.run();
    vcd.close();

    // ---- 打印最终状态 ----
    ZLOG_RAW("After sim (time={}):", sched.current_time());
    for (auto &n : mod.nodes()) {
        if (n->name().find("__tmp") == ZString::npos)
            ZLOG_RAW("  {}: {}", n->name(), n->value().to_string());
    }
    ZLOG_RAW("Done.");
    return 0;
}
