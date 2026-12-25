#pragma once

#include <windows.h>

namespace swat4mapscan {

// Lightweight recursive mutex backed directly by Win32 CRITICAL_SECTION.
// Compatible with Win7..Win11 and avoids libc++ <mutex> runtime dependencies.
class WinLock {
public:
    WinLock() noexcept {
        InitializeCriticalSection(&cs_);
    }
    ~WinLock() noexcept {
        DeleteCriticalSection(&cs_);
    }

    WinLock(const WinLock&) = delete;
    WinLock& operator=(const WinLock&) = delete;

    void Lock() noexcept { EnterCriticalSection(&cs_); }
    void Unlock() noexcept { LeaveCriticalSection(&cs_); }

private:
    CRITICAL_SECTION cs_;
};

class WinLockGuard {
public:
    explicit WinLockGuard(WinLock& lock) noexcept : lock_(lock) {
        lock_.Lock();
    }
    ~WinLockGuard() noexcept {
        lock_.Unlock();
    }

    WinLockGuard(const WinLockGuard&) = delete;
    WinLockGuard& operator=(const WinLockGuard&) = delete;

private:
    WinLock& lock_;
};

} // namespace swat4mapscan
