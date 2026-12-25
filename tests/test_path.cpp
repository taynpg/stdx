#include "stdx/error.h"
#include "stdx/path.h"
#include "stdx/platform.h"

#include <cassert>
#include <cstdio>
#include <string>

int main()
{
    using stdx::path::current_dir;
    using stdx::path::get_exe_path;
    using stdx::path::get_home;
    using stdx::path::get_name;
    using stdx::path::get_parent_dir;
    using stdx::path::is_absolute;
    using stdx::path::join;
    using stdx::path::normalize;
    using stdx::path::to_native_path;

    // 系统路径
    {
        const std::string exe = get_exe_path();
        assert(!exe.empty() && is_absolute(exe));
        assert(!get_name(exe).empty());
        assert(is_absolute(get_parent_dir(exe)));

        const std::string home = get_home();
        assert(!home.empty() && is_absolute(home));
        assert(home.back() != '/' && home.back() != '\\');

        const std::string cwd = current_dir();
        assert(!cwd.empty() && is_absolute(cwd));
        assert(cwd.back() != '/' && cwd.back() != '\\');
        assert(stdx::get_error().empty());
    }
    std::printf("[ok] get_exe_path / get_home / current_dir\n");

    // get_name
    assert(get_name("").empty());
    assert(get_name("/").empty());
    assert(get_name("/a/b/") == "b");
    assert(get_name("a/b.txt") == "b.txt");
    assert(get_name("a//b/") == "b");
    assert(get_name(".") == ".");
    assert(get_name("..") == "..");
    assert(get_name("目录/中文.txt") == "中文.txt");
    assert(stdx::get_error().empty());
    std::printf("[ok] get_name\n");

    // get_parent_dir
    assert(get_parent_dir("").empty());
    assert(get_parent_dir("a").empty());
    assert(get_parent_dir("/") == "/");
    assert(get_parent_dir("/a") == "/");
    assert(get_parent_dir("/a/b/") == "/a");
    assert(get_parent_dir("/a//b///") == "/a");
    assert(get_parent_dir("a/b") == "a");
    assert(get_parent_dir("目录/中文.txt") == "目录");
    assert(stdx::get_error().empty());
    std::printf("[ok] get_parent_dir\n");

    // join
    assert(join("a", "b") == "a/b");
    assert(join("a/", "b") == "a/b");
    assert(join("a///", "b") == "a///b");
    assert(join("", "b") == "b");
    assert(join("a", "") == "a");
    assert(join("a", "/b") == "/b");
    assert(join("a", "b", "c.txt") == "a/b/c.txt");
    assert(join("a", "/b", "c") == "/b/c");
    assert(join("a", "b", "/c") == "/c");
    assert(join("目录", "子目录", "中文.txt") == "目录/子目录/中文.txt");
    assert(stdx::get_error().empty());
    std::printf("[ok] join\n");

    // normalize
    assert(normalize("").empty());
    assert(normalize(".") == ".");
    assert(normalize("./") == ".");
    assert(normalize("a/b/..") == "a");
    assert(normalize("a/b/.././c//d/") == "a/c/d");
    assert(normalize("/a/../../b") == "/b");
    assert(normalize("/a/b/..///") == "/a");
    assert(normalize("/..") == "/");
    assert(normalize("../a/..") == "..");
    assert(normalize("目录/./子目录/../中文.txt") == "目录/中文.txt");
    assert(stdx::get_error().empty());
    std::printf("[ok] normalize\n");

    // is_absolute / to_native_path
#ifdef STDX_OS_WINDOWS
    assert(is_absolute("C:/a") && is_absolute("C:\\a") && is_absolute("/a"));
    assert(!is_absolute("C:a") && !is_absolute("a"));
    assert(to_native_path("a/b/c.txt") == "a\\b\\c.txt");
    assert(normalize("C:\\a\\b\\..\\c") == "C:/a/c");
    assert(normalize("C:/a/../../b") == "C:/b");
    assert(normalize("//server/share/a/../b") == "//server/share/b");
    assert(get_name("C:\\a\\b.txt") == "b.txt");
    assert(get_parent_dir("C:\\a\\b.txt") == "C:/a");
    assert(get_parent_dir("C:/a") == "C:/");
    assert(join("C:\\a", "b") == "C:/a/b");
#else
    assert(is_absolute("/a") && !is_absolute("a") && !is_absolute("C:/a"));
    assert(to_native_path("a/b/c.txt") == "a/b/c.txt");
    assert(get_name("a\\b") == "a\\b");
    assert(normalize("a\\b/../c") == "a\\b/../c");
#endif
    assert(stdx::get_error().empty());
    std::printf("[ok] is_absolute / to_native_path\n");

    return 0;
}
