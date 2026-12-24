# stdx::iner - 把二进制资源编译进 C++ 程序（纯 CMake 代码生成器）。
#
# 用法：
#     include(path/to/stdx/stdx_iner.cmake)
#     add_executable(my_app src/main.cpp)
#
#     # 方式 A：显式列举（相对路径基于 CMAKE_CURRENT_SOURCE_DIR）
#     stdx_embed_resources(my_app
#         RESOURCES
#             images/logo.png          # -> stdx::iner::read("images/logo.png")
#             config/app.json)
#
#     # 方式 B：递归嵌入整个目录，保留内部目录结构
#     stdx_embed_resource_directory(my_app "${CMAKE_CURRENT_SOURCE_DIR}/assets")
#
# 两者均支持 PREFIX <prefix> 与 OUTPUT_NAME <name>（默认 stdx_iner_resources）；
# stdx_embed_resources 额外支持 BASE_DIR <dir>。
# 输入文件或本脚本变化时自动重新生成、重新链接。
#
# 无外部工具依赖：生成器通过 "cmake -P" 运行，仅需要 CMake >= 3.16。

# ---------------------------------------------------------------------------
# Generator (also used in script mode, see the _STDX_INER_DO_GENERATE entry)
# ---------------------------------------------------------------------------

# 转义虚拟路径为 C++ 字符串字面量。
function(_stdx_iner_escape_cstring input output_var)
    set(esc "${input}")
    string(REPLACE "\\" "\\\\" esc "${esc}")
    string(REPLACE "\"" "\\\"" esc "${esc}")
    set(${output_var} "${esc}" PARENT_SCOPE)
endfunction()

# 把 HEX 内容（file(READ ... HEX) 的结果）格式化为 C++ 字节初始化列表，
# 每行 9 字节（CMake 正则只支持 \1..\9 的单个数字反向引用）。
function(_stdx_iner_format_bytes hex output_var)
    set(formatted "")
    string(LENGTH "${hex}" total_chars)
    math(EXPR byte_count "${total_chars} / 2")

    if(byte_count GREATER 0)
        math(EXPR full_lines "${total_chars} / 18")
        math(EXPR consumed "${full_lines} * 18")
        string(SUBSTRING "${hex}" 0 ${consumed} head)
        string(SUBSTRING "${hex}" ${consumed} -1 tail)
        if(full_lines GREATER 0)
            string(REGEX REPLACE
                "(..)(..)(..)(..)(..)(..)(..)(..)(..)"
                "    0x\\1, 0x\\2, 0x\\3, 0x\\4, 0x\\5, 0x\\6, 0x\\7, 0x\\8, 0x\\9,\n"
                formatted "${head}")
        endif()
        string(LENGTH "${tail}" tail_chars)
        math(EXPR tail_bytes "${tail_chars} / 2")
        if(tail_bytes GREATER 0)
            string(APPEND formatted "    ")
            set(i 0)
            while(i LESS tail_bytes)
                math(EXPR offset "${i} * 2")
                string(SUBSTRING "${tail}" ${offset} 2 byte)
                string(APPEND formatted "0x${byte}, ")
                math(EXPR i "${i} + 1")
            endwhile()
            string(APPEND formatted "\n")
        endif()
    else()
        # C++ 不允许零长度数组；空资源占 1 个占位字节，size 仍为 0。
        set(formatted "    0x00\n")
    endif()
    set(${output_var} "${formatted}" PARENT_SCOPE)
endfunction()

# "images/logo-1.PNG" -> "images_logo_1_PNG"；重名自动加 _2, _3, ...
function(_stdx_iner_make_symbol path used_list output_var)
    set(symbol "${path}")
    string(REGEX REPLACE "[^A-Za-z0-9]" "_" symbol "${symbol}")
    if(symbol MATCHES "^[0-9]")
        set(symbol "r_${symbol}")
    endif()
    if(symbol STREQUAL "")
        set(symbol "resource")
    endif()
    set(base "${symbol}")
    set(suffix 2)
    while(1)
        _stdx_iner_list_contains("${used_list}" "${symbol}" already_used)
        if(NOT already_used)
            break()
        endif()
        set(symbol "${base}_${suffix}")
        math(EXPR suffix "${suffix} + 1")
    endwhile()
    set(${output_var} "${symbol}" PARENT_SCOPE)
endfunction()

function(_stdx_iner_list_contains items item output_var)
    set(found OFF)
    foreach(entry IN ITEMS ${items})
        if(entry STREQUAL "${item}")
            set(found ON)
            break()
        endif()
    endforeach()
    set(${output_var} "${found}" PARENT_SCOPE)
endfunction()

