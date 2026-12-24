// SPDX-License-Identifier: MIT
// stdx::iner 单元测试。无外部测试框架依赖。

#include <stdx/iner.h>
#include <stdx_iner_resources.h>

#include <cstdio>
#include <string>

namespace {

int g_failures = 0;

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::fprintf(stderr, "CHECK failed: %s (%s:%d)\n", #cond,  \
                         __FILE__, __LINE__);                           \
            ++g_failures;                                               \
        }                                                               \
    } while (0)

}   // namespace

int main()
{
    // PREFIX 生效
    auto text = stdx::iner::Read("data/hello.txt");
    CHECK(text.has_value());
    CHECK(text->as_string_view() == "Hello, Iner!\n");

    // 二进制内容（含 NUL 字节）精确保真
    auto bin = stdx::iner::Read("data/blob/zero.bin");
    CHECK(bin.has_value());
    CHECK(bin->size == 16);
    bool all_zero = true;
    for (std::size_t i = 0; i < bin->size; ++i) {
        if (bin->bytes()[i] != 0) {
            all_zero = false;
        }
    }
    CHECK(all_zero);

    // ReadIner 是 Read 的别名
    CHECK(stdx::iner::ReadIner("data/hello.txt")->size == text->size);

    // 反斜杠归一化与大小写不敏感回退
    CHECK(stdx::iner::Read("DATA/HELLO.TXT").has_value());
    CHECK(stdx::iner::Read("data\\blob\\zero.bin").has_value());

    // 存在性判断
    CHECK(stdx::iner::Exists("data/hello.txt"));
    CHECK(!stdx::iner::Exists("data/missing.txt"));
    CHECK(!stdx::iner::Read("nope").has_value());

    // 枚举
    const auto paths = stdx::iner::List();
    CHECK(paths.size() == 2);
    CHECK(paths[0] == "data/blob/zero.bin");
    CHECK(paths[1] == "data/hello.txt");

    // 直接生成的符号与注册表一致
    CHECK(stdx::iner::embedded::data_hello_txt_size == text->size);
    CHECK(stdx::iner::embedded::data_blob_zero_bin_size == 16);
    CHECK(stdx::iner::embedded::data_hello_txt[0] == 'H');
    CHECK(reinterpret_cast<const unsigned char*>(text->data) ==
          stdx::iner::embedded::data_hello_txt);

    if (g_failures == 0) {
        std::printf("all stdx::iner tests passed\n");
        return 0;
    }
    std::printf("%d stdx::iner test(s) failed\n", g_failures);
    return 1;
}
