#pragma once

#include <windows.h>

namespace swat4rec {

class WinLock;

struct ThreadHeldLockState {
    static constexpr int kMaxDepth = 8;
    WinLock* stack[kMaxDepth] = {};
    int depth = 0;
};

inline ThreadHeldLockState& GetThreadHeldLockState() noexcept {
    static thread_local ThreadHeldLockState st{};
    return st;
}

// Lightweight recursive mutex backed directly by Win32 CRITICAL_SECTION.
// Compatible with Win7..Win11, avoids libc++ <mutex> dependencies, and tracks
// per-thread held locks so VEH fault recovery never leaks a CRITICAL_SECTION.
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

    void Lock() noexcept {
        EnterCriticalSection(&cs_);
        auto& st = GetThreadHeldLockState();
        if (st.depth < ThreadHeldLockState::kMaxDepth) {
            st.stack[st.depth++] = this;
        }
    }
    bool TryLock() noexcept {
        if (TryEnterCriticalSection(&cs_) == 0) return false;
        auto& st = GetThreadHeldLockState();
        if (st.depth < ThreadHeldLockState::kMaxDepth) {
            st.stack[st.depth++] = this;
        }
        return true;
    }
    void Unlock() noexcept {
        auto& st = GetThreadHeldLockState();
        for (int i = st.depth - 1; i >= 0; --i) {
            if (st.stack[i] == this) {
                for (int j = i; j + 1 < st.depth; ++j) st.stack[j] = st.stack[j + 1];
                --st.depth;
                break;
            }
        }
        LeaveCriticalSection(&cs_);
    }

private:
    CRITICAL_SECTION cs_;
};

inline int GetThreadHeldLockDepth() noexcept {
    return GetThreadHeldLockState().depth;
}

inline void UnwindThreadHeldLocksTo(int targetDepth) noexcept {
    auto& st = GetThreadHeldLockState();
    if (targetDepth < 0) targetDepth = 0;
    while (st.depth > targetDepth) {
        WinLock* lk = st.stack[st.depth - 1];
        if (lk) lk->Unlock();
        else --st.depth;
    }
}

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

} // namespace swat4rec