# 读取 manifest（成对的行：虚拟路径、绝对路径），写出生成的 .h/.cpp。
function(_stdx_iner_generate_files)
    if(NOT DEFINED STDX_INER_MANIFEST OR NOT DEFINED STDX_INER_HEADER OR
       NOT DEFINED STDX_INER_SOURCE)
        message(FATAL_ERROR "internal error: STDX_INER_MANIFEST/HEADER/SOURCE not set")
    endif()

    file(STRINGS "${STDX_INER_MANIFEST}" manifest_lines)
    list(LENGTH manifest_lines line_count)
    math(EXPR pair_count "${line_count} / 2")
    if(pair_count EQUAL 0)
        message(FATAL_ERROR "stdx_iner: manifest '${STDX_INER_MANIFEST}' contains no entries")
    endif()

    set(virtual_paths "")
    set(real_paths "")
    set(symbols "")
    set(index 0)
    while(index LESS pair_count)
        math(EXPR vp_index "${index} * 2")
        math(EXPR rp_index "${vp_index} + 1")
        list(GET manifest_lines ${vp_index} virtual_path)
        list(GET manifest_lines ${rp_index} real_path)
        string(REPLACE "\\" "/" virtual_path "${virtual_path}")
        if(NOT EXISTS "${real_path}")
            message(FATAL_ERROR "stdx_iner: resource file not found: '${real_path}' (${virtual_path})")
        endif()
        _stdx_iner_make_symbol("${virtual_path}" symbols symbol)
        list(APPEND virtual_paths "${virtual_path}")
        list(APPEND real_paths "${real_path}")
        list(APPEND symbols "${symbol}")
        math(EXPR index "${index} + 1")
    endwhile()

    get_filename_component(header_name "${STDX_INER_HEADER}" NAME)

    set(header_content "// AUTO-GENERATED by stdx_iner.cmake. DO NOT EDIT.\n#pragma once\n\n#include <cstddef>\n\nnamespace stdx::iner {\nnamespace embedded {\n\n")
    set(source_content "// AUTO-GENERATED by stdx_iner.cmake. DO NOT EDIT.\n\n#include \"${header_name}\"\n#include <stdx/iner.h>\n\n#include <cstddef>\n\nnamespace stdx::iner {\nnamespace embedded {\n\n")

    set(registration "    const bool kStdxInerRegistered = [] {\n")

    set(index 0)
    while(index LESS pair_count)
        list(GET virtual_paths ${index} virtual_path)
        list(GET real_paths ${index} real_path)
        list(GET symbols ${index} symbol)

        file(READ "${real_path}" hex_content HEX)
        string(LENGTH "${hex_content}" hex_length)
        math(EXPR byte_count "${hex_length} / 2")
        _stdx_iner_format_bytes("${hex_content}" byte_body)
        _stdx_iner_escape_cstring("${virtual_path}" escaped_path)

        string(APPEND header_content
            "// ${virtual_path}\n"
            "extern const unsigned char ${symbol}[];\n"
            "extern const unsigned long long ${symbol}_size;\n\n")

        string(APPEND source_content
            "const unsigned char ${symbol}[] = {\n"
            "${byte_body}"
            "};\n"
            "const unsigned long long ${symbol}_size = ${byte_count}ULL;\n\n")

        string(APPEND registration
            "        ::stdx::iner::detail::register_resource(\n"
            "            \"${escaped_path}\",\n"
            "            reinterpret_cast<const ::std::byte*>(::stdx::iner::embedded::${symbol}),\n"
            "            static_cast<::std::size_t>(::stdx::iner::embedded::${symbol}_size));\n")

        math(EXPR index "${index} + 1")
    endwhile()

    string(APPEND header_content
        "}  // namespace embedded\n"
        "}  // namespace stdx::iner\n")

    string(APPEND source_content
        "}  // namespace embedded\n"
        "}  // namespace stdx::iner\n\n"
        "namespace {\n\n"
        "${registration}"
        "        return true;\n"
        "    }();\n\n"
        "}  // namespace\n")

    get_filename_component(output_dir "${STDX_INER_HEADER}" DIRECTORY)
    file(MAKE_DIRECTORY "${output_dir}")
    file(WRITE "${STDX_INER_HEADER}" "${header_content}")
    file(WRITE "${STDX_INER_SOURCE}" "${source_content}")
endfunction()

# ---------------------------------------------------------------------------
# Public API
# ---------------------------------------------------------------------------

function(_stdx_iner_normalize_virtual_path output_var)
    set(p "${${output_var}}")
    string(REPLACE "\\" "/" p "${p}")
    string(REGEX REPLACE "/+" "/" p "${p}")
    string(REGEX REPLACE "^/+" "" p "${p}")
    string(REGEX REPLACE "/+$" "" p "${p}")
    set(${output_var} "${p}" PARENT_SCOPE)
endfunction()

