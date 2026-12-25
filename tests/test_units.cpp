#include "stdx/buffer.h"
#include "stdx/console.h"
#include "stdx/encoding.h"
#include "stdx/error.h"
#include "stdx/platform.h"
#include "stdx/process.h"
#include "stdx/version.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <string_view>

int main()
{
    // version
    static_assert(stdx::version_major() == 0);
    static_assert(stdx::version_minor() == 1);
    static_assert(stdx::version_patch() == 0);
    static_assert(stdx::version_id() == STDX_VERSION_ID);
    assert(std::string(stdx::version()) == "0.1.0");
    assert(std::string_view(stdx::version()) == STDX_VERSION);
    assert(stdx::version_major() == STDX_VERSION_MAJOR);
    assert(stdx::version_minor() == STDX_VERSION_MINOR);
    assert(stdx::version_patch() == STDX_VERSION_PATCH);
    std::printf("[ok] stdx::version %s\n", stdx::version());

    // is_utf8
    assert(stdx::encoding::is_utf8("hello"));
    assert(stdx::encoding::is_utf8("你好世界"));
    assert(stdx::encoding::is_utf8("\xe4\xbd\xa0"));        // 单个汉字
    assert(!stdx::encoding::is_utf8("\xff"));               // 非法头字节
    assert(!stdx::encoding::is_utf8("\xe4\xbd"));           // 截断
    assert(!stdx::encoding::is_utf8("\xc0\x80"));           // 超长编码
    assert(!stdx::encoding::is_utf8("\xed\xa0\x80"));       // 代理区
    assert(!stdx::encoding::is_utf8("\xf5\x80\x80\x80"));   // > U+10FFFF
    assert(!stdx::encoding::is_utf8("\xe4\x28\xa0"));       // 续字节非法
    assert(stdx::encoding::is_utf8("\xf0\x9f\x98\x80"));    // 😀 4字节
    std::printf("[ok] is_utf8\n");

    // auto_to_utf8: GBK "你好" -> UTF-8
    std::string gbk = "\xc4\xe3\xba\xc3";
    assert(stdx::encoding::auto_to_utf8(gbk) == "\xe4\xbd\xa0\xe5\xa5\xbd");
    assert(stdx::encoding::auto_to_utf8("\xe4\xbd\xa0\xe5\xa5\xbd") == "\xe4\xbd\xa0\xe5\xa5\xbd");
    std::printf("[ok] auto_to_utf8 (GBK 你好 -> UTF-8)\n");

#ifdef STDX_OS_WINDOWS
    // to_ansi roundtrip + get_error
    stdx::clear_error();
    std::string ansi = stdx::encoding::to_ansi("\xe4\xbd\xa0\xe5\xa5\xbd");
    assert(ansi == gbk);
    assert(stdx::encoding::get_error().empty());
    assert(stdx::encoding::to_utf8(ansi) == "\xe4\xbd\xa0\xe5\xa5\xbd");
    assert(stdx::encoding::to_ansi("\xff").empty());
    assert(!stdx::encoding::get_error().empty());
    assert(stdx::get_error() == stdx::encoding::get_error());
    stdx::clear_error();
    assert(stdx::get_error().empty());
    std::printf("[ok] to_ansi/to_utf8 roundtrip + get_error\n");
#else
    assert(stdx::encoding::to_ansi("\xe4\xbd\xa0\xe5\xa5\xbd") == "\xe4\xbd\xa0\xe5\xa5\xbd");
    assert(stdx::encoding::to_utf8(gbk) == gbk);
    std::printf("[ok] encoding passthrough on POSIX\n");
#endif

    // Buffer
    stdx::Buffer buf;
    buf.append("line1\nline2\n");
    assert(buf.find("line2") == 6);
    assert(buf.find("nope") == std::string::npos);
    assert(buf.find("line2", 100) == std::string::npos);
    assert(buf.size() == 12);
    assert(buf.take(6) == "line1\n");
    buf.remove(0, 2);
    assert(buf.str() == "ne2\n");
    buf.append(std::string("\xe4\xbd\xa0", 3));
    assert(buf.find("\xe4\xbd\xa0") == 4);
    buf.clear();
    assert(buf.size() == 0);
    std::printf("[ok] Buffer\n");

    // process 失败语义与 get_error
    {
        const auto r = stdx::process::capture("stdx_nonexistent_binary_12345.exe", {});
        assert(r.exit_code == -1 && r.output.empty());
        assert(!stdx::process::get_error().empty());
        assert(stdx::get_error() == stdx::process::get_error());
        stdx::process::clear_error();
        assert(stdx::process::get_error().empty());
    }
    std::printf("[ok] process get_error\n");

    // console
    stdx::console::init();
    stdx::console::write("stdout 中文输出 OK\n");
    stdx::console::write_error("stderr 中文输出 OK\n");
    std::printf("[ok] console (printf: printf 未接管, 走 locale)\n");
    return 0;
}
