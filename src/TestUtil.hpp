#ifndef MINIVIM_TEST_UTIL_HPP
#define MINIVIM_TEST_UTIL_HPP

#include <iostream>
#include <string>

inline int g_fail = 0;

#define CHECK(expr) do { \
    if (!(expr)) { \
        std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ \
                  << "  " #expr "\n"; \
        ++g_fail; \
    } \
} while (0)

#define CHECK_SIZE(actual, expected) do { \
    auto _a = (actual); \
    auto _e = (expected); \
    if (_a != _e) { \
        std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "\n" \
                  << "  actual   = " << _a << "\n" \
                  << "  expected = " << _e << "\n"; \
        ++g_fail; \
    } \
} while (0)

#define CHECK_STR(actual, expected) do { \
    std::string _a = (actual); \
    std::string _e = (expected); \
    if (_a != _e) { \
        std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "\n" \
                  << "  actual   = [" << _a << "]\n" \
                  << "  expected = [" << _e << "]\n"; \
        ++g_fail; \
    } \
} while (0)

#define TEST_MAIN() \
int main() { \
    RunAll(); \
    if (g_fail) { \
        std::cerr << g_fail << " checks failed\n"; \
        return 1; \
    } \
    std::cout << "all checks passed\n"; \
    return 0; \
}

#endif
