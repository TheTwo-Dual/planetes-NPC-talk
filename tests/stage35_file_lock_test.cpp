#include "FileLock.h"

#include <filesystem>
#include <iostream>
#include <string>

namespace {

int g_failed = 0;

void expectTrue(const char* name, bool ok) {
    if (ok) {
        std::cout << "[PASS] " << name << "\n";
    } else {
        std::cout << "[FAIL] " << name << "\n";
        ++g_failed;
    }
}

}  // namespace

int main() {
    const std::string dir = "testdata/stage35";
    std::filesystem::create_directories(dir);
    const std::string path = dir + "/role.lock";

    edai::FileLock first(path);
    expectTrue("first_lock_acquired", first.acquired());

    edai::FileLock second(path);
    expectTrue("second_lock_rejected", !second.acquired());

    first.release();
    edai::FileLock third(path);
    expectTrue("lock_reacquired_after_release", third.acquired());

    std::cout << (g_failed == 0 ? "stage35 file lock: PASS\n"
                                : "stage35 file lock: FAIL\n");
    return g_failed == 0 ? 0 : 1;
}
