/**
 * @file main.cpp
 * @brief xsim 命令行入口
 *
 * 用法: xsim simulate [options] <file.sv...>
 */
#include "frontend/compiler.h"
#include "kernel/scheduler.h"
#include "logger.h"
#include "netlist/module.h"
#include "output/netlist_dump.h"
#include "output/sdf_reader.h"
#include "output/vcd_writer.h"

#include <chrono>
#include <cstring>

using namespace xsim;
using Clock = std::chrono::steady_clock;
using Ms = std::chrono::duration<double, std::milli>;

/// RAII 计时器: 构造时记录 t0, 析构时打印耗时
struct Timer {
    const char *label;
    Clock::time_point t0;
    Timer(const char *l) : label(l), t0(Clock::now()) {}
    ~Timer()
    {
        double ms = std::chrono::duration_cast<Ms>(Clock::now() - t0).count();
        if (ms >= 1000.0)
            std::printf("[%8.3f s] %s\n", ms / 1000.0, label);
        else
            std::printf("[%8.2f ms] %s\n", ms, label);
    }
};

struct Options {
    ZVector<ZString> rtl_files;
    ZString top_name;
    ZString timescale = "1ps";
    ZString vcd_path = "wave.vcd";
    ZString sdf_path;
    ZString save_path;           // --save: 保存 checkpoint
    ZString gen_stub_path;       // --gen-stub: 生成 stub 文件
    ZVector<ZString> load_paths; // --load: 加载 checkpoint 模块
};

static void show_help()
{
    std::printf("xsim — SystemVerilog event-driven simulator\n\n");
    std::printf("Usage: xsim simulate [options] <file.sv...>\n\n");
    std::printf("Simulation:\n");
    std::printf("  -t, --top <name>      Top module (default: last module)\n");
    std::printf("  --timescale <scale>   VCD timescale (default: 1ps)\n");
    std::printf("  -o, --output <path>   VCD output file (default: wave.vcd)\n");
    std::printf("  --sdf <path>          SDF annotation file\n");
    std::printf("\nCheckpoint (DUT+TB 分离编译):\n");
    std::printf("  --save <path>         Save compiled netlist checkpoint\n");
    std::printf("  --gen-stub <path>     Generate SV stub from compiled module ports\n");
    std::printf("  --load <path>         Load pre-compiled module (repeatable)\n");
    std::printf("  -h, --help            Show this help\n");
    std::printf("\nExamples:\n");
    std::printf("  xsim simulate design.sv tb.sv\n");
    std::printf("  xsim simulate -t my_tb design.sv -o out.vcd\n");
    std::printf("  # Separate DUT+TB compilation:\n");
    std::printf("  xsim simulate dut.sv --save dut.xsim --gen-stub dut_stub.sv\n");
    std::printf("  xsim simulate dut_stub.sv tb.sv --load dut.xsim\n");
}

static Options parse_args(int argc, char **argv)
{
    Options opts;
    for (int i = 1; i < argc; ++i)
    {
        ZString arg(argv[i]);
        if (arg == "-h" || arg == "--help")
        {
            show_help();
            std::exit(0);
        } else if (arg == "-t" || arg == "--top")
        {
            if (i + 1 < argc)
                opts.top_name = argv[++i];
        } else if (arg == "--timescale")
        {
            if (i + 1 < argc)
                opts.timescale = argv[++i];
        } else if (arg == "-o" || arg == "--output")
        {
            if (i + 1 < argc)
                opts.vcd_path = argv[++i];
        } else if (arg == "--sdf")
        {
            if (i + 1 < argc)
                opts.sdf_path = argv[++i];
        } else if (arg == "--save")
        {
            if (i + 1 < argc)
                opts.save_path = argv[++i];
        } else if (arg == "--gen-stub")
        {
            if (i + 1 < argc)
                opts.gen_stub_path = argv[++i];
        } else if (arg == "--load")
        {
            if (i + 1 < argc)
                opts.load_paths.push_back(argv[++i]);
        } else if (arg[0] == '-')
        {
            ZLOG_ERROR("unknown option: {}", arg);
        } else
        {
            opts.rtl_files.push_back(arg);
        }
    }
    if (opts.rtl_files.empty())
    {
        ZLOG_ERROR("no input files (use -h for help)");
    }
    return opts;
}

/// 从模块端口生成 SV stub 文件
static void gen_stub(const Module &mod, const ZString &path)
{
    FILE *f = std::fopen(path.c_str(), "w");
    if (!f)
    {
        ZLOG_ERROR("Cannot write stub: {}", path);
        return;
    }
    std::fprintf(f, "// Auto-generated stub for module '%s'\n", mod.name().c_str());
    std::fprintf(f, "module %s", mod.name().c_str());
    auto &ports = mod.ports();
    if (ports.empty())
    {
        std::fprintf(f, ";\nendmodule\n");
    } else
    {
        std::fprintf(f, "(\n");
        for (usize i = 0; i < ports.size(); ++i)
        {
            auto &p = ports[i];
            const char *dir = "input";
            if (p.direction == PortDir::kOutput)
                dir = "output";
            else if (p.direction == PortDir::kInout)
                dir = "inout";
            if (p.node)
            {
                u32 w = p.node->width();
                if (w == 1)
                    std::fprintf(f, "    %s %s", dir, p.name.c_str());
                else
                    std::fprintf(f, "    %s [%u:0] %s", dir, w - 1, p.name.c_str());
            } else
            {
                std::fprintf(f, "    %s %s", dir, p.name.c_str());
            }
            if (i < ports.size() - 1)
                std::fprintf(f, ",\n");
            else
                std::fprintf(f, "\n");
        }
        std::fprintf(f, ");\nendmodule\n");
    }
    std::fclose(f);
    ZLOG_RAW("Stub written: {}", path);
}

