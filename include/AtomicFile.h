#ifndef EDAI_ATOMIC_FILE_H
#define EDAI_ATOMIC_FILE_H

#include <cstdio>
#include <fstream>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace edai {

// Replace a file without exposing a truncated/partial version to readers.
// The temp file is flushed (and fsynced on POSIX) before the rename.
inline bool atomicWriteFile(const std::string& path, const std::string& content) {
    if (path.empty()) {
        return false;
    }
#ifdef _WIN32
    const unsigned long pid = GetCurrentProcessId();
#else
    const long pid = static_cast<long>(::getpid());
#endif
    const std::string tempPath =
        path + ".tmp." + std::to_string(static_cast<unsigned long>(pid));
    {
        std::ofstream out(tempPath.c_str(), std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return false;
        }
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.flush();
        if (!out) {
            std::remove(tempPath.c_str());
            return false;
        }
    }

#ifndef _WIN32
    const int fd = ::open(tempPath.c_str(), O_RDONLY);
    if (fd < 0) {
        std::remove(tempPath.c_str());
        return false;
    }
    const bool synced = ::fsync(fd) == 0;
    ::close(fd);
    if (!synced) {
        std::remove(tempPath.c_str());
        return false;
    }
    if (std::rename(tempPath.c_str(), path.c_str()) != 0) {
        std::remove(tempPath.c_str());
        return false;
    }
#else
    if (!MoveFileExA(tempPath.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::remove(tempPath.c_str());
        return false;
    }
#endif
    return true;
}

}  // namespace edai

#endif
