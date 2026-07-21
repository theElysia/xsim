/**
 * @file netlist_dump.h
 * @brief 网表 checkpoint — 二进制序列化/反序列化 Module 树
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-07-20
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 格式: 自定义二进制, 索引化指针图.
 *   dump_netlist(module, "design.xsim") → 保存
 *   load_netlist("design.xsim")         → 加载
 *
 * SimValue 序列化辅助函数供 Prim 子类的 serialize_extra 使用.
 */
#pragma once

#include "netlist/module.h"
#include "prim/prim_base.h"

namespace xsim {

// ============================================================================
// SimValue 序列化辅助 (供 Prim::serialize_extra 使用)
// ============================================================================

/// @brief 将 SimValue 序列化到字节缓冲
inline void write_simvalue(ZVector<u8> &buf, const SimValue &sv) {
    u32 w = sv.width();
    buf.insert(buf.end(), reinterpret_cast<const u8 *>(&w),
               reinterpret_cast<const u8 *>(&w) + 4);
    u64 vv = sv.word_val(0);
    buf.insert(buf.end(), reinterpret_cast<const u8 *>(&vv),
               reinterpret_cast<const u8 *>(&vv) + 8);
#ifndef XSIM_VALUE_2
    u64 vx = sv.word_valX(0);
    buf.insert(buf.end(), reinterpret_cast<const u8 *>(&vx),
               reinterpret_cast<const u8 *>(&vx) + 8);
#else
    u64 zero = 0;
    buf.insert(buf.end(), reinterpret_cast<const u8 *>(&zero),
               reinterpret_cast<const u8 *>(&zero) + 8);
#endif
    if (w > 64) {
        usize nw = sv.num_words();
        u16 nw16 = static_cast<u16>(nw);
        buf.insert(buf.end(), reinterpret_cast<const u8 *>(&nw16),
                   reinterpret_cast<const u8 *>(&nw16) + 2);
        for (usize i = 0; i < nw; ++i) {
            u64 vwi = sv.word_val(i);
            buf.insert(buf.end(), reinterpret_cast<const u8 *>(&vwi),
                       reinterpret_cast<const u8 *>(&vwi) + 8);
        }
#ifndef XSIM_VALUE_2
        for (usize i = 0; i < nw; ++i) {
            u64 vxi = sv.word_valX(i);
            buf.insert(buf.end(), reinterpret_cast<const u8 *>(&vxi),
                       reinterpret_cast<const u8 *>(&vxi) + 8);
        }
#endif
    }
}

/// @brief 从字节流反序列化 SimValue
inline SimValue read_simvalue(const u8 *&data, u32 &remaining) {
    u32 w;
    ZASSERT(remaining >= 4);
    w = *reinterpret_cast<const u32 *>(data);
    data += 4;
    remaining -= 4;

    SimValue sv(w);

    ZASSERT(remaining >= 16);
    u64 vv = *reinterpret_cast<const u64 *>(data);
    data += 8;
    u64 vx = *reinterpret_cast<const u64 *>(data);
    data += 8;
    remaining -= 16;

    if (w <= 64) {
        sv.val = vv;
#ifndef XSIM_VALUE_2
        sv.valX = vx;
#endif
        u64 lmask = (w == 64) ? ~0ull : ((1ull << (w % 64)) - 1);
        if (w > 0) {
            sv.val &= lmask;
#ifndef XSIM_VALUE_2
            sv.valX &= lmask;
#endif
        }
    } else {
        ZASSERT(remaining >= 2);
        u16 nw16 = *reinterpret_cast<const u16 *>(data);
        data += 2;
        remaining -= 2;
        usize nw = static_cast<usize>(nw16);
        ZASSERT(remaining >= nw * 8 * 2);
        for (usize i = 0; i < nw; ++i) {
            sv.word_val_ref(i) = *reinterpret_cast<const u64 *>(data);
            data += 8;
            remaining -= 8;
        }
#ifndef XSIM_VALUE_2
        for (usize i = 0; i < nw; ++i) {
            sv.word_valX_ref(i) = *reinterpret_cast<const u64 *>(data);
            data += 8;
            remaining -= 8;
        }
#else
        data += nw * 8;
        remaining -= static_cast<u32>(nw * 8);
#endif
    }
    return sv;
}

// ============================================================================
// 顶层 API
// ============================================================================

/// @brief 将 Module 树序列化到文件
/// @param top 顶层模块 (递归包含所有子模块)
/// @param path 输出文件路径
void dump_netlist(const Module &top, const ZString &path);

/// @brief 从文件反序列化 Module 树
/// @param path 输入文件路径
/// @return 重建的顶层模块 (unique_ptr 所有权)
ZUniquePtr<Module> load_netlist(const ZString &path);

} // namespace xsim
