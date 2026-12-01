// Minimal dependency-free test harness.
#ifndef SAHUJI_TEST_HARNESS_HPP
#define SAHUJI_TEST_HARNESS_HPP

#include <cmath>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace th {

struct Test {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<Test>& registry() {
    static std::vector<Test> r;
    return r;
}

struct Failure {
    std::string msg;
};

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

inline int run_all(const std::string& filter = "") {
    int passed = 0, failed = 0;
    for (const auto& t : registry()) {
        if (!filter.empty() && t.name.find(filter) == std::string::npos) continue;
        try {
            t.fn();
            ++passed;
            std::cout << "[ PASS ] " << t.name << "\n";
        } catch (const Failure& f) {
            ++failed;
            std::cout << "[ FAIL ] " << t.name << "\n         " << f.msg << "\n";
        } catch (const std::exception& e) {
            ++failed;
            std::cout << "[ FAIL ] " << t.name << "\n         unexpected exception: " << e.what() << "\n";
        }
    }
    std::cout << "\n" << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}

}  // namespace th

#define TH_CAT2(a, b) a##b
#define TH_CAT(a, b) TH_CAT2(a, b)
#define TEST_CASE(name)                                                   \
    static void TH_CAT(th_test_, __LINE__)();                             \
    static th::Registrar TH_CAT(th_reg_, __LINE__)(name, &TH_CAT(th_test_, __LINE__)); \
    static void TH_CAT(th_test_, __LINE__)()

#define CHECK(cond)                                                                                 \
    do {                                                                                            \
        if (!(cond)) {                                                                              \
            std::ostringstream th_oss;                                                              \
            th_oss << __FILE__ << ":" << __LINE__ << ": CHECK(" #cond ") failed";                   \
            throw th::Failure{th_oss.str()};                                                        \
        }                                                                                           \
    } while (0)

#define CHECK_EQ(a, b)                                                                              \
    do {                                                                                            \
        auto th_a = (a);                                                                            \
        auto th_b = (b);                                                                            \
        if (!(th_a == th_b)) {                                                                      \
            std::ostringstream th_oss;                                                              \
            th_oss << __FILE__ << ":" << __LINE__ << ": CHECK_EQ(" #a ", " #b ") failed: [" << th_a \
                   << "] vs [" << th_b << "]";                                                      \
            throw th::Failure{th_oss.str()};                                                        \
        }                                                                                           \
    } while (0)

#define CHECK_NEAR(a, b)                                                                            \
    do {                                                                                            \
        double th_a = (a);                                                                          \
        double th_b = (b);                                                                          \
        if (!(std::fabs(th_a - th_b) <= 1e-6)) { /* also fails on NaN */                                                        \
            std::ostringstream th_oss;                                                              \
            th_oss << __FILE__ << ":" << __LINE__ << ": CHECK_NEAR(" #a ", " #b ") failed: " << th_a \
                   << " vs " << th_b;                                                               \
            throw th::Failure{th_oss.str()};                                                        \
        }                                                                                           \
    } while (0)

#define CHECK_CONTAINS(haystack, needle)                                                            \
    do {                                                                                            \
        std::string th_h = (haystack);                                                              \
        std::string th_n = (needle);                                                                \
        if (th_h.find(th_n) == std::string::npos) {                                                 \
            std::ostringstream th_oss;                                                              \
            th_oss << __FILE__ << ":" << __LINE__ << ": expected to find [" << th_n << "] in output"; \
            throw th::Failure{th_oss.str()};                                                        \
        }                                                                                           \
    } while (0)

#endif  // SAHUJI_TEST_HARNESS_HPP
