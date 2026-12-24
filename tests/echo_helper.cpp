// echo_helper.cpp
// 输出特定的字节序列，用于测试 stdx::process 的输出捕获行为。
// 用法: echo_helper <mode>
// 所有输出均通过 std::cout.write / std::cerr.write 写入原始字节，避免任何格式化。

#include <cstdio>
#include <io.h>
#include <fcntl.h>
#include <iostream>
#include <string>

static void set_binary_mode()
{
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
#endif
}

static void write_out(const std::string& s)
{
    std::cout.write(s.data(), static_cast<std::streamsize>(s.size()));
    std::cout.flush();
}

static void write_err(const std::string& s)
{
    std::cerr.write(s.data(), static_cast<std::streamsize>(s.size()));
    std::cerr.flush();
}

int main(int argc, char* argv[])
{
    set_binary_mode();
    if (argc < 2) {
        return 1;
    }
    std::string mode = argv[1];

    if (mode == "plain") {
        // 无换行
        write_out("hello");
    } else if (mode == "plain_nl") {
        write_out("hello\n");
    } else if (mode == "multi") {
        write_out("line1\nline2\nline3\n");
    } else if (mode == "empty_lines") {
        // 中间空行
        write_out("line1\n\nline3\n");
    } else if (mode == "trailing_empty") {
        // 末尾空行
        write_out("line1\n\n");
    } else if (mode == "crlf") {
        write_out("line1\r\nline2\r\n");
    } else if (mode == "utf8_cn") {
        // UTF-8 中文
        write_out("\xe4\xbd\xa0\xe5\xa5\xbd\xe4\xb8\x96\xe7\x95\x8c\n"); // 你好世界\n
    } else if (mode == "mixed") {
        write_out("Hello \xe4\xb8\x96\xe7\x95\x8c\n"); // Hello 世界\n
    } else if (mode == "stderr_only") {
        write_err("err line\n");
    } else if (mode == "both") {
        write_out("out line\n");
        write_err("err line\n");
    } else if (mode == "interleaved") {
        // stdout 和 stderr 交替写入
        write_out("out1\n");
        write_err("err1\n");
        write_out("out2\n");
        write_err("err2\n");
    } else if (mode == "no_output") {
        // 不产生任何输出
    } else if (mode == "utf8_multi") {
        write_out("\xe4\xbd\xa0\xe5\xa5\xbd\n\xe4\xb8\x96\xe7\x95\x8c\n"); // 你好\n世界\n
    } else if (mode == "crlf_utf8") {
        write_out("\xe4\xbd\xa0\xe5\xa5\xbd\r\n\xe4\xb8\x96\xe7\x95\x8c\r\n"); // 你好\r\n世界\r\n
    } else if (mode == "trailing_newlines") {
        // 末尾多个换行
        write_out("line1\n\n\n");
    } else if (mode == "only_newline") {
        write_out("\n");
    } else if (mode == "utf8_no_newline") {
        // UTF-8 无换行
        write_out("\xe4\xbd\xa0\xe5\xa5\xbd\xe4\xb8\x96\xe7\x95\x8c"); // 你好世界
    } else {
        return 2;
    }

    return 0;
}
