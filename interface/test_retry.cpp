// interface/test_retry.cpp
// 测试 retry 的指数退避 + 抖动
//
// 编译: g++ -std=c++17 -I/usr/include test_retry.cpp interface/retry.cpp -o test_retry
//       (单独编译,不通过 CMake,免得影响主 binary)

#include "retry.h"
#include <cassert>
#include <iostream>
#include <chrono>
#include <string>
#include <vector>

namespace card_batch {
namespace {

// 测试 1: 第一次成功不重试
void test_first_success() {
    RetryConfig rc{3, 1000, 2.0, 5000, 100};
    int calls = 0;
    auto result = withRetry(rc, [&]() {
        ++calls;
        return std::string("ok");
    });
    assert(result == "ok");
    assert(calls == 1);
    std::cout << "  ✓ test_first_success\n";
}

// 测试 2: 失败重试到成功
void test_retry_then_success() {
    RetryConfig rc{3, 10, 2.0, 1000, 5};
    int calls = 0;
    auto result = withRetry(rc, [&]() {
        ++calls;
        if (calls < 3) return std::string("");  // 前 2 次失败
        return std::string("ok");
    });
    assert(result == "ok");
    assert(calls == 3);
    std::cout << "  ✓ test_retry_then_success\n";
}

// 测试 3: 全部失败,返回空
void test_all_fail() {
    RetryConfig rc{3, 10, 2.0, 1000, 5};
    int calls = 0;
    auto result = withRetry(rc, [&]() {
        ++calls;
        return std::string("");
    });
    assert(result.empty());
    assert(calls == 3);
    std::cout << "  ✓ test_all_fail\n";
}

// 测试 4: 退避时间确实在增加(粗略检查)
void test_backoff_grows() {
    RetryConfig rc{5, 100, 2.0, 10000, 0};  // 关闭抖动
    auto t0 = std::chrono::steady_clock::now();
    int calls = 0;
    withRetry(rc, [&]() {
        ++calls;
        if (calls < 4) return std::string("");
        return std::string("ok");
    });
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    // 预期:第 1 次失败等 100ms,第 2 次失败等 200ms,第 3 次失败等 400ms → 总 700ms ± 200ms
    assert(elapsed >= 500 && elapsed <= 1500);
    std::cout << "  ✓ test_backoff_grows (elapsed=" << elapsed << "ms)\n";
}

// 测试 5: max_delay_ms 上限生效
void test_max_delay_cap() {
    RetryConfig rc{5, 1000, 10.0, 2000, 0};  // backoff_mult=10,但 cap=2000
    // 第 1 次:1000ms, 第 2 次:10000→cap 2000, 第 3 次:20000→cap 2000, ...
    auto t0 = std::chrono::steady_clock::now();
    int calls = 0;
    withRetry(rc, [&]() {
        ++calls;
        if (calls < 4) return std::string("");
        return std::string("ok");
    });
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    // 预期:1000 + 2000 + 2000 = 5000ms ± 200ms
    assert(elapsed >= 4500 && elapsed <= 6000);
    std::cout << "  ✓ test_max_delay_cap (elapsed=" << elapsed << "ms)\n";
}

}  // namespace
}  // namespace card_batch

int main() {
    using namespace card_batch;
    std::cout << "Running retry tests...\n";
    test_first_success();
    test_retry_then_success();
    test_all_fail();
    test_backoff_grows();
    test_max_delay_cap();
    std::cout << "\nAll 5 tests passed.\n";
    return 0;
}
