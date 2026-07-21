/**
 * @file prim_fileio.h
 * @brief $fopen / $fdisplay / $fclose 文件 I/O prim
 */
#pragma once
#include "prim/prim_base.h"
#include <cstdio>

namespace xsim {

/// 全局文件表 (fd index → FILE*)
extern ZVector<FILE *> g_file_table;

/// $fopen("file") → fd
class PrimFopen : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kFopen; }
    void set_filename(ZString name) { filename_ = std::move(name); }
protected:
    SimValue compute_output() override;
    void serialize_extra(ZVector<u8> &out) const override;
    void deserialize_extra(const u8 *&data, u32 &remaining) override;
private:
    ZString filename_;
};

/// $fdisplay(fd, format, args...)
class PrimFdisplay : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kFdisplay; }
    void set_format(ZString fmt) { format_ = std::move(fmt); }
protected:
    SimValue compute_output() override;
    void serialize_extra(ZVector<u8> &out) const override;
    void deserialize_extra(const u8 *&data, u32 &remaining) override;
private:
    ZString format_;
};

/// $fclose(fd)
class PrimFclose : public PrimBase {
public:
    PrimType prim_type() const override { return PrimType::kFclose; }
protected:
    SimValue compute_output() override;
};

} // namespace xsim
