#pragma once

#include <functional>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace athena::Testing {

struct TestCase {
    std::string name;
    std::function<void()> function;
};

inline std::vector<TestCase>& registry();

inline int& failures();

inline void registerTest(std::string name, std::function<void()> function);

inline void fail(std::string_view expression, std::string_view file, int line);

inline int runAll();

} // namespace athena::Testing

#define TEST(name) \
    static void name(); \
    namespace { \
        [[maybe_unused]] const bool name##_registered = [] { \
            ::athena::Testing::registerTest(#name, name); \
            return true; \
        }(); \
    } \
    static void name()

#define EXPECT_TRUE(expression) \
    do { \
        if (!(expression)) { \
            ::athena::Testing::fail(#expression, __FILE__, __LINE__); \
        } \
    } while (false)

#define EXPECT_FALSE(expression) \
    EXPECT_TRUE(!(expression))

#define EXPECT_EQ(expected, actual) \
    do { \
        const auto& expectedValue = (expected); \
        const auto& actualValue = (actual); \
        if (!(expectedValue == actualValue)) { \
            ::athena::Testing::fail( \
                #expected " == " #actual, \
                __FILE__, \
                __LINE__ \
            ); \
        } \
    } while (false)

#include "test_framework.inl"