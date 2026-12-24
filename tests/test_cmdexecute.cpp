// test_cmdexecute.cpp
// 测试 stdx::process::capture 与 stdx::process::run_streaming 的输出行为。
// 用法:
//   test_cmdexecute content   — 测试 capture，输出字节转储到 stdout
//   test_cmdexecute direct    — 测试 run_streaming，输出到 stdout/stderr，标记到 stdout+stderr

#include "stdx/console.h"
#include "stdx/encoding.h"
#include "stdx/process.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <io.h>
#include <fcntl.h>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// 以 hex+ASCII 形式转储字节，方便检测多余换行、乱码等。
static void dump_bytes(const std::string& label, const std::string& s)
{
    std::printf("%s (%zu bytes):\n", label.c_str(), s.size());
    for (std::size_t i = 0; i < s.size(); i += 16) {
        std::string hex, asc;
        char buf[8];
        for (std::size_t j = 0; j < 16 && i + j < s.size(); ++j) {
            const unsigned char c = static_cast<unsigned char>(s[i + j]);
            std::snprintf(buf, sizeof(buf), "%02x ", c);
            hex += buf;
            asc += (c >= 0x20 && c < 0x7f) ? static_cast<char>(c) : '.';
        }
        std::printf("  %04zx %-48s %s\n", i, hex.c_str(), asc.c_str());
    }
    if (s.empty()) {
        std::printf("  (empty)\n");
    }
    std::fflush(stdout);
}

struct TestCase {
    std::string name;
    std::string mode;
    std::string expected_desc; // 期望的原始字节描述（人类可读）
};

static const std::vector<TestCase>& get_cases()
{
    static const std::vector<TestCase> cases = {
        {"plain (no newline)", "plain", "hello"},
        {"plain_nl (with newline)", "plain_nl", "hello\\n"},
        {"multi (3 lines)", "multi", "line1\\nline2\\nline3\\n"},
        {"empty_lines (line1\\n\\nline3\\n)", "empty_lines", "line1\\n\\nline3\\n"},
        {"trailing_empty (line1\\n\\n)", "trailing_empty", "line1\\n\\n"},
        {"trailing_newlines (line1\\n\\n\\n)", "trailing_newlines", "line1\\n\\n\\n"},
        {"only_newline (\\n)", "only_newline", "\\n"},
        {"crlf (line1\\r\\nline2\\r\\n)", "crlf", "line1\\r\\nline2\\r\\n"},
        {"utf8_cn (你好世界\\n)", "utf8_cn", "你好世界\\n"},
        {"utf8_no_newline (你好世界)", "utf8_no_newline", "你好世界"},
        {"mixed (Hello 世界\\n)", "mixed", "Hello 世界\\n"},
        {"utf8_multi (你好\\n世界\\n)", "utf8_multi", "你好\\n世界\\n"},
        {"crlf_utf8 (你好\\r\\n世界\\r\\n)", "crlf_utf8", "你好\\r\\n世界\\r\\n"},
        {"stderr_only", "stderr_only", "stderr: err line\\n"},
        {"both (stdout+stderr)", "both", "stdout: out line\\n | stderr: err line\\n"},
        {"interleaved", "interleaved", "out1\\n err1\\n out2\\n err2\\n"},
        {"no_output", "no_output", "(empty)"},
    };
    return cases;
}

static int test_content(const std::string& helperExe)
{
    std::printf("########## Testing capture ##########\n");
    std::fflush(stdout);

    const auto& cases = get_cases();
    for (const auto& tc : cases) {
        std::printf("\n========== TEST: %s ==========\n", tc.name.c_str());
        std::printf("expected raw: %s\n", tc.expected_desc.c_str());
        std::fflush(stdout);

        stdx::process::Result result = stdx::process::capture(helperExe, {tc.mode}, ".", {}, {}, true);
        std::printf("exit_code=%d\n", result.exit_code);
        dump_bytes("out (stdout+stderr concatenated)", result.output);
        std::fflush(stdout);
    }
    return 0;
}

static int test_direct(const std::string& helperExe)
{
    // run_streaming 按行转发到 stdout/stderr。
    // 我们在 stdout 和 stderr 上都打印标记，以便区分各测试用例的输出边界。
    std::printf("########## Testing run_streaming ##########\n");
    std::fprintf(stderr, "########## Testing run_streaming ##########\n");
    std::fflush(stdout);
    std::fflush(stderr);

    const auto& cases = get_cases();
    for (const auto& tc : cases) {
        // 打印边界标记（同时到 stdout 和 stderr）
        const std::string begin_marker = "===BEGIN_TEST:" + tc.mode + "===";
        std::printf("%s\n", begin_marker.c_str());
        std::fprintf(stderr, "%s\n", begin_marker.c_str());
        std::fflush(stdout);
        std::fflush(stderr);

        const int code = stdx::process::run_streaming(helperExe, {tc.mode}, ".", {}, {});
        std::fflush(stdout);
        std::fflush(stderr);

        const std::string end_marker = "===END_TEST:" + tc.mode + "=exit=" + std::to_string(code) + "===";
        std::printf("%s\n", end_marker.c_str());
        std::fprintf(stderr, "%s\n", end_marker.c_str());
        std::fflush(stdout);
        std::fflush(stderr);
    }
    return 0;
}

int main(int argc, char* argv[])
{
    stdx::console::use_utf8_locale();
#ifdef _WIN32
    // 设置 stdout/stderr 为二进制模式，确保文件中捕获的是精确字节，
    // 不受 C 运行时文本模式的 \n -> \r\n 转换影响。
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
#endif

    const std::string func = (argc >= 2) ? argv[1] : "content";

    // 计算 echo_helper 的绝对路径（与可执行文件同目录）
    const fs::path self = fs::absolute(argv[0]);
    const fs::path helper = self.parent_path() / "echo_helper.exe";
    const std::string helperExe = helper.u8string();

    if (!fs::exists(helper)) {
        std::fprintf(stderr, "ERROR: echo_helper not found at %s\n", helperExe.c_str());
        return 1;
    }

    if (func == "content") {
        return test_content(helperExe);
    }
    if (func == "direct") {
        return test_direct(helperExe);
    }
    std::fprintf(stderr, "Usage: %s [content|direct]\n", argv[0]);
    return 1;
}
