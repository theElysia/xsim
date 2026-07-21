/**
 * @file test_common.h
 * @brief 测试公共头文件 — CHECK 宏与 xsim 命名空间
 */
#pragma once
#include "value/value.h"
#include "value/logic.h"
#include "logger.h"

using namespace xsim;

static u32 g_passed = 0;
static u32 g_failed = 0;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            ZLOG_RAW("  FAIL L{}", __LINE__);                              \
            ++g_failed;                                                    \
        } else { ++g_passed; }                                             \
    } while (0)

#define CHECK_EQ(a, b) CHECK((a) == (b))
