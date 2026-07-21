/**
 * @file adapt.h
 * @brief 基础类型别名与工具宏
 * @author zwzhong (zwzhong23@m.fudan.edu.cn)
 * @version 0.1.0
 * @date 2026-06-25
 *
 * @copyright Copyright (c) 2026 Zewei Zhong
 */
#pragma once
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <stack>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#ifndef XSIM_ASSERT_DEBUG
#define XSIM_ASSERT_DEBUG
#endif

#ifdef XSIM_ASSERT_DEBUG
#define ZASSERT(expr) assert(expr)
#else
#define ZASSERT(expr) ((void)0)
#endif

/// @brief 禁用拷贝/移动的便捷宏
#define XSIM_DISABLE_COPY_MOVE(ClassName)             \
    ClassName(const ClassName &) = delete;            \
    ClassName &operator=(const ClassName &) = delete; \
    ClassName(ClassName &&) = delete;                 \
    ClassName &operator=(ClassName &&) = delete

namespace xsim {

// ============== 固定宽度类型 ===========================

using i8 = int8_t;
using i16 = int16_t;
using i32 = int32_t;
using i64 = int64_t;
using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;
using f32 = float;
using f64 = double;
using usize = size_t;
using Time = u64;  // 仿真时间（飞秒 fs）

// ============== 常用容器别名 ===========================

using ZString = std::string;

template <class T, size_t SZ>
using ZArray = std::array<T, SZ>;

template <class T>
using ZVector = std::vector<T>;

template <class T>
using ZDeque = std::deque<T>;

template <class T>
using ZQueue = std::queue<T>;

template <class T>
using ZStack = std::stack<T>;

// 有序容器

template <class K, class V, class C = std::less<K>>
using ZTreeMap = std::map<K, V, C>;

template <class K, class C = std::less<K>>
using ZTreeSet = std::set<K, C>;

// 无序容器

template <class K, class V, class H = std::hash<K>, class E = std::equal_to<K>>
using ZHashMap = std::unordered_map<K, V, H, E>;

template <class K, class H = std::hash<K>, class E = std::equal_to<K>>
using ZHashSet = std::unordered_set<K, H, E>;

template <class T>
using ZUniquePtr = std::unique_ptr<T>;

template <class T1, class T2>
using ZPair = std::pair<T1, T2>;

template <class... Args>
using ZTuple = std::tuple<Args...>;

template <class T>
using ZOption = std::optional<T>;

template <class T>
using ZFunction = std::function<T>;

} // namespace xsim
