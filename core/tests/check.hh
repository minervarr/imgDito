#pragma once
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace testing {
struct Case { const char* name; const char* file; std::function<void()> fn; };
inline std::vector<Case>& registry() { static std::vector<Case> r; return r; }
struct Registrar { Registrar(const char* n, const char* file, std::function<void()> f) { registry().push_back({n, file, std::move(f)}); } };
}  // namespace testing

#define CHECK(cond) \
    do { if (!(cond)) { std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); std::exit(1); } } while (0)

#define TEST(name) \
    static void test_##name(); \
    static testing::Registrar reg_##name(#name, __FILE__, test_##name); \
    static void test_##name()
