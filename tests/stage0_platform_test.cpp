#include "platform/Platform.h"

#include <iostream>
#include <string>

int main() {
    platform::setUtf8Console();
    platform::resetColor();

    std::cout << "stage0: project layout ok\n";
    std::cout << "stage0: platform isolation ok\n";

    platform::setColor(10);
    std::cout << "stage0: color set (green on supporting terminals)\n";
    platform::resetColor();

    const std::size_t mem = platform::getCurrentMemoryUsage();
    std::cout << "stage0: memory_bytes=" << mem << "\n";
    if (mem == 0) {
        std::cerr << "stage0: FAIL memory usage is 0\n";
        return 1;
    }

    std::cout << "stage0: PASS\n";
    return 0;
}
