#include "platform/Platform.h"

#include <iostream>
#include <windows.h>
#include <psapi.h>

namespace platform {

void clearScreen() {
    HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (handle == INVALID_HANDLE_VALUE || handle == NULL) {
        std::cerr << "[platform] warning: GetStdHandle failed, skip clearScreen\n";
        return;
    }
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(handle, &info)) {
        std::cerr << "[platform] warning: GetConsoleScreenBufferInfo failed\n";
        return;
    }
    DWORD cells = static_cast<DWORD>(info.dwSize.X) * static_cast<DWORD>(info.dwSize.Y);
    COORD origin = {0, 0};
    DWORD written = 0;
    FillConsoleOutputCharacterA(handle, ' ', cells, origin, &written);
    FillConsoleOutputAttribute(handle, info.wAttributes, cells, origin, &written);
    SetConsoleCursorPosition(handle, origin);
}

void setColor(int color) {
    HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (handle == INVALID_HANDLE_VALUE || handle == NULL) {
        std::cerr << "[platform] warning: GetStdHandle failed, skip setColor\n";
        return;
    }
    SetConsoleTextAttribute(handle, static_cast<WORD>(color));
}

void resetColor() {
    setColor(7);
}

void setUtf8Console() {
    if (!SetConsoleOutputCP(65001)) {
        std::cerr << "[platform] warning: SetConsoleOutputCP(65001) failed\n";
    }
    if (!SetConsoleCP(65001)) {
        std::cerr << "[platform] warning: SetConsoleCP(65001) failed\n";
    }
}

std::size_t getCurrentMemoryUsage() {
    PROCESS_MEMORY_COUNTERS pmc;
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return static_cast<std::size_t>(pmc.WorkingSetSize);
    }
    std::cerr << "[platform] warning: GetProcessMemoryInfo failed\n";
    return 0;
}

}
