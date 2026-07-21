/**
 * @file prim_fileio.cpp
 * @brief $fopen/$fdisplay/$fclose 实现
 */
#include "prim/prim_fileio.h"
#include "prim/prim_display.h"

namespace xsim {

// ---- Serialization ----
void PrimFopen::serialize_extra(ZVector<u8> &out) const {
    u16 len = static_cast<u16>(filename_.size());
    out.insert(out.end(), reinterpret_cast<const u8 *>(&len),
               reinterpret_cast<const u8 *>(&len) + 2);
    out.insert(out.end(), reinterpret_cast<const u8 *>(filename_.data()),
               reinterpret_cast<const u8 *>(filename_.data()) + len);
}
void PrimFopen::deserialize_extra(const u8 *&data, u32 &remaining) {
    u16 len = *reinterpret_cast<const u16 *>(data); data += 2; remaining -= 2;
    filename_.assign(reinterpret_cast<const char *>(data), len);
    data += len; remaining -= len;
}

void PrimFdisplay::serialize_extra(ZVector<u8> &out) const {
    u16 len = static_cast<u16>(format_.size());
    out.insert(out.end(), reinterpret_cast<const u8 *>(&len),
               reinterpret_cast<const u8 *>(&len) + 2);
    out.insert(out.end(), reinterpret_cast<const u8 *>(format_.data()),
               reinterpret_cast<const u8 *>(format_.data()) + len);
}
void PrimFdisplay::deserialize_extra(const u8 *&data, u32 &remaining) {
    u16 len = *reinterpret_cast<const u16 *>(data); data += 2; remaining -= 2;
    format_.assign(reinterpret_cast<const char *>(data), len);
    data += len; remaining -= len;
}
// ----

ZVector<FILE *> g_file_table; // 0 = stdout, 1+ = user files

SimValue PrimFopen::compute_output() {
    FILE *f = std::fopen(filename_.c_str(), "w");
    int fd = 0;
    if (f) {
        g_file_table.push_back(f);
        fd = static_cast<int>(g_file_table.size()) - 1;
    }
    SimValue v(32);
    v.set_all(0, 0);
    v.val = static_cast<u64>(fd);
    return v;
}

SimValue PrimFdisplay::compute_output() {
    if (inputs_.empty()) return SimValue(1);
    u64 fd_val = inputs_[0]->value().word_val(0);
    usize fd = static_cast<usize>(fd_val);
    ZString text;
    if (fd < inputs_.size() - 1) {
        // Args are inputs_[1..N]
        ZVector<Node *> args;
        for (usize i = 1; i < inputs_.size(); ++i)
            args.push_back(inputs_[i]);
        text = format_display(format_, args);
    }
    FILE *fp = (fd < g_file_table.size()) ? g_file_table[fd] : stdout;
    std::fprintf(fp, "%s\n", text.c_str());
    std::fflush(fp);
    return SimValue(1);
}

SimValue PrimFclose::compute_output() {
    if (inputs_.empty()) return SimValue(1);
    u64 fd_val = inputs_[0]->value().word_val(0);
    usize fd = static_cast<usize>(fd_val);
    if (fd < g_file_table.size() && g_file_table[fd]) {
        std::fclose(g_file_table[fd]);
        g_file_table[fd] = nullptr;
    }
    return SimValue(1);
}

} // namespace xsim
