// Runs every TEST_CASE, or only those whose name contains argv[1].
#include <exception>
#include <iostream>
#include <string>

#include "tests/check.h"

int main(int argc, char** argv) {
    const std::string filter = argc > 1 ? argv[1] : "";
    int run = 0, failed_cases = 0;
    for (const auto& c : check::registry()) {
        if (!filter.empty() && std::string(c.name).find(filter) == std::string::npos) continue;
        ++run;
        const int before = check::failures();
        try {
            c.fn();
        } catch (const check::RequireFailed&) {
        } catch (const std::exception& e) {
            check::report(__FILE__, __LINE__, std::string("uncaught exception in ") + c.name + ": " + e.what());
        }
        if (check::failures() != before) {
            ++failed_cases;
            std::cerr << "  in test " << c.name << "\n";
        }
    }
    std::cout << run - failed_cases << "/" << run << " tests passed";
    if (check::failures()) std::cout << " (" << check::failures() << " failed checks)";
    std::cout << "\n";
    return failed_cases == 0 && run > 0 ? 0 : 1;
}
