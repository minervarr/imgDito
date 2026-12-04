#include <cstring>
#include "check.hh"

// Usage: imgdito_core_tests [substring-filter]
int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int ran = 0;
    for (auto& c : testing::registry()) {
        if (filter && !std::strstr(c.name, filter) && !std::strstr(c.file, filter)) continue;
        std::printf("[ RUN  ] %s\n", c.name);
        c.fn();
        std::printf("[  OK  ] %s\n", c.name);
        ++ran;
    }
    std::printf("%d test(s) passed\n", ran);
    return ran > 0 ? 0 : 1;
}
