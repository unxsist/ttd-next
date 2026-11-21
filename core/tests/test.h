// A tiny test harness: TEST(name) { ... CHECK(cond); CHECK_EQ(a, b); }
#pragma once
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace wbt {
struct Case {
  const char* name;
  void (*fn)();
};
std::vector<Case>& cases();
extern int failures;
extern const char* current;
struct Reg {
  Reg(const char* n, void (*f)()) { cases().push_back({n, f}); }
};
void fail(const char* file, int line, const std::string& what);
}  // namespace wbt

#define TEST(name)                                     \
  static void test_##name();                           \
  static wbt::Reg reg_##name(#name, &test_##name);     \
  static void test_##name()
#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) wbt::fail(__FILE__, __LINE__, "CHECK(" #c ")");       \
  } while (0)
#define CHECK_EQ(a, b)                                                                                   \
  do {                                                                                                   \
    const auto va_ = (a);                                                                                \
    const auto vb_ = (b);                                                                                \
    if (!(va_ == vb_))                                                                                   \
      wbt::fail(__FILE__, __LINE__,                                                                      \
                std::string("CHECK_EQ(" #a ", " #b "): ") + std::to_string((long long)va_) + " vs " +   \
                    std::to_string((long long)vb_));                                                     \
  } while (0)
