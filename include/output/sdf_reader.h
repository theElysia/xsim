/**
 * @file sdf_reader.h
 * @brief SDF (Standard Delay Format) 解析器 — 反标延迟到网表
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-20
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 支持子集: ABSOLUTE IOPATH 延迟 → PrimDelay
 */
#pragma once
#include "netlist/module.h"

namespace xsim {

/// SDF 解析结果: 一条路径延迟
struct SdfIopath {
    ZString instance;   ///< INSTANCE 名 (如 "uut")
    ZString in_port;    ///< 输入端口
    ZString out_port;   ///< 输出端口
    Time rise;          ///< 上升延迟 (typ)
    Time fall;          ///< 下降延迟 (typ)
};

/// SDF 文件读取 + 反标
class SdfReader {
public:
    /// 解析 SDF 文件, 返回 IOPATH 列表
    static ZVector<SdfIopath> parse(const ZString &path);

    /// 将 SDF 延迟应用到模块 (匹配实例名 + 端口名)
    /// @return 应用的延迟数量
    static int annotate(Module &top, const ZVector<SdfIopath> &iopaths);
};

} // namespace xsim
