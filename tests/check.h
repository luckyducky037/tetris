// A minimal self-contained test harness (no dependencies, so it also builds for WebAssembly).
//   TEST_CASE(name) { CHECK(cond); CHECK_EQ(a, b); REQUIRE(cond); }
// REQUIRE stops the current test on failure; CHECK records the failure and continues.
#pragma once

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace check {

struct Case {
    const char* name;
    void (*fn)();
};

inline std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

inline int& failures() {
    static int n = 0;
    return n;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

struct RequireFailed : std::runtime_error {
    using std::runtime_error::runtime_error;
};

inline void report(const char* file, int line, const std::string& what) {
    ++failures();
    std::cerr << file << ":" << line << ": FAILED: " << what << "\n";
}

template <class A, class B>
std::string show_pair(const char* ea, const char* eb, const A& a, const B& b) {
    std::ostringstream s;
    s << ea << " == " << eb << "  (" << a << " vs " << b << ")";
    return s.str();
}

}  // namespace check

#define CHECK_CONCAT_(a, b) a##b
#define TEST_CASE(name)                                                         \
    static void name();                                                         \
    static ::check::Registrar CHECK_CONCAT_(name, _registrar)(#name, &name);    \
    static void name()

#define CHECK(cond)                                                             \
    do {                                                                        \
        if (!(cond)) ::check::report(__FILE__, __LINE__, #cond);                \
    } while (0)

#define CHECK_EQ(a, b)                                                          \
    do {                                                                        \
        const auto& check_a_ = (a);                                             \
        const auto& check_b_ = (b);                                             \
        if (!(check_a_ == check_b_))                                            \
            ::check::report(__FILE__, __LINE__, ::check::show_pair(#a, #b, check_a_, check_b_)); \
    } while (0)

#define REQUIRE(cond)                                                           \
    do {                                                                        \
        if (!(cond)) {                                                          \
            ::check::report(__FILE__, __LINE__, #cond);                         \
            throw ::check::RequireFailed(#cond);                                \
        }                                                                       \
    } while (0)

#define CHECK_THROWS(expr)                                                      \
    do {                                                                        \
        bool check_threw_ = false;                                              \
        try {                                                                   \
            (void)(expr);                                                       \
        } catch (...) {                                                         \
            check_threw_ = true;                                                \
        }                                                                       \
        if (!check_threw_) ::check::report(__FILE__, __LINE__, "expected exception: " #expr); \
    } while (0)