/// 递归注册模块 + 子模块的所有信号到 VCD
static void add_signals_recursive(VcdWriter &vcd, Module &mod,
                                  const ZString &prefix, int level)
{
    for (auto &n : mod.nodes())
    {
        if (n->name().find("__tmp") != ZString::npos)
            continue;
        vcd.add_signal(prefix + n->name(), n.get());
    }
    if (level != 0)
    {
        int next = (level > 0) ? level - 1 : -1; // -1 = unlimited
        for (auto &sub : mod.submodules())
            add_signals_recursive(vcd, *sub, prefix + sub->name() + ".", next);
    }
}

int main(int argc, char **argv)
{
    if (argc <= 1)
    {
        show_help();
        return 0;
    }

    auto opts = parse_args(argc, argv);
    auto t_total = Clock::now();

    // ---- 编译 ----
    Compiler c;
    ZVector<ZUniquePtr<Module>> loaded_mods;

    // 加载 checkpoint
    if (!opts.load_paths.empty())
    {
        Timer t("Checkpoint load");
        for (auto &lp : opts.load_paths)
        {
            auto lm = Module::load(lp);
            if (lm)
            {
                ZLOG_RAW("Loaded: {} ({})", lm->name(), lp);
                c.add_loaded_module(lm->name(), lm.get());
                loaded_mods.push_back(std::move(lm));
            }
        }
    }

    {
        Timer t("Compilation (slang + elaboration)");
        for (auto &f : opts.rtl_files)
            c.add_file(f);
        if (!c.compile())
            ZLOG_ERROR("compilation failed:\n{}", c.diagnostics());
    }

    // ---- 选择 top module ----
    int top_idx = static_cast<int>(c.top_module_count()) - 1;
    if (!opts.top_name.empty())
    {
        top_idx = -1;
        for (usize i = 0; i < c.top_module_count(); ++i)
        {
            if (c.top_module(i).name() == opts.top_name)
            {
                top_idx = static_cast<int>(i);
                break;
            }
        }
        if (top_idx < 0)
            ZLOG_ERROR("top module '{}' not found", opts.top_name);
    }
    Module &mod = const_cast<Module &>(c.top_module(static_cast<usize>(top_idx)));
    ZLOG_RAW("Top module: {}", mod.name());

    // ---- 优化 ----
    {
        Timer t("Optimization");
        mod.optimize();
    }

    // ---- SDF ----
    if (!opts.sdf_path.empty())
    {
        Timer t("SDF annotation");
        auto iopaths = SdfReader::parse(opts.sdf_path);
        SdfReader::annotate(mod, iopaths);
    }

    // ---- Save checkpoint ----
    if (!opts.save_path.empty())
    {
        Timer t("Checkpoint save");
        mod.save(opts.save_path);
        ZLOG_RAW("Checkpoint saved: {}", opts.save_path);
    }

    // ---- Generate stub ----
    if (!opts.gen_stub_path.empty())
    {
        gen_stub(mod, opts.gen_stub_path);
    }

    // ---- VCD 设置 ----
    VcdWriter vcd(opts.vcd_path, opts.timescale);
    {
        Timer t("VCD setup");
        auto &dv = mod.dumpvars_requests();
        if (dv.empty())
        {
            add_signals_recursive(vcd, mod, "", -1);
        } else
        {
            for (auto &req : dv)
            {
                if (req.scope.empty() || req.scope == mod.name())
                {
                    add_signals_recursive(vcd, mod, "", req.level == 0 ? -1 : req.level);
                } else
                {
                    for (auto &sub : mod.submodules())
                    {
                        if (sub->name() == req.scope)
                        {
                            add_signals_recursive(vcd, *sub, sub->name() + ".",
                                                  req.level == 0 ? -1 : req.level);
                            break;
                        }
                    }
                }
            }
        }
        vcd.write_header(mod.name());
    }

    // ---- 仿真 ----
    Scheduler sched;
    {
        Timer t("Simulation");
        VcdWriter *vcd_ptr = &vcd;
        sched.set_time_callback([vcd_ptr](Time t) { vcd_ptr->dump_time(t); });
        for (usize i = 0; i < c.top_module_count(); ++i)
            sched.init_design(const_cast<Module &>(c.top_module(i)));
        vcd.dump_initial();
        vcd.dump_time(0);
        sched.run();
#ifdef XSIM_PROFILE
        Scheduler::dump_profile();
#endif
        vcd.close();
    }

    // ---- 总结 ----
    ZLOG_RAW("After sim (time={} fs, {} delta cycles):",
             sched.current_time(), sched.delta_count());
    for (auto &n : mod.nodes())
    {
        if (n->name().find("__tmp") == ZString::npos)
            ZLOG_RAW("  {}: {}", n->name(), n->value().to_string());
    }

    double total_ms = std::chrono::duration_cast<Ms>(Clock::now() - t_total).count();
    if (total_ms >= 1000.0)
        std::printf("[%8.3f s] Total\n", total_ms / 1000.0);
    else
        std::printf("[%8.2f ms] Total\n", total_ms);
    ZLOG_RAW("Done.");
    return 0;
}
