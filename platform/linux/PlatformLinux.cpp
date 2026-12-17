#include "platform/Platform.h"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/resource.h>
#include <unistd.h>

namespace platform {
namespace {

void writeAnsi(const char* code) {
    std::cout << code << std::flush;
}

const char* windowsColorToAnsi(int color) {
    switch (color & 0x0F) {
        case 0:  return "\033[30m";
        case 1:  return "\033[34m";
        case 2:  return "\033[32m";
        case 3:  return "\033[36m";
        case 4:  return "\033[31m";
        case 5:  return "\033[35m";
        case 6:  return "\033[33m";
        case 7:  return "\033[37m";
        case 8:  return "\033[90m";
        case 9:  return "\033[94m";
        case 10: return "\033[92m";
        case 11: return "\033[96m";
        case 12: return "\033[91m";
        case 13: return "\033[95m";
        case 14: return "\033[93m";
        case 15: return "\033[97m";
        default: return "\033[0m";
    }
}

std::size_t readVmRssBytes() {
    std::ifstream status("/proc/self/status");
    if (!status.is_open()) {
        return 0;
    }
    std::string line;
    while (std::getline(status, line)) {
        if (line.rfind("VmRSS:", 0) == 0) {
            std::istringstream iss(line.substr(6));
            std::size_t kb = 0;
            std::string unit;
            iss >> kb >> unit;
            return kb * 1024;
        }
    }
    return 0;
}

std::size_t readRusageBytes() {
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        return 0;
    }
#if defined(__linux__)
    return static_cast<std::size_t>(usage.ru_maxrss) * 1024;
#else
    return static_cast<std::size_t>(usage.ru_maxrss);
#endif
}

}

void clearScreen() {
    writeAnsi("\033[2J\033[H");
}

void setColor(int color) {
    writeAnsi(windowsColorToAnsi(color));
}

void resetColor() {
    writeAnsi("\033[0m");
}

void setUtf8Console() {
    std::ios::sync_with_stdio(false);
}

std::size_t getCurrentMemoryUsage() {
    std::size_t rss = readVmRssBytes();
    if (rss > 0) {
        return rss;
    }
    std::size_t ru = readRusageBytes();
    if (ru > 0) {
        return ru;
    }
    std::cerr << "[platform] warning: failed to read process memory usage\n";
    return 0;
}

}
