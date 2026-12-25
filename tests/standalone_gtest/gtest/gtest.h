#pragma once
// Lightweight GoogleTest-compatible shim used ONLY when -DRMT_STANDALONE_GTEST is enabled
// (e.g. local builds without system GoogleTest). CMake / GitHub Actions link real GTest::gtest_main.

#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace rmt_gtest {

struct TestCase {
    std::string suite;
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

inline int& failures() {
    static int f = 0;
    return f;
}

inline bool register_test(const char* suite, const char* name, std::function<void()> fn) {
    registry().push_back({suite, name, std::move(fn)});
    return true;
}

inline void record_failure(const char* file, int line, const std::string& msg) {
    ++failures();
    std::cerr << file << ":" << line << ": FAILURE: " << msg << "\n";
}

} // namespace rmt_gtest

#define TEST(suite, name)                                                                     \
    static void rmt_test_##suite##_##name();                                                  \
    static const bool rmt_reg_##suite##_##name =                                              \
        ::rmt_gtest::register_test(#suite, #name, rmt_test_##suite##_##name);                 \
    static void rmt_test_##suite##_##name()

#define EXPECT_TRUE(cond)                                                                     \
    do {                                                                                      \
        if (!(cond)) ::rmt_gtest::record_failure(__FILE__, __LINE__, "Expected true: " #cond);\
    } while (0)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

#define EXPECT_EQ(a, b)                                                                       \
    do {                                                                                      \
        const auto _a = (a);                                                                  \
        const auto _b = (b);                                                                  \
        if (!(_a == _b)) {                                                                    \
            std::ostringstream _oss;                                                          \
            _oss << "Expected " << #a << " == " << #b << " (" << _a << " vs " << _b << ")";  \
            ::rmt_gtest::record_failure(__FILE__, __LINE__, _oss.str());                      \
        }                                                                                     \
    } while (0)

#define EXPECT_NE(a, b) EXPECT_TRUE((a) != (b))
#define EXPECT_GT(a, b) EXPECT_TRUE((a) > (b))
#define EXPECT_GE(a, b) EXPECT_TRUE((a) >= (b))
#define EXPECT_LT(a, b) EXPECT_TRUE((a) < (b))
#define EXPECT_LE(a, b) EXPECT_TRUE((a) <= (b))

#define EXPECT_NEAR(a, b, tol)                                                                \
    do {                                                                                      \
        const double _a = static_cast<double>(a);                                             \
        const double _b = static_cast<double>(b);                                             \
        const double _t = static_cast<double>(tol);                                           \
        if (std::fabs(_a - _b) > _t) {                                                        \
            std::ostringstream _oss;                                                          \
            _oss << "Expected |" << _a << " - " << _b << "| <= " << _t;                       \
            ::rmt_gtest::record_failure(__FILE__, __LINE__, _oss.str());                      \
        }                                                                                     \
    } while (0)

#define ASSERT_TRUE(cond)                                                                     \
    do {                                                                                      \
        if (!(cond)) {                                                                        \
            ::rmt_gtest::record_failure(__FILE__, __LINE__, "Assert true failed: " #cond);    \
            return;                                                                           \
        }                                                                                     \
    } while (0)

#define ASSERT_EQ(a, b)                                                                       \
    do {                                                                                      \
        if (!((a) == (b))) {                                                                  \
            ::rmt_gtest::record_failure(__FILE__, __LINE__, "Assert EQ failed: " #a " == " #b);\
            return;                                                                           \
        }                                                                                     \
    } while (0)

#define EXPECT_THROW(expr, exc_type)                                                          \
    do {                                                                                      \
        bool _caught = false;                                                                 \
        try { (void)(expr); } catch (const exc_type&) { _caught = true; }                     \
        if (!_caught) ::rmt_gtest::record_failure(__FILE__, __LINE__, "Expected throw: " #exc_type);\
    } while (0)

#define RMT_STANDALONE_GTEST_MAIN()                                                           \
    int main() {                                                                              \
        int passed = 0;                                                                       \
        int failed_tests = 0;                                                                 \
        for (const auto& t : ::rmt_gtest::registry()) {                                       \
            const int before = ::rmt_gtest::failures();                                       \
            try {                                                                             \
                t.fn();                                                                       \
            } catch (const std::exception& ex) {                                              \
                ::rmt_gtest::record_failure(__FILE__, __LINE__, ex.what());                   \
            }                                                                                 \
            if (::rmt_gtest::failures() == before) {                                          \
                std::cout << "[  PASSED  ] " << t.suite << "." << t.name << "\n";             \
                ++passed;                                                                     \
            } else {                                                                          \
                std::cout << "[  FAILED  ] " << t.suite << "." << t.name << "\n";             \
                ++failed_tests;                                                               \
            }                                                                                 \
        }                                                                                     \
        std::cout << "\nResultat : " << passed << " reussi(s), "                              \
                  << failed_tests << " echoue(s).\n";                                         \
        return failed_tests == 0 ? 0 : 1;                                                     \
    }