function(stdx_embed_resources target)
    cmake_parse_arguments(ARG "" "BASE_DIR;PREFIX;OUTPUT_NAME" "RESOURCES" ${ARGN})

    if(NOT ARG_OUTPUT_NAME)
        set(ARG_OUTPUT_NAME "stdx_iner_resources")
    endif()
    if(NOT ARG_BASE_DIR)
        set(ARG_BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    get_filename_component(ARG_BASE_DIR "${ARG_BASE_DIR}" ABSOLUTE)

    if(ARG_PREFIX)
        string(REPLACE "\\" "/" ARG_PREFIX "${ARG_PREFIX}")
        string(REGEX REPLACE "^/+" "" ARG_PREFIX "${ARG_PREFIX}")
        string(REGEX REPLACE "/+$" "" ARG_PREFIX "${ARG_PREFIX}")
    endif()

    set(gen_dir "${CMAKE_CURRENT_BINARY_DIR}/stdx_iner_generated")
    set(manifest "${gen_dir}/${ARG_OUTPUT_NAME}.manifest.txt")
    set(header "${gen_dir}/${ARG_OUTPUT_NAME}.h")
    set(source "${gen_dir}/${ARG_OUTPUT_NAME}.cpp")

    set(manifest_content "")
    set(dep_files "")
    foreach(res IN LISTS ARG_RESOURCES)
        if(IS_ABSOLUTE "${res}")
            set(abs "${res}")
            file(RELATIVE_PATH rel "${ARG_BASE_DIR}" "${abs}")
            if(rel MATCHES "\\.\\.")
                get_filename_component(rel "${abs}" NAME)
            endif()
        else()
            set(abs "${ARG_BASE_DIR}/${res}")
            set(rel "${res}")
        endif()
        if(NOT EXISTS "${abs}")
            message(FATAL_ERROR "stdx_iner: resource file not found: '${abs}'")
        endif()
        string(REPLACE "\\" "/" rel "${rel}")
        if(ARG_PREFIX)
            set(virtual "${ARG_PREFIX}/${rel}")
        else()
            set(virtual "${rel}")
        endif()
        _stdx_iner_normalize_virtual_path(virtual)
        string(APPEND manifest_content "${virtual}\n${abs}\n")
        list(APPEND dep_files "${abs}")
    endforeach()

    file(MAKE_DIRECTORY "${gen_dir}")
    file(WRITE "${manifest}" "${manifest_content}")

    get_property(_stdx_iner_script GLOBAL PROPERTY _STDX_INER_CMAKE_FILE)

    add_custom_command(
        OUTPUT "${header}" "${source}"
        COMMAND "${CMAKE_COMMAND}"
                "-D_STDX_INER_DO_GENERATE=ON"
                "-DSTDX_INER_MANIFEST=${manifest}"
                "-DSTDX_INER_HEADER=${header}"
                "-DSTDX_INER_SOURCE=${source}"
                -P "${_stdx_iner_script}"
        DEPENDS "${_stdx_iner_script}" "${manifest}" ${dep_files}
        COMMENT "stdx::iner: embedding resources for target '${target}' (${ARG_OUTPUT_NAME})"
        VERBATIM)

    target_sources(${target} PRIVATE "${source}" "${header}")
    target_include_directories(${target} PRIVATE "${gen_dir}")
    target_link_libraries(${target} PRIVATE stdx_iner)
endfunction()

function(stdx_embed_resource_directory target directory)
    cmake_parse_arguments(ARG "" "PREFIX;OUTPUT_NAME" "" ${ARGN})

    get_filename_component(dir_abs "${directory}" ABSOLUTE
                           BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    if(NOT IS_DIRECTORY "${dir_abs}")
        message(FATAL_ERROR "stdx_embed_resource_directory: '${directory}' is not a directory")
    endif()

    file(GLOB_RECURSE files
         LIST_DIRECTORIES false
         CONFIGURE_DEPENDS
         RELATIVE "${dir_abs}"
         "${dir_abs}/*")

    if(files STREQUAL "")
        message(WARNING "stdx_embed_resource_directory: no files found under '${directory}'")
        return()
    endif()

    set(extra_args "")
    if(ARG_PREFIX)
        list(APPEND extra_args PREFIX "${ARG_PREFIX}")
    endif()
    if(ARG_OUTPUT_NAME)
        list(APPEND extra_args OUTPUT_NAME "${ARG_OUTPUT_NAME}")
    endif()

    stdx_embed_resources("${target}"
        BASE_DIR "${dir_abs}"
        ${extra_args}
        RESOURCES ${files})
endfunction()

# ---------------------------------------------------------------------------
# Entry points
# ---------------------------------------------------------------------------

# "cmake -D_STDX_INER_DO_GENERATE=ON ... -P stdx_iner.cmake"：仅运行生成器。
if(_STDX_INER_DO_GENERATE)
    _stdx_iner_generate_files()
    return()
endif()

# 被项目 include：暴露 header-only INTERFACE 目标并记录脚本路径。
get_property(_stdx_iner_existing_script GLOBAL PROPERTY _STDX_INER_CMAKE_FILE)
if(NOT _stdx_iner_existing_script)
    set_property(GLOBAL PROPERTY _STDX_INER_CMAKE_FILE "${CMAKE_CURRENT_LIST_FILE}")
endif()

if(NOT TARGET stdx_iner)
    add_library(stdx_iner INTERFACE)
    add_library(stdx::iner ALIAS stdx_iner)
    target_link_libraries(stdx_iner INTERFACE stdx)
    target_compile_features(stdx_iner INTERFACE cxx_std_17)
endif()
