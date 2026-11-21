// wb_tests: runs every TEST. Optional argument: a substring of the test names to run.
#include <cstring>

#include "test.h"

namespace wbt {
std::vector<Case>& cases() {
  static std::vector<Case> c;
  return c;
}
int failures = 0;
const char* current = "";
void fail(const char* file, int line, const std::string& what) {
  ++failures;
  if (failures <= 200) std::printf("FAIL %s (%s:%d): %s\n", current, file, line, what.c_str());
}
}  // namespace wbt

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash must not swallow the FAIL lines
  int run = 0, failed_cases = 0;
  for (const wbt::Case& c : wbt::cases()) {
    if (argc > 1 && !std::strstr(c.name, argv[1])) continue;
    wbt::current = c.name;
    const int before = wbt::failures;
    c.fn();
    ++run;
    if (wbt::failures != before) ++failed_cases;
  }
  std::printf("wb_tests: %d cases, %d failed, %d checks failed\n", run, failed_cases, wbt::failures);
  return wbt::failures ? 1 : 0;
}
