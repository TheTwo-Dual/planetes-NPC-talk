#ifndef EDAI_PLATFORM_H
#define EDAI_PLATFORM_H

#include <cstddef>
#include <iosfwd>

namespace platform {

void clearScreen();
void setColor(int color);
void resetColor();
void setUtf8Console();
std::size_t getCurrentMemoryUsage();

}

#endif
