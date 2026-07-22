/**
 * @file value.h
 * @brief SimValue — 任意位宽 4 值信号值存储（内联/指针双模式，24B）
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.3.0
 * @date 2026-07-19
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 职责边界:
 *   - value: 纯存储层 — 构造/析构/拷贝/移动/比较/逐字写/调试
 *   - logic: 值运算层 — bit_select/concat/按位逻辑/算术/移位/MUX
 */
#pragma once

#include "adapt.h"

namespace xsim {

/// 4 值逻辑 bit 状态
enum class SimBit : u8 {
    k0 = 0b00, ///< 确定 0
    k1 = 0b01, ///< 确定 1
    kZ = 0b10, ///< 高阻
    kX = 0b11, ///< 未知/冲突
};

/// 每 u64 字覆盖的比特数
constexpr usize kBitsPerWord = 64;

/**
 * @brief 任意位宽 4 值信号值存储（24 字节固定大小）
 *
 * 内联/指针双模式，以 width_ 为判别条件:
 *  - width ≤ 64: val/valX 即值本身
 *  - width > 64: val/valX 为指向 u64[num_words()] 堆数组的指针，arr[0] 即低 64 位
 *
 * 生命周期由 Node 管理；拷贝深拷贝，移动转移指针所有权。
 */
class SimValue {
public:
    // ---- 数据成员 ----

    u64 val = 0; ///< 内联模式: 值; 指针模式: reinterpret_cast<u64*>(val) 指向堆数组
#ifdef XSIM_VALUE_2
    static constexpr u64 valX = 0; // 2 值: 无存储 (16B 布局)
#else
    u64 valX = 0; ///< 内联模式: X 标记; 指针模式: 指向堆数组
#endif
    u32 width_ = 0; ///< 信号位宽; >64 表示指针模式


    // ====================================================================
    // 构造 / 析构
    // ====================================================================

    /// 默认构造（位宽 0，空信号）
    SimValue() = default;

    /// @brief 指定位宽构造，初始化为 X（全 unknown）
    explicit SimValue(u32 width);

#ifdef XSIM_VALUE_2
    explicit SimValue(u32 width, u64 _val, u64 _valX = 0) : width_(width), val(_val) {}
#else
    explicit SimValue(u32 width, u64 _val, u64 _valX) : width_(width), val(_val), valX(_valX) {}
#endif

    /// 创建width长度，并对输入做mask
    static SimValue mask_short(u32 width, u64 _val, u64 _valX);

    /// 创建width长度，并对输入做mask/zero_ext
    static SimValue mask_create(u32 width, const SimValue &other);

    static SimValue zero(u32 width);

    static SimValue unknown(u32 width);

    /// 拷贝构造（深拷贝，指针模式下复制堆数组）
    SimValue(const SimValue &other);

    /// 移动构造（转移指针所有权）
    SimValue(SimValue &&other) noexcept;

    /// 拷贝赋值
    SimValue &operator=(const SimValue &other);

    /// 移动赋值
    SimValue &operator=(SimValue &&other) noexcept;

    /// 析构（指针模式下释放堆数组）
    ~SimValue();

    // ====================================================================
    // 属性查询
    // ====================================================================

    u32 width() const { return width_; }

    /// 总 u64 字数（单侧 val 或 valX）；3 条 ALU 指令，无需缓存
    u32 num_words() const { return (width_ + kBitsPerWord - 1) / kBitsPerWord; }

    /// 是否内联模式: width ≤ 64 时 val/valX 直接存值
    bool is_inline() const { return width_ <= kBitsPerWord; }

    /// @brief 对width_<=64的使用掩码并截断
    SimValue &trunc(u32 width)
    {
        ZASSERT(is_inline());
        u64 mask = (1ull << width) - 1;
        val &= mask;
        valX &= mask;
        return *this;
    }

    u64 *pval() const
    {
        ZASSERT(!is_inline());
        return reinterpret_cast<u64 *>(val);
    }

    u64 *pvalX() const
    {
        ZASSERT(!is_inline());
        return reinterpret_cast<u64 *>(valX);
    }

    u64 &pval(usize i) const
    {
        ZASSERT(!is_inline());
        return reinterpret_cast<u64 *>(val)[i];
    }

    u64 &pvalX(usize i) const
    {
        ZASSERT(!is_inline());
        return reinterpret_cast<u64 *>(valX)[i];
    }

    // ====================================================================
    // 逐字访问
    // ====================================================================

    u64 word_val(usize i) const
    {
        if (is_inline())
            return val;
        return reinterpret_cast<const u64 *>(val)[i];
    }

    u64 word_valX(usize i) const
    {
#ifdef XSIM_VALUE_2
        (void)i;
        return 0; // 2 值模式: X 始终为 0
#else
        if (is_inline())
            return valX;
        return reinterpret_cast<const u64 *>(valX)[i];
#endif
    }

    u64 &word_val_ref(usize i)
    {
        if (is_inline())
            return val;
        return reinterpret_cast<u64 *>(val)[i];
    }

    u64 &word_valX_ref(usize i)
    {
#ifndef XSIM_VALUE_2
        if (is_inline())
            return valX;
        return reinterpret_cast<u64 *>(valX)[i];
#endif
        // 2 值模式: word_valX_ref 不应被调用 (所有 valX 写入已通过 #ifndef 排除)
        // 若意外到达 → 编译期应修复调用点, 运行时 std::abort
        (void)i;
        std::abort();
        return reinterpret_cast<u64 &>(val); // unreachable
    }

    /// 单 bit 的 4 值状态
    SimBit bit(u32 idx) const
    {
        ZASSERT(idx < width_);
        usize wi = idx / kBitsPerWord;
        u32 bi = static_cast<u32>(idx % kBitsPerWord);
        u8 v = (word_val(wi) >> bi) & 1;
        u8 vx = (word_valX(wi) >> bi) & 1;
        return static_cast<SimBit>((vx << 1) | v);
    }

    SimBit to_bit() const
    {
        ZASSERT(width_ == 1);
        u8 v = val & 1;
        u8 vx = valX & 1;
        return static_cast<SimBit>((vx << 1) | v);
    }

    // ====================================================================
    // 全宽度比较
    // ====================================================================

    /// @brief 比较两个 SimValue 是否完全相等（检测信号变化的核心接口）
    bool eq(const SimValue &other) const;

    // ====================================================================
    // 全宽度操作
    // ====================================================================

    /// @brief 全宽度统一赋值：所有 bit = (val_bit, valX_bit)
    void set_all(u64 val_bit, u64 valX_bit);

    /// @brief 按 mask 写单个 u64 字（事件驱动核心接口）
    /// @param wi 目标字索引
    /// @param v  要写入的 val 比特
    /// @param vx 要写入的 valX 比特
    /// @param mask 该字中哪些 bit 受影响（1=更新）
    void write_word(usize wi, u64 v, u64 vx, u64 mask);

    // ====================================================================
    // 调试
    // ====================================================================

    /// 以 4 值格式输出（MSB→LSB），仅调试用
    ZString to_string() const;

private:
    /// 释放指针模式下的堆数组
    void free_ptr();
    /// 从 other 深拷贝堆数组
    void copy_ptr_from(const SimValue &other);
};

#ifdef XSIM_VALUE_2
static_assert(sizeof(SimValue) == 16, "SimValue 2 值模式: 16 字节");
#else
static_assert(sizeof(SimValue) == 24, "SimValue 4 值模式: 24 字节");
#endif

} // namespace xsim

#include "value/value.inl"
