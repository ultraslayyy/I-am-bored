#pragma once

namespace athena::Testing {

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& failures() {
    static int count = 0;
    return count;
}

inline void registerTest(std::string name, std::function<void()> function) {
    registry().push_back({std::move(name), std::move(function)});
}

inline void fail(std::string_view expression, std::string_view file, int line) {
    ++failures();

    std::cerr << file << ':' << line << ": FAILED: " << expression << '\n';
}

inline int runAll() {
    int passed = 0;

    for (const TestCase& test : registry()) {
        const int failuresBefore = failures();

        std::cout << "[ RUN      ] " << test.name << '\n';

        try {
            test.function();
        } catch (const std::exception& exception) {
            ++failures();
            std::cerr << "  Exception: " << exception.what() << '\n';
        } catch (...) {
            ++failures();
            std::cerr << "  Unknown exception\n";
        }

        if (failures() == failuresBefore) {
            ++passed;
            std::cout << "[       OK ] " << test.name << '\n';
        } else {
            std::cout << "[  FAILED  ] " << test.name << '\n';
        }
    }

    std::cout << "\n"
              << passed << " passed, "
              << failures() << " failed, "
              << registry().size() << " total\n";

    return failures() == 0 ? 0 : 1;
}

} // namespace athena::Testing