/**
 * @file logger.h
 * @brief 日志系统 (C++20)
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.2.0
 * @date 2026-06-25
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 *
 * 设计:
 *   - Logger 提供静态实现方法, 接受显式的 file/line 参数
 *   - 对外通过宏 ZLOG_DEBUG / ZLOG_INFO / ZLOG_ERROR 使用
 *   - 宏在调用方展开 __FILE__ / __LINE__, 与 ZASSERT 风格统一
 *
 * 使用:
 *   ZLOG_INFO("SM {} 初始化完成", sm_id);
 *   ZLOG_DEBUG("Warp {} PC=0x{:04X}", wid, pc);
 *   ZLOG_ERROR("内存越界: addr=0x{:016X}", addr);  // 输出后 exit
 *   Logger::divider();   // 分隔线, 无需文件位置
 */
#pragma once
#include <cstdlib>
#include <format>
#include <iostream>

namespace xsim {

class Logger {
public:
    /// 日志等级
    enum class Level { Debug,
                       Info,
                       Warning,
                       Error };

    // /// @brief 设置当前日志等级（低于此等级不输出）
    // static void setLevel(Level level) { current_level_ = level; }
    // static Level getLevel() { return current_level_; }

    // /// @brief 开关文件位置输出（默认关闭）
    // static void setShowLocation(bool on) { show_location_ = on; }
    // static bool getShowLocation() { return show_location_; }

    // ---- 实现方法（由宏调用） ----

    template <typename... Args>
    static void debug(const char *file, int line, std::string_view fmt, Args &&...args)
    {
        if (current_level_ <= Level::Debug)
        {
            print_tag("[DEBUG] ", file, line);
            println(fmt, args...);
        }
    }

    template <typename... Args>
    static void info(const char *file, int line, std::string_view fmt, Args &&...args)
    {
        if (current_level_ <= Level::Info)
        {
            print_tag("[INFO] ", file, line);
            println(fmt, args...);
        }
    }

    template <typename... Args>
    static void error(const char *file, int line, std::string_view fmt, Args &&...args)
    {
        print_tag("[ERROR] ", file, line);
        println(fmt, args...);
        std::exit(EXIT_FAILURE);
    }

    template <typename... Args>
    static void raw(const char *file, int line, std::string_view fmt, Args &&...args)
    {
        print_tag("", file, line);
        std::cout << std::vformat(fmt, std::make_format_args(args...)) << '\n';
    }

    /// 输出分隔线
    static void divider()
    {
        std::cout << "\n================================================================================\n";
    }

private:
    static constexpr Level current_level_ = Level::Debug; ///< 当前日志等级
    static constexpr bool show_location_ = true;         ///< 是否输出文件位置

    static void print_tag(const char *tag, const char *file, int line)
    {
        if (show_location_)
            std::cout << std::format("{}[{}:{}] ", tag, file, line);
        else
            std::cout << tag;
    }

    /// @brief 格式化输出一行日志
    /// @note make_format_args 存储引用，必须传 lvalue（不能 forward）
    template <typename... Args>
    static void println(std::string_view fmt, Args &&...args)
    {
        std::cout << std::vformat(fmt, std::make_format_args(args...)) << '\n';
    }
};

} // namespace xsim

// ============================================================================
// 对外宏 —— 自动捕获 __FILE__ / __LINE__
// ============================================================================
#define ZLOG_DEBUG(fmt, ...) xsim::Logger::debug(__FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define ZLOG_INFO(fmt, ...) xsim::Logger::info(__FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define ZLOG_ERROR(fmt, ...) xsim::Logger::error(__FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define ZLOG_RAW(fmt, ...) xsim::Logger::raw(__FILE__, __LINE__,fmt, ##__VA_ARGS__)
#define ZLOG_DIVIDER() xsim::Logger::divider()
