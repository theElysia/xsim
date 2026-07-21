cmake_minimum_required(VERSION 3.20)
project(xsim VERSION 0.1.0 LANGUAGES CXX)

# ============================================================================
# C++20 要求
# ============================================================================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ============================================================================
# 选项
# ============================================================================
option(XSIM_BUILD_FRONTEND "Enable slang SystemVerilog frontend" OFF)
option(XSIM_BUILD_TESTS    "Build unit tests" OFF)
option(XSIM_BUILD_EXAMPLES "Build examples" ON)
option(XSIM_VALUE_2        "Enable 2-value mode (no X/Z)" OFF)

# ============================================================================
# 输出目录
# ============================================================================
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ============================================================================
# slang SystemVerilog 前端
# ============================================================================
if(XSIM_BUILD_FRONTEND)
    set(SLANG_INCLUDE_TOOLS OFF CACHE BOOL "")
    set(SLANG_INCLUDE_TESTS OFF CACHE BOOL "")
    add_subdirectory(libs/slang)
endif()

# ============================================================================
# xsim 核心库
# ============================================================================
add_library(xsim STATIC
    # value
    src/netlist/node.cpp
    src/netlist/module.cpp
    src/netlist/memory.cpp
    # prim
    src/prim/prim_base.cpp
    src/prim/prim_logic.cpp
    src/prim/prim_arithmetic.cpp
    src/prim/prim_compare.cpp
    src/prim/prim_shift.cpp
    src/prim/prim_mux.cpp
    src/prim/prim_memory.cpp
    src/prim/prim_bitwrite.cpp
    src/prim/prim_display.cpp
    src/prim/prim_fileio.cpp
    src/prim/prim_time.cpp
    src/prim/prim_sequential.cpp
    src/prim/prim_convert.cpp
    # kernel
    src/kernel/timing_wheel.cpp
    src/kernel/stratified_queue.cpp
    src/kernel/scheduler.cpp
    # output
    src/output/vcd_writer.cpp
    src/output/sdf_reader.cpp
    src/output/netlist_dump.cpp
)

# frontend (slang integration)
if(XSIM_BUILD_FRONTEND)
    target_sources(xsim PRIVATE
        src/frontend/compiler.cpp
        src/frontend/elaborator.cpp
    )
    target_link_libraries(xsim PUBLIC slang::slang)
    target_compile_definitions(xsim PUBLIC XSIM_HAS_FRONTEND)
endif()

target_include_directories(xsim PUBLIC include)
target_compile_features(xsim PUBLIC cxx_std_20)

# 调试/发布标志
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_compile_definitions(xsim PUBLIC XSIM_ASSERT_DEBUG)
endif()

# 2 值模式
if(XSIM_VALUE_2)
    target_compile_definitions(xsim PUBLIC XSIM_VALUE_2)
endif()

# ============================================================================
# 测试
# ============================================================================
if(XSIM_BUILD_TESTS)
    enable_testing()

    function(add_xsim_test name)
        add_executable(${name} tests/unit/${name}.cpp)
        target_link_libraries(${name} PRIVATE xsim)
        add_test(NAME ${name} COMMAND ${name})
    endfunction()

    if(NOT XSIM_VALUE_2)
        # 4-value 单元测试: 依赖 valX/X/Z 传播
        add_xsim_test(test_value)
        add_xsim_test(test_logic_4)
        add_xsim_test(test_netlist)
        add_xsim_test(test_scheduler)
        add_xsim_test(test_checkpoint)
        add_xsim_test(test_clone)
        add_xsim_test(test_stub_checkpoint)
    else()
        # 2-value 单元测试: 无 X/Z, 精简逻辑
        add_xsim_test(test_logic_2)
    endif()

    if(XSIM_BUILD_FRONTEND)
        # 获取所有回归测试 .sv 文件
        file(GLOB regress_tests tests/regress/basic/*.sv)
        foreach(sv_file ${regress_tests})
            get_filename_component(name ${sv_file} NAME_WE)
            add_test(NAME regress_${name}
                COMMAND $<TARGET_FILE:xsim_cli> ${sv_file})
            set_tests_properties(regress_${name} PROPERTIES TIMEOUT 10)
        endforeach()
    endif()
endif()

# ============================================================================
# 可执行文件
# ============================================================================
if(XSIM_BUILD_FRONTEND)
    add_executable(xsim_cli src/xsim_cli.cpp)
    set_target_properties(xsim_cli PROPERTIES OUTPUT_NAME xsim)
    target_link_libraries(xsim_cli PRIVATE xsim)
endif()

# ============================================================================
# 示例
# ============================================================================
if(XSIM_BUILD_EXAMPLES)
    add_executable(xsim_demo examples/demo_adder.cpp)
    target_link_libraries(xsim_demo PRIVATE xsim)

    if(XSIM_BUILD_FRONTEND)
        add_executable(xsim_frontend_demo examples/frontend_demo.cpp)
        target_link_libraries(xsim_frontend_demo PRIVATE xsim)
    endif()
endif()

# ============================================================================
# 安装
# ============================================================================
install(TARGETS xsim ARCHIVE DESTINATION lib)
install(TARGETS xsim_cli RUNTIME DESTINATION bin)
install(DIRECTORY include/ DESTINATION include)
install(DIRECTORY include/ DESTINATION include)
