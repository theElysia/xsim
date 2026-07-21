/**
 * @file vcd_writer.cpp
 * @brief VCD 波形输出实现
 */
#include "output/vcd_writer.h"
#include "logger.h"

namespace xsim {
extern bool g_dump_enabled;

VcdWriter::VcdWriter(const ZString &path, const ZString &timescale)
    : path_(path), timescale_(timescale) {}

VcdWriter::~VcdWriter() { close(); }

ZString VcdWriter::next_symbol() {
    ZString s(1, static_cast<char>(sym_counter_++));
    return s;
}

ZString VcdWriter::format_value(const SimValue &v) {
    if (v.width() == 0) return "";
    if (v.width() == 1) {
        SimBit b = v.bit(0);
        switch (b) {
        case SimBit::k0: return "0";
        case SimBit::k1: return "1";
        case SimBit::kX: return "x";
        case SimBit::kZ: return "z";
        }
    }
    // 多 bit: binary string
    ZString s;
    for (u32 i = v.width(); i > 0; --i) {
        SimBit b = v.bit(i - 1);
        switch (b) {
        case SimBit::k0: s += '0'; break;
        case SimBit::k1: s += '1'; break;
        case SimBit::kX: s += 'x'; break;
        case SimBit::kZ: s += 'z'; break;
        }
    }
    return "b" + s + " ";
}

void VcdWriter::add_signal(const ZString &name, Node *node) {
    traces_.push_back({name, node, next_symbol(), ""});
}

void VcdWriter::write_header(const ZString &module_name) {
    file_ = fopen(path_.c_str(), "w");
    if (!file_) { ZLOG_ERROR("无法创建 VCD 文件: {}", path_); return; }

    fprintf(file_, "$date\n    %s\n$end\n", "2026-07-19");
    fprintf(file_, "$version\n    xsim 0.1.0\n$end\n");
    fprintf(file_, "$timescale\n    %s\n$end\n", timescale_.c_str());

    // 层次
    fprintf(file_, "$scope module %s $end\n", module_name.c_str());
    for (auto &t : traces_) {
        fprintf(file_, "$var wire %u %s %s $end\n",
                t.node->width(), t.symbol.c_str(), t.name.c_str());
    }
    fprintf(file_, "$upscope $end\n");
    fprintf(file_, "$enddefinitions $end\n");
}

void VcdWriter::dump_initial() {
    if (!file_ || !g_dump_enabled) return;
    fprintf(file_, "$dumpvars\n");
    for (auto &t : traces_) {
        ZString val = format_value(t.node->value());
        fprintf(file_, "%s%s\n", val.c_str(), t.symbol.c_str());
        t.last_val = val;
    }
    fprintf(file_, "$end\n");
}

void VcdWriter::dump_time(Time t) {
    if (!file_ || !g_dump_enabled) return;
    bool any_change = false;
    ZString buf;

    for (auto &tr : traces_) {
        ZString cur = format_value(tr.node->value());
        if (cur != tr.last_val) {
            buf += cur + tr.symbol + "\n";
            tr.last_val = cur;
            any_change = true;
        }
    }
    if (any_change) {
        fprintf(file_, "#%lu\n", (unsigned long)t);
        fputs(buf.c_str(), file_);
    }
}

void VcdWriter::close() {
    if (file_) { fclose(file_); file_ = nullptr; }
}

} // namespace xsim
