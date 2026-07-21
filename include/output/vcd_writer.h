/**
 * @file vcd_writer.h
 * @brief VCD (Value Change Dump) 波形输出
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 使用:
 *   VcdWriter vcd("wave.vcd", "1ps");
 *   vcd.add_signal("top.clk", clk_node);  // 注册信号
 *   vcd.dump_initial();                    // 初始值
 *   vcd.dump_time(100);                    // 时刻 100 所有变化
 *   vcd.close();
 */
#pragma once
#include "netlist/node.h"

namespace xsim {

class VcdWriter {
public:
    /// @param path 输出文件路径
    /// @param timescale 时间单位 (如 "1ps", "1ns")
    VcdWriter(const ZString &path, const ZString &timescale = "1ps");
    ~VcdWriter();

    /// 注册要追踪的信号
    /// @param name 信号全名 (含层次, 如 "top.uut.clk")
    /// @param node 信号节点
    void add_signal(const ZString &name, Node *node);

    /// 写入 VCD 头部声明
    void write_header(const ZString &module_name = "top");

    /// 写入初始值 ($dumpvars)
    void dump_initial();

    /// 写入时刻标记 + 所有变化值
    void dump_time(Time t);

    /// 关闭文件
    void close();

    /// $dumpon/$dumpoff 控制
    void set_enabled(bool en) { enabled_ = en; }
    bool is_enabled() const { return enabled_; }

    /// 是否有注册的信号 (用于判断是否需要 dump)
    bool has_signals() const { return !traces_.empty(); }

private:
    struct Trace {
        ZString name;
        Node *node;
        ZString symbol;    // VCD 符号标识 (如 !, ", #, ...)
        ZString last_val;  // 上次写入的值
    };

    ZVector<Trace> traces_;
    ZString path_;
    ZString timescale_;
    int sym_counter_ = 33;  // 起始 ASCII '!'
    FILE *file_ = nullptr;
    bool enabled_ = true;   ///< $dumpon/$dumpoff

    /// 分配下一个 VCD 符号
    ZString next_symbol();
    /// 格式化 SimValue 为 VCD 字符串
    static ZString format_value(const SimValue &v);
};

} // namespace xsim
