cmake_minimum_required(VERSION 3.16)
project(stdx VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# stdx 通常以源码形式直接嵌入其他工程：默认关闭开发配置与测试目标，
# 避免污染宿主工程的编译选项、输出目录与测试列表；本地开发时显式打开即可。
option(STDX_DEVELOP_CONFIG "use develop config" OFF)
option(STDX_BUILD_TESTS "build stdx tests" OFF)
option(STDX_ENABLE_INER "include stdx binary resource embedding CMake helpers" OFF)

if(STDX_DEVELOP_CONFIG)
    message("-- stdx use develop config")
    if(MSVC)
        add_compile_options(/utf-8)
        add_definitions(-D_WIN32_WINNT=0x0601)
    endif()
    set(CMAKE_DEBUG_POSTFIX "d")
    set(LIBRARY_OUTPUT_PATH ${CMAKE_BINARY_DIR}/lib/${CMAKE_BUILD_TYPE})
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/${CMAKE_BUILD_TYPE}/)
endif()

set(STDX_HEADERS
    include/stdx/buffer.h
    include/stdx/console.h
    include/stdx/encoding.h
    include/stdx/error.h
    include/stdx/iner.h
    include/stdx/path.h
    include/stdx/platform.h
    include/stdx/process.h
    include/stdx/string.h
    include/stdx/version.h
    include/stdx/thread_pool.h
    include/stdx/timer.h
)
set(STDX_SOURCES
    ${STDX_HEADERS}
    src/buffer.cpp
    src/console.cpp
    src/encoding.cpp
    src/error.cpp
    src/path.cpp
    src/process.cpp
    src/string.cpp
    src/thread_pool.cpp
    src/timer.cpp
    src/win_error.hpp
)

find_package(Threads REQUIRED)
add_library(stdx STATIC ${STDX_SOURCES})
target_compile_features(stdx PUBLIC cxx_std_17)
target_include_directories(stdx PUBLIC ${CMAKE_CURRENT_LIST_DIR}/include)
target_link_libraries(stdx PUBLIC Threads::Threads)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" AND WIN32)
    target_link_libraries(stdx PUBLIC -static-libstdc++)
endif()

# 二进制资源嵌入生成器默认不加载，宿主工程需要时显式开启或单独 include。
# stdx 自身的资源嵌入测试不受该选项影响。
if(STDX_ENABLE_INER OR STDX_BUILD_TESTS)
    include("${CMAKE_CURRENT_LIST_DIR}/cmake/stdx_iner.cmake")
endif()

if(STDX_BUILD_TESTS)
    enable_testing()

    add_executable(test_units tests/test_units.cpp)
    target_link_libraries(test_units PRIVATE stdx)
    if(NOT MSVC)
        # Release 下默认定义 NDEBUG 会关掉 assert，这里手动取消
        target_compile_options(test_units PRIVATE -UNDEBUG)
    endif()
    add_test(NAME test_units COMMAND test_units)

    add_executable(test_string tests/test_string.cpp)
    target_link_libraries(test_string PRIVATE stdx)
    if(NOT MSVC)
        # Release 下默认定义 NDEBUG 会关掉 assert，这里手动取消
        target_compile_options(test_string PRIVATE -UNDEBUG)
    endif()
    add_test(NAME test_string COMMAND test_string)

    add_executable(test_path tests/test_path.cpp)
    target_link_libraries(test_path PRIVATE stdx)
    if(NOT MSVC)
        # Release 下默认定义 NDEBUG 会关掉 assert，这里手动取消
        target_compile_options(test_path PRIVATE -UNDEBUG)
    endif()
    add_test(NAME test_path COMMAND test_path)

    add_executable(test_concurrency tests/test_concurrency.cpp)
    target_link_libraries(test_concurrency PRIVATE stdx)
    if(NOT MSVC)
        # Release 下默认定义 NDEBUG 会关掉 assert，这里手动取消
        target_compile_options(test_concurrency PRIVATE -UNDEBUG)
    endif()
    add_test(NAME test_concurrency COMMAND test_concurrency)

    add_executable(test_iner tests/test_iner.cpp)
    stdx_embed_resources(test_iner
        BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tests"
        RESOURCES
            data/hello.txt
            data/blob/zero.bin)
    add_test(NAME test_iner COMMAND test_iner)

    add_executable(echo_helper tests/echo_helper.cpp)
    add_executable(test_cmdexecute tests/test_cmdexecute.cpp)
    target_link_libraries(test_cmdexecute PRIVATE stdx)
    add_test(NAME test_cmdexecute_content COMMAND test_cmdexecute content)
    add_test(NAME test_cmdexecute_direct COMMAND test_cmdexecute direct)
endif()
