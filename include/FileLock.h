#ifndef EDAI_FILE_LOCK_H
#define EDAI_FILE_LOCK_H

#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace edai {

// Non-blocking exclusive lock used to keep two game processes from writing
// the same role's save files at the same time.
class FileLock {
public:
    explicit FileLock(const std::string& path)
        : acquired_(false)
#ifdef _WIN32
        , handle_(INVALID_HANDLE_VALUE)
#else
        , fd_(-1)
#endif
    {
        if (path.empty()) {
            return;
        }
#ifdef _WIN32
        handle_ = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        acquired_ = handle_ != INVALID_HANDLE_VALUE;
#else
        fd_ = ::open(path.c_str(), O_CREAT | O_RDWR, 0644);
        if (fd_ >= 0) {
            acquired_ = ::flock(fd_, LOCK_EX | LOCK_NB) == 0;
            if (!acquired_) {
                ::close(fd_);
                fd_ = -1;
            }
        }
#endif
    }

    ~FileLock() {
        release();
    }

    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;

    bool acquired() const {
        return acquired_;
    }

    void release() {
        if (!acquired_) {
            return;
        }
#ifdef _WIN32
        CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
#else
        ::flock(fd_, LOCK_UN);
        ::close(fd_);
        fd_ = -1;
#endif
        acquired_ = false;
    }

private:
    bool acquired_;
#ifdef _WIN32
    HANDLE handle_;
#else
    int fd_;
#endif
};

}  // namespace edai

#endif
