#define WIN32_LEAN_AND_MEAN
#include "recorder_hook.h"
#include "config.h"
#include "mover_geom.h"
#include "win_lock.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace swat4rec {

// ============================================================================
// Verified UE2 Binary ABI Types (SWAT4 1.0/1.1, SWAT4X, MarkMod, SEF, FR, FRTE)
// ============================================================================
struct UObject;
struct UClass;
struct UFunction;
struct AActor;
struct ULevel;

struct FName {
    int32_t Index;
};

struct FString {
    wchar_t* Data;
    int32_t ArrayNum;
    int32_t ArrayMax;
};

struct FVector {
    float X;
    float Y;
    float Z;
};

struct FRotator {
    int32_t Pitch;
    int32_t Yaw;
    int32_t Roll;
};

struct alignas(16) FCheckResult {
    FCheckResult* Next;   // +0x00
    AActor* Actor;        // +0x04
    FVector Location;     // +0x08
    FVector Normal;       // +0x14
    void* Primitive;      // +0x20
    float Time;           // +0x24
    uint8_t Tail[0x58];   // +0x28..0x7F
};

using FnLevelTick = void (__attribute__((thiscall)) *)(ULevel* self, int32_t tickType, float deltaSeconds);
using FnProcessEvent = void (__attribute__((thiscall)) *)(UObject* self, UFunction* fn, void* parms, void* result);
using FnGetName = const wchar_t* (__attribute__((thiscall)) *)(const UObject* self);
using FnGetOuter = UObject* (__attribute__((thiscall)) *)(const UObject* self);
using FnGetClass = UClass* (__attribute__((thiscall)) *)(const UObject* self);
using FnIsA = int32_t (__attribute__((thiscall)) *)(const UObject* self, UClass* someClass);
using FnStaticClass = UClass* (*)();
using FnFNameSafeString = const wchar_t* (__cdecl *)(int32_t nameIndex);
using FnFNameGetMaxNames = int32_t (__cdecl *)();
using FnSingleLineCheck = int32_t (__attribute__((thiscall)) *)(
    ULevel* level, FCheckResult* hit, AActor* sourceActor,
    const FVector* end, const FVector* start, uint32_t traceFlags, FVector extent);
struct FPointRegion {
    void* Zone;
    int32_t iLeaf;
    uint8_t ZoneNumber;
    uint8_t pad[3];
};
using FnUModelPointRegion = FPointRegion* (__attribute__((thiscall)) *)(
    void* model, FPointRegion* outRet, void* levelZone, FVector loc);
using FnPrimitiveGetRenderBBox = swat4mover::FBox* (__attribute__((thiscall)) *)(
    void* prim, swat4mover::FBox* outBox, const AActor* owner);
using FnFarMoveActor = int32_t (__attribute__((thiscall)) *)(
    ULevel* self, AActor* actor, float destX, float destY, float destZ,
    int32_t bTest, int32_t bNoCheck, int32_t bNoFail);
using FnStaticMeshCheckNode = int32_t (__attribute__((thiscall)) *)(void* checkObj, uint32_t nodeIdx);

// Verified UE2 reflection offsets across SWAT4 / TSS / SEF / FR / FRTE
constexpr int32_t kOff_UObject_Outer = 0x18;
constexpr int32_t kOff_UField_SuperField = 0x28;
constexpr int32_t kOff_UField_Next = 0x2C;
constexpr int32_t kOff_UStruct_Children = 0x40;
constexpr int32_t kOff_UProperty_ArrayDim = 0x34;       // Verified in Vanilla 1.1 & TSS 1.0 Core.dll UProperty::GetSize()
constexpr int32_t kOff_UProperty_ElementSize = 0x38;    // Verified in Vanilla 1.1 & TSS 1.0 Core.dll UProperty::GetSize()
constexpr int32_t kOff_UProperty_Offset = 0x50;
constexpr int32_t kOff_UBoolProperty_BitMask = 0x74;
constexpr int32_t kOff_ULevel_Model = 0x90;             // Verified in Vanilla 1.1 & TSS 1.0 Engine.dll UModel::PointRegion call sites
constexpr uint32_t kTraceFlagsBspOnly = 0x0004u;        // TRACE_Level: BSP walls/floors/ceilings only
constexpr uint32_t kTraceFlagsStaticWorld = 0x0084u;    // TRACE_Level | TRACE_LevelGeometry: BSP + StaticMeshes/tables/doors (nearest hit)
constexpr uint32_t kTraceFlagsVisibleWorld = 0x0086u;   // Exact Engine.dll execVisibleCollidingActors flags: TRACE_Movers|TRACE_Level|TRACE_LevelGeometry (nearest hit!)
constexpr uint32_t kTraceFlagsTaserWorld = 0x0096u;     // TRACE_Movers|TRACE_Level|TRACE_LevelGeometry|TRACE_Others: walls/cover/closed doors/glass/shields (non-penetrating)
constexpr uint32_t kTraceFlagsFastTrace = 0x0286u;      // Exact Engine.dll execFastTrace flags (boolean LOS only! TRACE_StopAtFirstHit aborts on far BSP before checking closer StaticMeshes!)

// ============================================================================
// VEH Hardware-Fault Guard & Auto Circuit Breaker (Server Anti-Crash Shield)
// ============================================================================
struct VehRecovery {
    uint32_t ebp;        // +0
    uint32_t esp;        // +4
    uint32_t ebx;        // +8
    uint32_t esi;        // +12
    uint32_t edi;        // +16
    uint32_t eip;        // +20
    uint32_t sehHead;    // +24 (saved Windows x86 TEB FS:[0] SEH chain head)
    uint8_t active;      // +28
    uint8_t pad0;        // +29
    uint16_t fpuCw;      // +30 (saved x87 FPU control word for fninit/fldcw recovery)
    DWORD faultCode;     // +32
    uintptr_t faultAddr; // +36
    uintptr_t faultEip;  // +40
};
static_assert(offsetof(VehRecovery, ebp) == 0, "VehRecovery::ebp offset mismatch");
static_assert(offsetof(VehRecovery, esp) == 4, "VehRecovery::esp offset mismatch");
static_assert(offsetof(VehRecovery, ebx) == 8, "VehRecovery::ebx offset mismatch");
static_assert(offsetof(VehRecovery, esi) == 12, "VehRecovery::esi offset mismatch");
static_assert(offsetof(VehRecovery, edi) == 16, "VehRecovery::edi offset mismatch");
static_assert(offsetof(VehRecovery, eip) == 20, "VehRecovery::eip offset mismatch");
static_assert(offsetof(VehRecovery, sehHead) == 24, "VehRecovery::sehHead offset mismatch");
static_assert(offsetof(VehRecovery, active) == 28, "VehRecovery::active offset mismatch");
static_assert(offsetof(VehRecovery, fpuCw) == 30, "VehRecovery::fpuCw offset mismatch");

static VehRecovery g_vehRec{};
static DWORD g_vehGuardTid = 0;
static PVOID g_vehHandle = nullptr;
enum BreakerState : int32_t {
    kBreakerClosed = 0,
    kBreakerCooldown = 1,
    kBreakerTripped = 2,
};
static std::atomic<int32_t> g_breakerState{kBreakerClosed};
static std::atomic<int64_t> g_breakerCooldownUntilQpc{0};
static std::atomic<int32_t> g_faultTotalCount{0};
static std::atomic<int32_t> g_consecutiveTrips{0};
static std::atomic<int64_t> g_processStartQpc{0};
static std::atomic<bool> g_healthDirty{false};
static uint32_t g_roundCacheEpoch = 1;

static WinLock g_healthLock;
struct RecorderHealthState {
    std::string mapName;
    std::string serverName;
    int32_t roundNumber = 0;
    bool recording = false;
    bool stopped = false;
    uint32_t roundsSaved = 0;
    std::string lastSavedUtc;
    std::string lastSavedFile;
    std::string lastFaultUtc;
    std::string lastFaultSite;
    DWORD lastFaultCode = 0;
    uintptr_t lastFaultEip = 0;
    uintptr_t lastFaultAddr = 0;
    int64_t lastFaultQpc = 0;
    int64_t lastTripQpc = 0;
    int64_t lastCleanRoundQpc = 0;
    std::deque<int64_t> recentFaultQpcs;
};
static RecorderHealthState g_health;

static std::string FormatUtcIsoNow() {
    SYSTEMTIME st{};
    GetSystemTime(&st);
    char buf[32] = {};
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02uT%02u:%02u:%02uZ",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

static void SignalHealthWrite();
static void WriteHealthJsonToDisk();

extern "C" int __cdecl InvokeWithVehGuard(void (*fn)(void*), void* arg, VehRecovery* rec);

__asm__(
    ".section .text\n"
    ".globl _InvokeWithVehGuard\n"
    "_InvokeWithVehGuard:\n"
    "    push ebp\n"
    "    mov ebp, esp\n"
    "    push ebx\n"
    "    push esi\n"
    "    push edi\n"
    "    mov eax, [ebp + 8]\n"
    "    mov ecx, [ebp + 12]\n"
    "    mov edx, [ebp + 16]\n"
    "    mov [edx + 0], ebp\n"
    "    mov [edx + 4], esp\n"
    "    mov [edx + 8], ebx\n"
    "    mov [edx + 12], esi\n"
    "    mov [edx + 16], edi\n"
    "    mov dword ptr [edx + 20], offset _InvokeWithVehGuard_Recover\n"
    "    mov ebx, dword ptr fs:[0]\n"
    "    mov [edx + 24], ebx\n"
    "    mov ebx, [edx + 8]\n"
    "    fnstcw word ptr [edx + 30]\n"
    "    mov byte ptr [edx + 28], 1\n"
    "    push ecx\n"
    "    call eax\n"
    "    add esp, 4\n"
    "    mov edx, [ebp + 16]\n"
    "    mov byte ptr [edx + 28], 0\n"
    "    mov eax, 1\n"
    "    pop edi\n"
    "    pop esi\n"
    "    pop ebx\n"
    "    pop ebp\n"
    "    ret\n"
    "_InvokeWithVehGuard_Recover:\n"
    "    cld\n"
    "    fninit\n"
    "    mov edx, [ebp + 16]\n"
    "    fldcw word ptr [edx + 30]\n"
    "    mov ecx, [edx + 24]\n"
    "    mov dword ptr fs:[0], ecx\n"
    "    xor eax, eax\n"
    "    pop edi\n"
    "    pop esi\n"
    "    pop ebx\n"
    "    pop ebp\n"
    "    ret\n"
);

static LONG CALLBACK RecorderVehHandler(PEXCEPTION_POINTERS ep) {
    if (!ep || !ep->ExceptionRecord || !ep->ContextRecord) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (!g_vehRec.active || GetCurrentThreadId() != g_vehGuardTid) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    // Stack grows downward on x86: any fault genuinely inside fn(arg) MUST have Esp <= g_vehRec.esp.
    // If an earlier unhandled SEH/C++ exception unwound past _InvokeWithVehGuard, disarm immediately
    // so we can NEVER longjmp back to a dead stack frame.
    if (ep->ContextRecord->Esp > g_vehRec.esp) {
        g_vehRec.active = 0;
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION &&
        code != EXCEPTION_INT_DIVIDE_BY_ZERO &&
        code != EXCEPTION_ARRAY_BOUNDS_EXCEEDED &&
        code != EXCEPTION_DATATYPE_MISALIGNMENT &&
        code != EXCEPTION_ILLEGAL_INSTRUCTION) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    g_vehRec.active = 0;
    g_vehRec.faultCode = code;
    g_vehRec.faultEip = static_cast<uintptr_t>(ep->ContextRecord->Eip);
    g_vehRec.faultAddr = (ep->ExceptionRecord->NumberParameters >= 2)
        ? static_cast<uintptr_t>(ep->ExceptionRecord->ExceptionInformation[1])
        : 0u;

    ep->ContextRecord->Ebp = g_vehRec.ebp;
    ep->ContextRecord->Esp = g_vehRec.esp;
    ep->ContextRecord->Ebx = g_vehRec.ebx;
    ep->ContextRecord->Esi = g_vehRec.esi;
    ep->ContextRecord->Edi = g_vehRec.edi;
    ep->ContextRecord->Eip = g_vehRec.eip;
    return EXCEPTION_CONTINUE_EXECUTION;
}

// ============================================================================
// Logging (Instance-Isolated, Thread-Safe)
// ============================================================================
static WinLock g_logLock;
static FILE* g_logFile = nullptr;
static int64_t g_logWrittenBytes = 0;
static constexpr int64_t kMaxLogRotateBytes = 10LL * 1024LL * 1024LL; // 10 MB log rotation for 24/7 servers

static void RecLog(const char* fmt, ...) {
    if (!g_cfg.logToFile) return;
    WinLockGuard lk(g_logLock);
    std::wstring logDir = ResolvePathRelativeToWorkDir(g_cfg.logDir);
    std::wstring logPath = logDir + L"\\Swat4ReplayRec_" +
        (g_cfg.instanceKey.empty() ? L"Default" : g_cfg.instanceKey) + L".log";
    if (g_logFile && g_logWrittenBytes >= kMaxLogRotateBytes) {
        std::fflush(g_logFile);
        std::fclose(g_logFile);
        g_logFile = nullptr;
        g_logWrittenBytes = 0;
        std::wstring rotPath = logPath + L".1";
        MoveFileExW(logPath.c_str(), rotPath.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    if (!g_logFile) {
        EnsureDirectoryTreeW(logDir);
        g_logFile = _wfopen(logPath.c_str(), L"ab");
        if (g_logFile) {
            std::fseek(g_logFile, 0, SEEK_END);
            const long sz = std::ftell(g_logFile);
            g_logWrittenBytes = (sz > 0) ? sz : 0;
        }
    }
    if (!g_logFile) return;

    SYSTEMTIME st{};
    GetLocalTime(&st);
    int n1 = std::fprintf(g_logFile, "[%02u:%02u:%02u.%03u] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list ap;
    va_start(ap, fmt);
    int n2 = std::vfprintf(g_logFile, fmt, ap);
    va_end(ap);
    std::fputc('\n', g_logFile);
    if (n1 > 0) g_logWrittenBytes += n1;
    if (n2 > 0) g_logWrittenBytes += n2 + 1;
    std::fflush(g_logFile);
}

static void AppendAlertLog(const char* severity, const char* fmt, ...) {
    WinLockGuard lk(g_logLock);
    std::wstring logDir = ResolvePathRelativeToWorkDir(g_cfg.logDir);
    EnsureDirectoryTreeW(logDir);
    std::wstring alertPath = logDir + L"\\ALERT_Swat4ReplayRec_" +
        (g_cfg.instanceKey.empty() ? L"Default" : g_cfg.instanceKey) + L".log";
    FILE* fp = _wfopen(alertPath.c_str(), L"ab");
    if (!fp) return;
    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::fprintf(fp, "[%04u-%02u-%02u %02u:%02u:%02u.%03u] [%s] [PID=%lu] ",
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                 severity ? severity : "WARN", static_cast<unsigned long>(GetCurrentProcessId()));
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(fp, fmt, ap);
    va_end(ap);
    std::fputc('\n', fp);
    std::fclose(fp);
}

static void CloseLog() {
    WinLockGuard lk(g_logLock);
    if (g_logFile) {
        std::fflush(g_logFile);
        std::fclose(g_logFile);
        g_logFile = nullptr;
    }
}

static int64_t g_qpcFreq = 0;

static inline int64_t QpcNow() noexcept {
    LARGE_INTEGER li{};
    QueryPerformanceCounter(&li);
    return li.QuadPart;
}

static inline int64_t QpcUs(int64_t deltaTicks) noexcept {
    if (deltaTicks <= 0) return 0;
    if (g_qpcFreq <= 0) {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        g_qpcFreq = (f.QuadPart > 0) ? f.QuadPart : 10000000LL;
    }
    return (deltaTicks * 1000000LL) / g_qpcFreq;
}

static inline int64_t QpcFromSec(int64_t sec) noexcept {
    if (g_qpcFreq <= 0) {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        g_qpcFreq = (f.QuadPart > 0) ? f.QuadPart : 10000000LL;
    }
    return sec * g_qpcFreq;
}

// Short-lived per-scan readable memory region cache (active ONLY inside pure read-only reflection walks;
// NEVER spans across engine callbacks, and unconditionally cleared on VEH fault recovery!).
struct ReadableRegionEntry {
    uintptr_t base = 0;
    uintptr_t end = 0;
};
static constexpr int kReadRegionCacheCap = 64;
static ReadableRegionEntry g_readRegionCache[kReadRegionCacheCap];
static int g_readRegionCount = 0;
static int g_readRegionCursor = 0;
static int g_readRegionDepth = 0;

static inline void ResetReadableRegionCache() noexcept {
    g_readRegionDepth = 0;
    g_readRegionCount = 0;
    g_readRegionCursor = 0;
}

struct ScopedReadableRegionCache {
    ScopedReadableRegionCache() noexcept {
        if (g_readRegionDepth++ == 0) {
            g_readRegionCount = 0;
            g_readRegionCursor = 0;
        }
    }
    ~ScopedReadableRegionCache() noexcept {
        if (--g_readRegionDepth <= 0) {
            ResetReadableRegionCache();
        }
    }
};

static constexpr int32_t kSmGuardSlotCount = 3; // 0=LineCheck(Zero), 1=LineCheck(Extent), 2=PointCheck
static constexpr int32_t kMaxSmDepth = 256;
static constexpr int32_t kMaxSmVisits = 8192;

static int32_t g_smCheckDepth[kSmGuardSlotCount] = {};
static int32_t g_smCheckVisits[kSmGuardSlotCount] = {};
static inline void ResetSmCheckCounters() noexcept {
    for (int i = 0; i < kSmGuardSlotCount; ++i) {
        g_smCheckDepth[i] = 0;
        g_smCheckVisits[i] = 0;
    }
}
static int32_t g_activeTaserCaptureDepth = 0;
static AActor* g_activeTaserVictim = nullptr;
static int32_t g_activeDoorRpcDepth = 0;
static AActor* g_activeDoorRpcPawn = nullptr;

template <typename Fn>
static bool GuardedRun(const char* site, Fn&& fn) {
    if (g_breakerState.load(std::memory_order_acquire) != kBreakerClosed) return false;
    g_vehGuardTid = GetCurrentThreadId();
    const int savedReadRegionDepth = g_readRegionDepth;
    const int savedLockDepth = GetThreadHeldLockDepth();
    auto thunk = [](void* p) {
        (*static_cast<Fn*>(p))();
    };
    const int ok = InvokeWithVehGuard(thunk, &fn, &g_vehRec);
    if (!ok) {
        // VEH longjmp bypasses RAII destructors -> unconditionally unwind any leaked WinLocks & reset caches!
        UnwindThreadHeldLocksTo(savedLockDepth);
        ResetReadableRegionCache();
        ResetSmCheckCounters();
        const int64_t nowQpc = QpcNow();
        ++g_roundCacheEpoch; // Always invalidate UClass*/UFunction* caches after any fault!
        const int32_t total = g_faultTotalCount.fetch_add(1, std::memory_order_relaxed) + 1;
        int32_t faults5s = 0;
        int32_t faults60s = 0;
        int32_t trips = 0;
        int32_t cooldownSec = 0;
        int32_t newState = kBreakerClosed;
        {
            WinLockGuard lk(g_healthLock);
            g_health.recentFaultQpcs.push_back(nowQpc);
            while (!g_health.recentFaultQpcs.empty() && QpcUs(nowQpc - g_health.recentFaultQpcs.front()) > 60000000LL) {
                g_health.recentFaultQpcs.pop_front();
            }
            faults60s = static_cast<int32_t>(g_health.recentFaultQpcs.size());
            for (int64_t q : g_health.recentFaultQpcs) {
                if (QpcUs(nowQpc - q) <= 5000000LL) ++faults5s;
            }
            g_health.lastFaultUtc = FormatUtcIsoNow();
            g_health.lastFaultSite = site ? site : "unknown";
            g_health.lastFaultCode = g_vehRec.faultCode;
            g_health.lastFaultEip = g_vehRec.faultEip;
            g_health.lastFaultAddr = g_vehRec.faultAddr;
            g_health.lastFaultQpc = nowQpc;

            if (faults5s >= 3 || faults60s >= 6) {
                const bool freshTrip = (g_health.lastTripQpc == 0 || QpcUs(nowQpc - g_health.lastTripQpc) > 10000000LL);
                trips = freshTrip
                    ? (g_consecutiveTrips.fetch_add(1, std::memory_order_relaxed) + 1)
                    : g_consecutiveTrips.load(std::memory_order_relaxed);
                g_health.lastTripQpc = nowQpc;
                if (trips >= 3) {
                    newState = kBreakerTripped;
                    cooldownSec = 1800; // 30-min auto-probe (or map change after 5 min)
                } else {
                    newState = kBreakerCooldown;
                    cooldownSec = (trips == 1) ? 15 : 60;
                }
            }
        }
        if (newState == kBreakerTripped) {
            g_breakerCooldownUntilQpc.store(nowQpc + QpcFromSec(cooldownSec), std::memory_order_release);
            g_breakerState.store(kBreakerTripped, std::memory_order_release);
            RecLog("CIRCUIT BREAKER TRIPPED at %s: exc=0x%08lX eip=0x%08X addr=0x%08X (5s=%d 60s=%d trips=%d total=%d) -> paused safely (server unaffected; auto-probe in %ds or on map change)",
                   site, static_cast<unsigned long>(g_vehRec.faultCode),
                   static_cast<unsigned>(g_vehRec.faultEip),
                   static_cast<unsigned>(g_vehRec.faultAddr), faults5s, faults60s, trips, total, cooldownSec);
            AppendAlertLog("CRITICAL", "CIRCUIT BREAKER TRIPPED at %s: exc=0x%08lX eip=0x%08X addr=0x%08X (5s=%d 60s=%d trips=%d total=%d) auto-probe=%ds",
                           site, static_cast<unsigned long>(g_vehRec.faultCode),
                           static_cast<unsigned>(g_vehRec.faultEip),
                           static_cast<unsigned>(g_vehRec.faultAddr), faults5s, faults60s, trips, total, cooldownSec);
        } else if (newState == kBreakerCooldown) {
            g_breakerCooldownUntilQpc.store(nowQpc + QpcFromSec(cooldownSec), std::memory_order_release);
            g_breakerState.store(kBreakerCooldown, std::memory_order_release);
            RecLog("BREAKER COOLDOWN (%ds) at %s: exc=0x%08lX eip=0x%08X addr=0x%08X (5s=%d 60s=%d trips=%d total=%d) -> will auto-recover after cooldown or map change",
                   cooldownSec, site, static_cast<unsigned long>(g_vehRec.faultCode),
                   static_cast<unsigned>(g_vehRec.faultEip),
                   static_cast<unsigned>(g_vehRec.faultAddr), faults5s, faults60s, trips, total);
            AppendAlertLog("ERROR", "BREAKER COOLDOWN (%ds) at %s: exc=0x%08lX eip=0x%08X addr=0x%08X (5s=%d 60s=%d trips=%d total=%d)",
                           cooldownSec, site, static_cast<unsigned long>(g_vehRec.faultCode),
                           static_cast<unsigned>(g_vehRec.faultEip),
                           static_cast<unsigned>(g_vehRec.faultAddr), faults5s, faults60s, trips, total);
        } else {
            RecLog("RECOVERED transient fault at %s: exc=0x%08lX eip=0x%08X addr=0x%08X (5s=%d/3 60s=%d/6 total=%d) -> resetting caches & continuing",
                   site, static_cast<unsigned long>(g_vehRec.faultCode),
                   static_cast<unsigned>(g_vehRec.faultEip),
                   static_cast<unsigned>(g_vehRec.faultAddr), faults5s, faults60s, total);
            AppendAlertLog("WARN", "TRANSIENT FAULT RECOVERED at %s: exc=0x%08lX eip=0x%08X addr=0x%08X (5s=%d/3 60s=%d/6 total=%d)",
                           site, static_cast<unsigned long>(g_vehRec.faultCode),
                           static_cast<unsigned>(g_vehRec.faultEip),
                           static_cast<unsigned>(g_vehRec.faultAddr), faults5s, faults60s, total);
        }
        SignalHealthWrite();
        return false;
    }
    if (savedReadRegionDepth == 0 && g_readRegionDepth != 0) {
        ResetReadableRegionCache();
    }
    return true;
}

// ============================================================================
// Safe Memory & Detour Helpers
// ============================================================================
static inline bool IsValidPtr(const void* p) noexcept {
    const uintptr_t v = reinterpret_cast<uintptr_t>(p);
    return v >= 0x10000u && v < 0xFFFE0000u;
}

// UE2 32-bit object identity packing: pairs the 32-bit heap pointer with its unique UObject::Name.Index
// so recycled heap addresses in FMallocWindows NEVER alias onto a prior destroyed actor/object!
static inline uint64_t PackActorIdentity(const void* ptr, int32_t nameIdx) noexcept {
    return (static_cast<uint64_t>(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(ptr))) << 32) |
           static_cast<uint32_t>(nameIdx);
}

static inline bool SameUe2ObjIdentity(const void* curPtr, UClass* curCls, int32_t curNameIdx,
                                      const void* prevPtr, UClass* prevCls, int32_t prevNameIdx) noexcept {
    if (!curPtr || curPtr != prevPtr) return false;
    if (prevCls && curCls && curCls != prevCls) return false;
    if (prevNameIdx >= 0 && curNameIdx >= 0 && curNameIdx != prevNameIdx) return false;
    return true;
}

static bool IsReadableRange(const void* ptr, size_t bytes) noexcept {
    if (!IsValidPtr(ptr) || bytes == 0) return false;
    const uintptr_t start = reinterpret_cast<uintptr_t>(ptr);
    const uintptr_t end = start + bytes;
    if (end < start) return false;
    if (g_readRegionDepth > 0) {
        for (int i = 0; i < g_readRegionCount; ++i) {
            if (start >= g_readRegionCache[i].base && end <= g_readRegionCache[i].end) {
                return true;
            }
        }
    }
    uintptr_t cur = start;
    uintptr_t firstRegionBase = 0;
    uintptr_t firstRegionEnd = 0;
    int regionSteps = 0;
    while (cur < end) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(cur), &mbi, sizeof(mbi)) == 0) return false;
        if (mbi.State != MEM_COMMIT) return false;
        const DWORD prot = mbi.Protect & 0xFFu;
        const bool readable = (prot == PAGE_READONLY || prot == PAGE_READWRITE ||
                               prot == PAGE_WRITECOPY || prot == PAGE_EXECUTE_READ ||
                               prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY);
        if (!readable || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) return false;
        const uintptr_t regionBase = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const uintptr_t regionEnd = regionBase + mbi.RegionSize;
        if (regionEnd <= cur) return false;
        if (regionSteps == 0) {
            firstRegionBase = regionBase;
            firstRegionEnd = regionEnd;
        }
        ++regionSteps;
        cur = regionEnd;
    }
    if (g_readRegionDepth > 0 && regionSteps == 1 && firstRegionEnd > firstRegionBase) {
        if (g_readRegionCount < kReadRegionCacheCap) {
            g_readRegionCache[g_readRegionCount++] = {firstRegionBase, firstRegionEnd};
        } else {
            g_readRegionCache[g_readRegionCursor] = {firstRegionBase, firstRegionEnd};
            g_readRegionCursor = (g_readRegionCursor + 1) % kReadRegionCacheCap;
        }
    }
    return true;
}

static inline void* ReadPtr(const void* base, int32_t offset) noexcept {
    if (!IsValidPtr(base) || offset < 0) return nullptr;
    void* val = nullptr;
    std::memcpy(&val, static_cast<const uint8_t*>(base) + offset, sizeof(val));
    return val;
}

static inline uint8_t ReadByte(const void* base, int32_t offset) noexcept {
    if (!IsValidPtr(base) || offset < 0) return 0;
    return *(static_cast<const uint8_t*>(base) + offset);
}

static inline int32_t ReadInt32(const void* base, int32_t offset) noexcept {
    int32_t v = 0;
    if (!IsValidPtr(base) || offset < 0) return 0;
    std::memcpy(&v, static_cast<const uint8_t*>(base) + offset, sizeof(v));
    return v;
}

static inline float ReadFloat(const void* base, int32_t offset) noexcept {
    float v = 0.0f;
    if (!IsValidPtr(base) || offset < 0) return 0.0f;
    std::memcpy(&v, static_cast<const uint8_t*>(base) + offset, sizeof(v));
    return std::isfinite(v) ? v : 0.0f;
}

static inline float JsonF(float v) noexcept {
    return (std::isfinite(v) && v != 0.0f) ? v : 0.0f;
}

static inline FVector ReadVec(const void* base, int32_t offset) noexcept {
    FVector v{0.0f, 0.0f, 0.0f};
    if (!IsValidPtr(base) || offset < 0) return v;
    std::memcpy(&v, static_cast<const uint8_t*>(base) + offset, sizeof(v));
    if (!std::isfinite(v.X)) v.X = 0.0f;
    if (!std::isfinite(v.Y)) v.Y = 0.0f;
    if (!std::isfinite(v.Z)) v.Z = 0.0f;
    return v;
}

static inline FRotator ReadRot(const void* base, int32_t offset) noexcept {
    FRotator r{0, 0, 0};
    if (!IsValidPtr(base) || offset < 0) return r;
    std::memcpy(&r, static_cast<const uint8_t*>(base) + offset, sizeof(r));
    return r;
}

static inline bool ReadBoolProp(const void* base, int32_t offset, uint32_t mask) noexcept {
    if (!IsValidPtr(base) || offset < 0 || mask == 0) return false;
    uint32_t bits = 0;
    std::memcpy(&bits, static_cast<const uint8_t*>(base) + offset, sizeof(bits));
    return (bits & mask) != 0;
}

static std::string ReadFStringProp(const void* obj, int32_t offset) {
    if (!IsValidPtr(obj) || offset < 0) return {};
    FString fs{};
    std::memcpy(&fs, static_cast<const uint8_t*>(obj) + offset, sizeof(fs));
    if (!IsValidPtr(fs.Data) || fs.ArrayNum <= 1 || fs.ArrayNum > 512 || fs.ArrayMax < fs.ArrayNum) return {};
    const size_t chars = static_cast<size_t>(fs.ArrayNum - 1);
    if (!IsReadableRange(fs.Data, chars * sizeof(wchar_t))) return {};
    std::wstring w(fs.Data, chars);
    while (!w.empty() && w.back() == L'\0') w.pop_back();
    return WideToUtf8(w);
}

// Decode UE2 FString handling genuine UTF-16LE, UTF-8-in-ANSI-INI, and GBK/CP_ACP-widened INI strings,
// then strip SWAT4 color/style markup ([c=RRGGBB], [\c], [b], [\b], [u], [\u], [i], [\i]).
static std::string StripUe2FormatTags(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ) {
        if (raw[i] == '[') {
            size_t close = raw.find(']', i + 1);
            if (close != std::string::npos && (close - i) <= 12) {
                std::string tag = raw.substr(i + 1, close - i - 1);
                for (char& ch : tag) {
                    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
                }
                const bool isFmtTag =
                    (tag == "b" || tag == "\\b" || tag == "/b" ||
                     tag == "u" || tag == "\\u" || tag == "/u" ||
                     tag == "i" || tag == "\\i" || tag == "/i" ||
                     tag == "\\c" || tag == "/c" ||
                     (tag.size() >= 3 && tag[0] == 'c' && tag[1] == '='));
                if (isFmtTag) {
                    i = close + 1;
                    continue;
                }
            }
        }
        const unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c >= 0x20 || c >= 0x80) out.push_back(raw[i]);
        else if (c == '\t') out.push_back(' ');
        ++i;
    }
    size_t s = 0;
    while (s < out.size() && out[s] == ' ') ++s;
    size_t e = out.size();
    while (e > s && out[e - 1] == ' ') --e;
    return out.substr(s, e - s);
}

static std::string ReadUe2FStringSmartUtf8(const void* obj, int32_t offset) {
    if (!IsValidPtr(obj) || offset < 0) return {};
    FString fs{};
    std::memcpy(&fs, static_cast<const uint8_t*>(obj) + offset, sizeof(fs));
    if (!IsValidPtr(fs.Data) || fs.ArrayNum <= 1 || fs.ArrayNum > 512 || fs.ArrayMax < fs.ArrayNum) return {};
    const size_t chars = static_cast<size_t>(fs.ArrayNum - 1);
    if (!IsReadableRange(fs.Data, chars * sizeof(wchar_t))) return {};
    std::wstring w(fs.Data, chars);
    while (!w.empty() && w.back() == L'\0') w.pop_back();
    if (w.empty()) return {};

    bool hasHighByte = false;
    bool hasWideAbove255 = false;
    for (wchar_t ch : w) {
        if (ch > 0x00FF) { hasWideAbove255 = true; break; }
        if (ch >= 0x0080) hasHighByte = true;
    }
    if (hasHighByte && !hasWideAbove255) {
        // UE2 often widens raw ANSI/UTF-8 INI bytes 0x80..0xFF directly into 0x0080..0x00FF wchar_t.
        std::string rawBytes;
        rawBytes.reserve(w.size());
        for (wchar_t ch : w) rawBytes.push_back(static_cast<char>(ch & 0xFF));
        const int u8Len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, rawBytes.data(),
                                              static_cast<int>(rawBytes.size()), nullptr, 0);
        if (u8Len > 0) {
            return rawBytes;
        }
        const int acpLen = MultiByteToWideChar(CP_ACP, 0, rawBytes.data(),
                                               static_cast<int>(rawBytes.size()), nullptr, 0);
        if (acpLen > 0) {
            std::wstring fixed(static_cast<size_t>(acpLen), L'\0');
            MultiByteToWideChar(CP_ACP, 0, rawBytes.data(), static_cast<int>(rawBytes.size()), &fixed[0], acpLen);
            return WideToUtf8(fixed);
        }
    }
    return WideToUtf8(w);
}

static std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20) out += ' ';
        else out.push_back(static_cast<char>(c));
    }
    return out;
}

struct DetourPatch {
    uint8_t* target = nullptr;
    uint8_t savedBytes[8] = {};
    bool active = false;
};

static bool InstallChainedJmpDetour(DetourPatch& patch, uint8_t* target, void* detourFn, void*& outPrevTarget) {
    if (!target || !detourFn || target[0] != 0xE9) return false;
    int32_t oldRel = 0;
    std::memcpy(&oldRel, target + 1, sizeof(oldRel));
    uint8_t* prevTarget = target + 5 + oldRel;
    if (!IsValidPtr(prevTarget)) return false;

    std::memcpy(patch.savedBytes, target, 5);
    // Publish original target BEFORE atomically patching rel32 so concurrent calls on the main thread
    // immediately observe the valid original function pointer!
    outPrevTarget = prevTarget;
    MemoryBarrier();

    DWORD oldProt = 0;
    if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &oldProt)) return false;
    int32_t newRel = static_cast<int32_t>(static_cast<uint8_t*>(detourFn) - (target + 5));
    InterlockedExchange(reinterpret_cast<volatile LONG*>(target + 1), static_cast<LONG>(newRel));
    DWORD dummy = 0;
    VirtualProtect(target, 5, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, 5);

    patch.target = target;
    patch.active = true;
    return true;
}

static void RemoveDetour(DetourPatch& patch) {
    if (!patch.active || !patch.target) return;
    DWORD oldProt = 0;
    if (VirtualProtect(patch.target, 5, PAGE_EXECUTE_READWRITE, &oldProt)) {
        int32_t oldRel = 0;
        std::memcpy(&oldRel, patch.savedBytes + 1, sizeof(oldRel));
        InterlockedExchange(reinterpret_cast<volatile LONG*>(patch.target + 1), static_cast<LONG>(oldRel));
        DWORD dummy = 0;
        VirtualProtect(patch.target, 5, oldProt, &dummy);
        FlushInstructionCache(GetCurrentProcess(), patch.target, 5);
    }
    patch.active = false;
    patch.target = nullptr;
}

// ============================================================================
// UE2 Engine Exports & Runtime Reflection Cache
// ============================================================================
static WinLock g_hookLock;
static std::atomic<bool> g_hooksInstalled{false};

static FnLevelTick g_origLevelTick = nullptr;
static FnProcessEvent g_origProcessEvent = nullptr;
static FnFarMoveActor g_origFarMoveActor = nullptr;
static FnGetName g_fnGetName = nullptr;
static FnGetOuter g_fnGetOuter = nullptr;
static FnGetClass g_fnGetClass = nullptr;
static FnIsA g_fnIsA = nullptr;
static FnStaticClass g_fnUPropertyStaticClass = nullptr;
static FnStaticClass g_fnUBoolPropertyStaticClass = nullptr;
static FnFNameSafeString g_fnFNameSafeString = nullptr;
static FnFNameGetMaxNames g_fnFNameGetMaxNames = nullptr;
static FnSingleLineCheck g_fnSingleLineCheck = nullptr;
static FnUModelPointRegion g_fnPointRegion = nullptr;
static FnStaticClass g_fnMoverStaticClass = nullptr;
static FnPrimitiveGetRenderBBox g_fnSmGetRenderBBox = nullptr;
static FnPrimitiveGetRenderBBox g_fnModelGetRenderBBox = nullptr;
static bool g_rwoUsesSameZone = false; // Auto-detected from loaded RWOSupport.u (true in SEF-FRTE/FRTE2, false in Vanilla/TSS/FR/SEF_FR/SAS)
static bool g_flashUsesIndoorRadius = false; // Auto-detected from loaded SwatEquipment.u (true in FR/SEF_FR/FRTE/FRTE2 with vCeilingChkr, false in Vanilla/TSS/SAS)

static DetourPatch g_patchLevelTick;
static DetourPatch g_patchProcessEvent;
static DetourPatch g_patchFarMoveActor;
static DetourPatch g_patchSmCheckNodes[kSmGuardSlotCount];
static FnStaticMeshCheckNode g_origSmCheckNodes[kSmGuardSlotCount] = {};
static int32_t g_smCollisionNodesOff = -1;
static DWORD g_gameThreadId = 0;
static std::atomic<uint64_t> g_smCycleGuardsHit{0};
static std::atomic<uint64_t> g_smCycleGuardsHitBySlot[kSmGuardSlotCount] = {};

static bool IsAddressInModuleRec(HMODULE mod, const void* addr) noexcept {
    if (!mod || !addr) return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(mod);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
        reinterpret_cast<const uint8_t*>(mod) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    const uintptr_t base = reinterpret_cast<uintptr_t>(mod);
    const uintptr_t p = reinterpret_cast<uintptr_t>(addr);
    return p >= base && p < base + nt->OptionalHeader.SizeOfImage;
}

static uint8_t* ResolveLocalJumpThunkRec(HMODULE mod, void* addr) noexcept {
    uint8_t* p = static_cast<uint8_t*>(addr);
    for (int hop = 0; hop < 4 && IsAddressInModuleRec(mod, p); ++hop) {
        if (p[0] == 0xE9) {
            int32_t rel = 0;
            std::memcpy(&rel, p + 1, sizeof(rel));
            uint8_t* next = p + 5 + rel;
            if (!IsAddressInModuleRec(mod, next)) break;
            p = next;
        } else {
            break;
        }
    }
    return p;
}

static const char* SmGuardSlotName(int slot) noexcept {
    switch (slot) {
        case 0: return "LineCheck(Zero)";
        case 1: return "LineCheck(Extent)";
        case 2: return "PointCheck";
        default: return "Unknown";
    }
}

template <int Slot>
static int32_t __attribute__((thiscall)) DetourStaticMeshCheckNodeT(void* checkObj, uint32_t nodeIdx) {
    if (g_gameThreadId != 0 && GetCurrentThreadId() != g_gameThreadId) {
        return g_origSmCheckNodes[Slot](checkObj, nodeIdx);
    }
    int32_t& depth = g_smCheckDepth[Slot];
    int32_t& visits = g_smCheckVisits[Slot];
    if (depth <= 0) {
        depth = 0;
        visits = 0;
    }
    // Guard against corrupted cyclic StaticMesh collision BSP trees in custom maps
    // (UE2 stores FStaticMeshCollisionNode child indices as uint16_t; >65535 nodes wrap into a cycle
    // and overflow the 1MB thread stack inside Engine.dll across LineCheck(Zero), LineCheck(Extent), and PointCheck).
    if (depth >= kMaxSmDepth || visits >= kMaxSmVisits) {
        const uint64_t slotHits = g_smCycleGuardsHitBySlot[Slot].fetch_add(1, std::memory_order_relaxed) + 1;
        g_smCycleGuardsHit.fetch_add(1, std::memory_order_relaxed);
        if (slotHits == 1) {
            RecLog("SmCycleGuard[%s] intercepted corrupted cyclic StaticMesh collision tree (depth=%d visits=%d) — prevented stack overflow!",
                   SmGuardSlotName(Slot), depth, visits);
        }
        return 0; // Base-case "no hit on this branch"
    }
    const uint16_t n16 = static_cast<uint16_t>(nodeIdx & 0xFFFFu);
    if (n16 != 0xFFFFu && g_smCollisionNodesOff > 0 && IsValidPtr(checkObj)) {
        void* mesh = ReadPtr(checkObj, 0x08);
        if (IsValidPtr(mesh)) {
            void* data = ReadPtr(mesh, g_smCollisionNodesOff);
            const int32_t num = ReadInt32(mesh, g_smCollisionNodesOff + 4);
            if (!IsValidPtr(data) || num <= 0 || static_cast<int32_t>(n16) >= num) {
                const uint64_t slotHits = g_smCycleGuardsHitBySlot[Slot].fetch_add(1, std::memory_order_relaxed) + 1;
                g_smCycleGuardsHit.fetch_add(1, std::memory_order_relaxed);
                if (slotHits == 1) {
                    RecLog("SmCycleGuard[%s] intercepted out-of-bounds StaticMesh node index (node=%u num=%d) — prevented access violation!",
                           SmGuardSlotName(Slot), static_cast<unsigned>(n16), num);
                }
                return 0;
            }
        }
    }
    ++depth;
    ++visits;
    const int32_t res = g_origSmCheckNodes[Slot](checkObj, nodeIdx);
    if (depth > 0) --depth;
    return res;
}

static bool ValidateStaticMeshCheckNodeThunkRec(HMODULE hEngine, uint8_t* calleeThunk, int32_t& outNodesOff) noexcept {
    if (!calleeThunk || !IsAddressInModuleRec(hEngine, calleeThunk) || calleeThunk[0] != 0xE9) return false;
    uint8_t* realFn = ResolveLocalJumpThunkRec(hEngine, calleeThunk);
    if (!realFn || !IsAddressInModuleRec(hEngine, realFn)) return false;

    // Coexistence with winmm.dll (Swat4MapScan) or another plugin that already chained onto this Engine.dll ILT thunk:
    // If calleeThunk's 0xE9 jump already points outside Engine.dll into valid code, ResolveLocalJumpThunkRec stops at calleeThunk.
    if (realFn == calleeThunk) {
        int32_t rel = 0;
        std::memcpy(&rel, calleeThunk + 1, sizeof(rel));
        uint8_t* extTarget = calleeThunk + 5 + rel;
        if (IsValidPtr(extTarget) && !IsAddressInModuleRec(hEngine, extTarget)) {
            outNodesOff = -1; // Will be populated from the other unpatched sibling CheckNode slots (0x11C)
            return true;
        }
        return false;
    }

    // Invariant 1: 16-bit INDEX_NONE (0xFFFF) check near function prologue (`66 81 F8..FF FF FF`)
    bool hasIdxNoneCheck = false;
    for (size_t i = 0; i + 5 <= 64 && IsAddressInModuleRec(hEngine, realFn + i + 4); ++i) {
        if (realFn[i] == 0x66 && realFn[i + 1] == 0x81 &&
            realFn[i + 2] >= 0xF8 && realFn[i + 2] <= 0xFF &&
            realFn[i + 3] == 0xFF && realFn[i + 4] == 0xFF) {
            hasIdxNoneCheck = true;
            break;
        }
    }
    if (!hasIdxNoneCheck) return false;

    // Invariant 2: `[esi+0x08]` (UStaticMesh*) -> `mov edx, [eax + disp32]` (CollisionNodes TArray, 0x11C on Vanilla & TSS)
    int32_t nodesOff = -1;
    for (size_t i = 0; i + 9 <= 128 && IsAddressInModuleRec(hEngine, realFn + i + 8); ++i) {
        if (realFn[i] == 0x8B && realFn[i + 1] == 0x46 && realFn[i + 2] == 0x08 &&
            realFn[i + 3] == 0x8B && realFn[i + 4] == 0x90) {
            int32_t disp = 0;
            std::memcpy(&disp, realFn + i + 5, sizeof(disp));
            if (disp >= 0x40 && disp <= 0x400) {
                nodesOff = disp;
                break;
            }
        }
    }
    if (nodesOff < 0) {
        for (size_t i = 0; i + 6 <= 128 && IsAddressInModuleRec(hEngine, realFn + i + 5); ++i) {
            if (realFn[i] == 0x8B && realFn[i + 1] == 0x90) {
                int32_t disp = 0;
                std::memcpy(&disp, realFn + i + 2, sizeof(disp));
                if (disp >= 0x40 && disp <= 0x400) {
                    nodesOff = disp;
                    break;
                }
            }
        }
    }
    if (nodesOff < 0) return false;

    // Invariant 3: Self-recursive `call rel32` back to `calleeThunk` (or `realFn`) within function body
    bool hasSelfCall = false;
    for (size_t i = 0; i + 5 <= 0x580 && IsAddressInModuleRec(hEngine, realFn + i + 4); ++i) {
        if (i > 16 && realFn[i] == 0xCC && realFn[i + 1] == 0xCC && realFn[i + 2] == 0xCC) break;
        if (realFn[i] == 0xE8) {
            int32_t rel = 0;
            std::memcpy(&rel, realFn + i + 1, sizeof(rel));
            uint8_t* tgt = realFn + i + 5 + rel;
            if (tgt == calleeThunk || tgt == realFn) {
                hasSelfCall = true;
                break;
            }
        }
    }
    if (!hasSelfCall) return false;

    outNodesOff = nodesOff;
    return true;
}

static uint8_t* FindStaticMeshCheckNodeThunkInFnRec(HMODULE hEngine, uint8_t* realCaller, size_t maxScan,
                                                    bool expectEhStateStore,
                                                    uint8_t* const* alreadyFound, int alreadyCount,
                                                    int32_t& outNodesOff) noexcept {
    if (!realCaller || !IsAddressInModuleRec(hEngine, realCaller)) return nullptr;
    const size_t patLen = expectEhStateStore ? 13u : 9u;
    for (size_t i = 0; i + patLen <= maxScan && IsAddressInModuleRec(hEngine, realCaller + i + patLen - 1); ++i) {
        if (i > 16 && realCaller[i] == 0xCC && realCaller[i + 1] == 0xCC && realCaller[i + 2] == 0xCC) break;
        if (realCaller[i] != 0x6A || realCaller[i + 1] != 0x00 ||
            realCaller[i + 2] != 0x8B || realCaller[i + 3] != 0xC8) {
            continue;
        }
        size_t callOff = 0;
        if (!expectEhStateStore) {
            if (realCaller[i + 4] != 0xE8) continue;
            callOff = i + 4;
        } else {
            // `C6 45 FC xx E8 rel32` (MSVC EH state byte store between `mov ecx, eax` and `call CheckNodeThunk`)
            if (realCaller[i + 4] != 0xC6 || realCaller[i + 5] != 0x45 || realCaller[i + 6] != 0xFC ||
                realCaller[i + 8] != 0xE8) {
                continue;
            }
            callOff = i + 8;
        }
        int32_t rel = 0;
        std::memcpy(&rel, realCaller + callOff + 1, sizeof(rel));
        uint8_t* callee = realCaller + callOff + 5 + rel;
        bool dup = false;
        for (int k = 0; k < alreadyCount; ++k) {
            if (alreadyFound[k] == callee) { dup = true; break; }
        }
        if (dup) continue;
        int32_t nodesOff = -1;
        if (ValidateStaticMeshCheckNodeThunkRec(hEngine, callee, nodesOff)) {
            outNodesOff = nodesOff;
            return callee;
        }
    }
    return nullptr;
}

static void InstallStaticMeshCycleGuardRec(HMODULE hEngine) {
    if (!hEngine) return;
    if (g_patchSmCheckNodes[0].active || g_patchSmCheckNodes[1].active || g_patchSmCheckNodes[2].active) return;

    // Engine.dll has 3 distinct recursive FStaticMeshCollisionNode::CheckNode ILT thunks in both Vanilla 1.1 & TSS:
    //   Slot 0: UStaticMesh::LineCheck (Zero-Extent ray: bullets, AI LOS, grenade/flash occlusion, recorder traces)
    //   Slot 1: UStaticMesh::LineCheck (Non-Zero Extent box sweep: player/AI movement cylinders, doors, physics)
    //   Slot 2: UStaticMesh::PointCheck (spawn/overlap box tests)
    // All 3 share identical `__thiscall (this=checkObj, uint16_t nodeIdx)` / `ret 4` ABI, `[checkObj+0x08]=UStaticMesh*`,
    // and `[mesh+0x11C]=CollisionNodes`, routing both entry and recursive calls through 5-byte `0xE9` ILT thunks.
    uint8_t* thunks[kSmGuardSlotCount] = {};
    int foundCount = 0;
    uint8_t* foundList[kSmGuardSlotCount] = {};
    int32_t discoveredOff = -1;

    auto registerCandidate = [&](int slot, uint8_t* thunk, int32_t nodesOff) {
        if (!thunk) return;
        thunks[slot] = thunk;
        foundList[foundCount++] = thunk;
        if (discoveredOff < 0) discoveredOff = nodesOff;
    };

    if (void* procSmLC = reinterpret_cast<void*>(
            GetProcAddress(hEngine, "?LineCheck@UStaticMesh@@UAEHAAUFCheckResult@@PAVAActor@@ABVFVector@@22KK@Z"))) {
        uint8_t* realSmLC = ResolveLocalJumpThunkRec(hEngine, procSmLC);
        if (realSmLC && IsAddressInModuleRec(hEngine, realSmLC)) {
            int32_t off0 = -1;
            uint8_t* t0 = FindStaticMeshCheckNodeThunkInFnRec(hEngine, realSmLC, 0x400, false, foundList, foundCount, off0);
            if (!t0) t0 = FindStaticMeshCheckNodeThunkInFnRec(hEngine, realSmLC, 0x400, true, foundList, foundCount, off0);
            registerCandidate(0, t0, off0);

            int32_t off1 = -1;
            uint8_t* t1 = FindStaticMeshCheckNodeThunkInFnRec(hEngine, realSmLC, 0x400, true, foundList, foundCount, off1);
            if (!t1) t1 = FindStaticMeshCheckNodeThunkInFnRec(hEngine, realSmLC, 0x400, false, foundList, foundCount, off1);
            registerCandidate(1, t1, off1);
        }
    }

    if (void* procSmPC = reinterpret_cast<void*>(
            GetProcAddress(hEngine, "?PointCheck@UStaticMesh@@UAEHAAUFCheckResult@@PAVAActor@@ABVFVector@@2K@Z"))) {
        uint8_t* realSmPC = ResolveLocalJumpThunkRec(hEngine, procSmPC);
        if (realSmPC && IsAddressInModuleRec(hEngine, realSmPC)) {
            int32_t off2 = -1;
            uint8_t* t2 = FindStaticMeshCheckNodeThunkInFnRec(hEngine, realSmPC, 0x200, true, foundList, foundCount, off2);
            if (!t2) t2 = FindStaticMeshCheckNodeThunkInFnRec(hEngine, realSmPC, 0x200, false, foundList, foundCount, off2);
            registerCandidate(2, t2, off2);
        }
    }

    g_smCollisionNodesOff = (discoveredOff > 0) ? discoveredOff : 0x11C;

    void* const detours[kSmGuardSlotCount] = {
        reinterpret_cast<void*>(&DetourStaticMeshCheckNodeT<0>),
        reinterpret_cast<void*>(&DetourStaticMeshCheckNodeT<1>),
        reinterpret_cast<void*>(&DetourStaticMeshCheckNodeT<2>),
    };
    for (int i = 0; i < kSmGuardSlotCount; ++i) {
        if (!thunks[i]) continue;
        InstallChainedJmpDetour(g_patchSmCheckNodes[i], thunks[i], detours[i],
                                *reinterpret_cast<void**>(&g_origSmCheckNodes[i]));
    }
}

static UObject* SafeGetOuter(const UObject* obj) noexcept {
    if (!IsValidPtr(obj)) return nullptr;
    if (g_fnGetOuter) return g_fnGetOuter(obj);
    return static_cast<UObject*>(ReadPtr(obj, kOff_UObject_Outer));
}

// Bounds-checked UE2 UObject::GetName replacement!
// Core.dll::UObject::GetName (0x10116890) blindly executes `mov eax,[ecx+0x20]; mov eax,[FName::Names + eax*4]`,
// which access-violates if a stale/GC'd/non-UObject pointer carries an out-of-range FName index!
static inline const wchar_t* SafeGetNameW(const UObject* obj) noexcept {
    if (!IsValidPtr(obj)) return nullptr;
    const int32_t nameIdx = ReadInt32(obj, 0x20);
    if (nameIdx < 0) return nullptr;
    if (g_fnFNameGetMaxNames) {
        const int32_t maxN = g_fnFNameGetMaxNames();
        if (maxN <= 0 || nameIdx >= maxN) return nullptr;
    } else if (nameIdx > 500000) {
        return nullptr;
    }
    if (g_fnFNameSafeString) {
        const wchar_t* w = g_fnFNameSafeString(nameIdx);
        return IsValidPtr(w) ? w : nullptr;
    }
    return g_fnGetName ? g_fnGetName(obj) : nullptr;
}

static std::string GetObjNameUtf8(const UObject* obj) {
    const wchar_t* w = SafeGetNameW(obj);
    return w ? WideToUtf8(std::wstring(w)) : std::string{};
}

static std::string GetClassNameUtf8(const UClass* cls) {
    const wchar_t* w = SafeGetNameW(reinterpret_cast<const UObject*>(cls));
    return w ? WideToUtf8(std::wstring(w)) : std::string{};
}

static std::string ReadFNameProp(const void* obj, int32_t offset) {
    if (!IsValidPtr(obj) || offset < 0 || !g_fnFNameSafeString) return {};
    const int32_t idx = ReadInt32(obj, offset);
    if (idx <= 0) return {};
    if (g_fnFNameGetMaxNames) {
        const int32_t maxN = g_fnFNameGetMaxNames();
        if (maxN <= 0 || idx >= maxN) return {};
    } else if (idx > 500000) {
        return {};
    }
    const wchar_t* w = g_fnFNameSafeString(idx);
    if (!IsValidPtr(w)) return {};
    std::string s = WideToUtf8(std::wstring(w));
    if (s == "None" || s == "none") return {};
    return s;
}

static bool ContainsAsciiI(const std::string& hay, const char* needle) noexcept {
    if (!needle || !needle[0]) return false;
    const size_t nlen = std::strlen(needle);
    if (hay.size() < nlen) return false;
    auto lo = [](char c) -> char { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c; };
    for (size_t i = 0; i + nlen <= hay.size(); ++i) {
        bool ok = true;
        for (size_t j = 0; j < nlen; ++j) {
            if (lo(hay[i + j]) != lo(needle[j])) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

static bool ContainsAsciiIW(const std::string& hay, const wchar_t* needleW) noexcept {
    if (!needleW || !needleW[0]) return false;
    size_t nlen = 0;
    while (needleW[nlen] != 0) ++nlen;
    if (hay.size() < nlen) return false;
    auto loA = [](char c) -> char { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c; };
    auto loW = [](wchar_t c) -> char {
        const wchar_t lw = (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c + 32) : c;
        return static_cast<char>(lw & 0xFF);
    };
    for (size_t i = 0; i + nlen <= hay.size(); ++i) {
        bool ok = true;
        for (size_t j = 0; j < nlen; ++j) {
            if (loA(hay[i + j]) != loW(needleW[j])) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

static bool ClassInheritsNameI(UClass* cls, const wchar_t* targetName) noexcept {
    if (!IsValidPtr(cls) || !targetName) return false;
    UClass* cur = cls;
    for (int depth = 0; depth < 32 && IsValidPtr(cur); ++depth) {
        const wchar_t* nm = SafeGetNameW(reinterpret_cast<const UObject*>(cur));
        if (!nm) return false;
        if (_wcsicmp(nm, targetName) == 0) return true;
        cur = static_cast<UClass*>(ReadPtr(cur, kOff_UField_SuperField));
    }
    return false;
}

[[maybe_unused]] static bool ClassNameContainsI(UClass* cls, const wchar_t* needle) noexcept {
    if (!IsValidPtr(cls) || !needle) return false;
    const wchar_t* nm = SafeGetNameW(reinterpret_cast<const UObject*>(cls));
    if (!nm) return false;
    std::string h = WideToUtf8(std::wstring(nm));
    std::string n = WideToUtf8(std::wstring(needle));
    return ContainsAsciiI(h, n.c_str());
}

static bool FindPropertyInClass(UClass* cls, const wchar_t* propName, int32_t& outOffset,
                                uint32_t* outBitMask = nullptr,
                                int32_t* outArrayDim = nullptr, int32_t* outElemSize = nullptr) {
    if (!IsValidPtr(cls) || !propName) return false;
    ScopedReadableRegionCache readCacheGuard;
    UClass* propStaticCls = g_fnUPropertyStaticClass ? g_fnUPropertyStaticClass() : nullptr;
    UClass* boolStaticCls = g_fnUBoolPropertyStaticClass ? g_fnUBoolPropertyStaticClass() : nullptr;

    UClass* curCls = cls;
    for (int depth = 0; depth < 32 && IsValidPtr(curCls); ++depth) {
        if (!IsReadableRange(curCls, 0x48)) break;
        void* field = ReadPtr(curCls, kOff_UStruct_Children);
        for (int guard = 0; guard < 1024 && IsValidPtr(field); ++guard) {
            if (!IsReadableRange(field, 0x58)) break;
            const wchar_t* nm = SafeGetNameW(reinterpret_cast<const UObject*>(field));
            if (nm && _wcsicmp(nm, propName) == 0) {
                bool isProp = true;
                if (g_fnIsA && IsValidPtr(propStaticCls)) {
                    isProp = (g_fnIsA(reinterpret_cast<const UObject*>(field), propStaticCls) != 0);
                }
                if (isProp) {
                    const int32_t off = ReadInt32(field, kOff_UProperty_Offset);
                    if (off >= 0 && off < 0x10000) {
                        outOffset = off;
                        if (outArrayDim) *outArrayDim = ReadInt32(field, kOff_UProperty_ArrayDim);
                        if (outElemSize) *outElemSize = ReadInt32(field, kOff_UProperty_ElementSize);
                        if (outBitMask) {
                            *outBitMask = 0;
                            if (g_fnIsA && IsValidPtr(boolStaticCls) &&
                                g_fnIsA(reinterpret_cast<const UObject*>(field), boolStaticCls) != 0 &&
                                IsReadableRange(field, 0x78)) {
                                *outBitMask = static_cast<uint32_t>(ReadInt32(field, kOff_UBoolProperty_BitMask));
                            }
                        }
                        return true;
                    }
                }
            }
            field = ReadPtr(field, kOff_UField_Next);
        }
        curCls = static_cast<UClass*>(ReadPtr(curCls, kOff_UField_SuperField));
    }
    return false;
}

[[maybe_unused]] static UFunction* FindUFunctionInClass(UClass* cls, const wchar_t* fnName) {
    if (!IsValidPtr(cls) || !fnName) return nullptr;
    ScopedReadableRegionCache readCacheGuard;
    UClass* curCls = cls;
    for (int depth = 0; depth < 32 && IsValidPtr(curCls); ++depth) {
        if (!IsReadableRange(curCls, 0x48)) break;
        void* field = ReadPtr(curCls, kOff_UStruct_Children);
        for (int guard = 0; guard < 1024 && IsValidPtr(field); ++guard) {
            if (!IsReadableRange(field, 0x48)) break;
            const wchar_t* nm = SafeGetNameW(reinterpret_cast<const UObject*>(field));
            if (nm && _wcsicmp(nm, fnName) == 0) {
                UClass* fcls = g_fnGetClass ? g_fnGetClass(reinterpret_cast<const UObject*>(field)) : nullptr;
                if (IsValidPtr(fcls) && ClassInheritsNameI(fcls, L"Function")) {
                    return static_cast<UFunction*>(field);
                }
            }
            field = ReadPtr(field, kOff_UField_Next);
        }
        curCls = static_cast<UClass*>(ReadPtr(curCls, kOff_UField_SuperField));
    }
    return nullptr;
}

static bool CallBoolUFunc(UObject* obj, UFunction* fn, bool& outVal) {
    if (!IsValidPtr(obj) || !IsValidPtr(fn) || !g_origProcessEvent) return false;
    struct { uint32_t ret; uint8_t pad[48]; } parms{};
    g_origProcessEvent(obj, fn, &parms, nullptr);
    outVal = (parms.ret != 0);
    return true;
}

static bool CallIntUFunc(UObject* obj, UFunction* fn, int32_t& outVal) {
    if (!IsValidPtr(obj) || !IsValidPtr(fn) || !g_origProcessEvent) return false;
    struct { int32_t ret; uint8_t pad[48]; } parms{};
    g_origProcessEvent(obj, fn, &parms, nullptr);
    outVal = parms.ret;
    return true;
}

static bool CallFloatUFunc(UObject* obj, UFunction* fn, float& outVal) {
    if (!IsValidPtr(obj) || !IsValidPtr(fn) || !g_origProcessEvent) return false;
    struct { float ret; uint8_t pad[48]; } parms{};
    g_origProcessEvent(obj, fn, &parms, nullptr);
    if (!std::isfinite(parms.ret)) return false;
    outVal = parms.ret;
    return true;
}

static bool CallPtrUFunc(UObject* obj, UFunction* fn, void*& outVal) {
    if (!IsValidPtr(obj) || !IsValidPtr(fn) || !g_origProcessEvent) return false;
    struct { void* ret; uint8_t pad[48]; } parms{};
    g_origProcessEvent(obj, fn, &parms, nullptr);
    outVal = parms.ret;
    return true;
}

// Per-UClass cached property & function table (zero reflection walk on hot path!)
struct ClassOffsets {
    bool probed = false;
    // Classification
    bool isDoor = false;
    bool isDoubleDoor = false;
    bool isDoorHelper = false;
    bool isSwatPlayer = false;
    bool isCoopPlayer = false;
    bool isSwatTeamPlayer = false;
    bool isSuspectPlayer = false;
    bool isTeamCoopBlue = false;
    bool isTeamCoopRed = false;
    bool isTeamCoopSuspects = false;
    bool isTeamPvpSwat = false;
    bool isTeamPvpSuspects = false;
    bool isSwatEnemy = false;
    bool isSwatEnemyExtend = false;  // FRTE/SEF SwatEnemyExtend (excludes SwatZombie from uof/udf)
    bool isFriendlyEnemyNpc = false; // FRTE2 friendly NPCs extending SwatEnemy: SwatPolice, SwatLabGuard, SwatLabMember
    bool isSwatPolice = false;
    bool isSwatLabGuard = false;
    bool isSwatLabMember = false;
    bool isSwatHostage = false;
    bool isSwatOfficer = false;
    bool isEmtRecord = false;        // FRTE2 FRTEEMTRecord (EMT evacuation terminal state actor)
    bool isSwatWeaponFR = false;     // FRTE2 SwatWeaponFR (AI backward-shot cancellation guard in TraceFire)
    bool isOfficerBlue1 = false;
    bool isOfficerBlue2 = false;
    bool isOfficerRed1 = false;
    bool isOfficerRed2 = false;
    bool isSniperPawn = false;
    bool isSniperRifle = false;
    bool isTaserClass = false;
    bool isMeleeTaserEquip = false;
    bool isShieldEquip = false;
    bool isHandsActor = false;
    bool isProjectile = false;
    bool isBomb = false;
    bool isBoobyTrap = false;
    bool isBoobyTrapDoor = false;
    bool isBoobyTrapWorld = false;
    bool isTriggerVolume = false;
    bool isReactionDmgRad = false;
    bool isActionKillAll = false;
    bool isScript = false;
    bool isActionMoveDoor = false;
    bool isActionSetProp = false;
    bool isVipGoal = false;
    bool isItemGoal = false;
    bool isBriefcase = false;
    bool isThrownWeapon = false;
    bool isDeployedWedge = false;
    bool isDeployedC2 = false;
    bool isReactiveWorldObj = false;
    bool isWorldEvidence = false;
    bool isWieldEvidence = false;
    bool isEquipModel = false;
    bool isEventReportTOC = false;
    bool isEventEvSecured = false;
    bool isEventPawnDamaged = false;
    bool isEventPawnIncap = false;
    bool isEventPawnDied = false;
    bool isEventPawnTased = false;
    bool isEventPawnArrested = false;
    bool isProcedure = false;
    bool isSpeechAction = false;
    bool isController = false;
    bool isPlayerController = false;
    bool isPRI = false;
    bool isLessLethal = false;
    bool isBeanbagWeapon = false;
    bool isAmmo = false;
    bool isDoorModel = false;
    bool isMover = false;
    bool isShotgun = false;
    bool isQualifiedUse = false;
    bool isToolkit = false;
    bool isC2Equip = false;
    bool isWedgeEquip = false;
    bool isCuffsEquip = false;
    bool isHealEquip = false;
    std::string className;
    std::string gadgetKind; // "flash","ninebang","gas","smoke","frag","rpg","suicide_vest","sting","baton","lightstick","pepper_spray","pepper_ball","taser","c2","wedge","breach","gl",""

    // Actor common
    int32_t offLoc = -1, offRot = -1, offVel = -1, offOwner = -1, offInstigator = -1, offLevel = -1, offXLevel = -1;
    int32_t offBase = -1, offAttachmentBone = -1;
    int32_t offLabel = -1, offTriggeredBy = -1;
    int32_t offStaticMesh = -1, offLifeSpan = -1, offRegion = -1;
    int32_t offBrush = -1, offDrawScale = -1, offDrawScale3D = -1, offPrePivot = -1, offRotRate = -1;
    int32_t offTag = -1, offEvent = -1;
    int32_t offOctreeCenter = -1, offOctreeRadii = -1, offColRadius = -1, offColHeight = -1;
    int32_t offDeleteMe = -1; uint32_t maskDeleteMe = 0;
    int32_t offHidden = -1; uint32_t maskHidden = 0;
    int32_t offCollideActors = -1; uint32_t maskCollideActors = 0;
    int32_t offBlockActors = -1; uint32_t maskBlockActors = 0;
    int32_t offBlockPlayers = -1; uint32_t maskBlockPlayers = 0;
    int32_t offInterpolating = -1; uint32_t maskInterpolating = 0;

    // Engine.Mover
    int32_t offBasePos = -1, offBaseRot = -1, offKeyPos = -1, offKeyRot = -1;
    int32_t offNumKeys = -1, offKeyNum = -1, offMoveTime = -1, offStayOpenTime = -1;
    int32_t offMoverSavedTrigger = -1;
    int32_t offMoverDmgTrig = -1; uint32_t maskMoverDmgTrig = 0;
    int32_t offMoverTrigOnce = -1; uint32_t maskMoverTrigOnce = 0;
    int32_t offMoverOpening = -1; uint32_t maskMoverOpening = 0;
    int32_t offMoverClosed = -1; uint32_t maskMoverClosed = 0;

    // LevelInfo
    int32_t offTitle = -1, offNetMode = -1, offTimeSeconds = -1, offGRI = -1, offGame = -1, offPauser = -1, offLevelRepo = -1;
    int32_t offCurrentServerSettings = -1;
    int32_t offLevelChange = -1; uint32_t maskLevelChange = 0; // LevelInfo.bLevelChange (FRTE2 PreLevelChangeCleanup obj garbage safety guard)
    int32_t offIsCoopServer = -1; uint32_t maskIsCoopServer = 0;
    int32_t offIsPlayingCoop = -1; uint32_t maskIsPlayingCoop = 0;
    int32_t offPlayersOnly = -1; uint32_t maskPlayersOnly = 0;
    // FRTE2 FRTEEMTRecord
    int32_t offEmtTargetPawn = -1, offEmtCleanupMode = -1, offEmtEventName = -1;
    int32_t offEmtEvacuated = -1; uint32_t maskEmtEvacuated = 0;
    // GRI / ServerSettings / GameInfo / SwatRepo / Procedures (pure-memory ROE polling!)
    int32_t offServerName = -1;
    int32_t offRoundTime = -1;
    int32_t offObjNames = -1, offObjStatus = -1, offObjHidden = -1;
    int32_t offTimedObjIdx = -1, offSpecialTime = -1, offDiffusedBombs = -1, offTotalBombs = -1;
    int32_t offWaiting = -1; uint32_t maskWaiting = 0;
    int32_t offGameMode = -1, offRepo = -1, offGameGRI = -1;
    int32_t offSgGoalAchieved = -1; uint32_t maskSgGoalAchieved = 0;
    int32_t offRepoProcedures = -1, offProceduresList = -1;
    int32_t offProcArr = -1, offProcNumInf = -1;
    int32_t offProcAnyoneDmg = -1; uint32_t maskProcAnyoneDmg = 0;
    std::string procRoeCode;
    int32_t offAlreadyEnded = -1; uint32_t maskAlreadyEnded = 0;
    int32_t offGuiConfig = -1, offSwatGameState = -1;
    int32_t offNetRoundInProg = -1; uint32_t maskNetRoundInProg = 0;

    // Pawn / SwatPawn / SwatPlayer / NetPlayer
    int32_t offHealth = -1, offPRI = -1, offLoadOut = -1, offTeamNum = -1, offArrestedBy = -1;
    int32_t offController = -1, offEyeHeight = -1, offBaseEyeHeight = -1, offLastAimRot = -1, offAnimAimRot = -1;
    int32_t offCrouched = -1; uint32_t maskCrouched = 0;
    int32_t offIsWalking = -1; uint32_t maskIsWalking = 0;
    int32_t offArrested = -1; uint32_t maskArrested = 0;
    int32_t offArrestedOnFloor = -1; uint32_t maskArrestedOnFloor = 0;
    int32_t offBeingArrested = -1; uint32_t maskBeingArrested = 0;
    int32_t offFlash = -1; uint32_t maskFlash = 0;
    int32_t offGas = -1; uint32_t maskGas = 0;
    int32_t offPepper = -1; uint32_t maskPepper = 0;
    int32_t offStung = -1; uint32_t maskStung = 0;
    int32_t offTased = -1; uint32_t maskTased = 0;
    int32_t offStunC2 = -1; uint32_t maskStunC2 = 0;
    int32_t offVipBool = -1; uint32_t maskVipBool = 0;
    int32_t offHasItem = -1; uint32_t maskHasItem = 0;
    int32_t offReportedToTOC = -1; uint32_t maskReportedToTOC = 0;
    int32_t offIsCompliant = -1; uint32_t maskIsCompliant = 0;
    int32_t offIsIncapacitated = -1; uint32_t maskIsIncapacitated = 0;
    int32_t offEnemyThreat = -1; uint32_t maskEnemyThreat = 0;
    int32_t offControllerPawn = -1;
    int32_t offActionPawn = -1;
    int32_t offCurrentWeaponTarget = -1; // SwatAI.CurrentWeaponTarget (FRTE2 FRTEGetAimTarget for SwatWeaponFR::TraceFire guard)
    // FRTE2 / SEF MP SwatPlayer Given* slots (used by GivenEquipmentFromPawn in Dedicated/Listen MP COOP)
    int32_t offGivenFlashbangs = -1, offGivenGas = -1, offGivenStinger = -1;
    int32_t offGivenC2 = -1, offGivenWedge = -1, offGivenPepperSpray = -1;
    int32_t offCurrentState = -1; // SwatEnemy(0=Unaware,1=Suspicious,2=Aware,3=Flee) / SwatHostage(0=Unaware,1=Aware)
    int32_t offPrimaryWep = -1, offBackupWep = -1;
    int32_t offOfficerFriendlyName = -1;
    int32_t offSniperName = -1, offSniperRifle = -1, offSniperInitRot = -1;
    int32_t offSniperReloading = -1; uint32_t maskSniperReloading = 0;
    int32_t offThrowHeldTime = -1;
    int32_t offLeanState = -1, offLeanLockedYaw = -1, offLeanAlpha = -1, offLWS = -1, offLwsRollRate = -1;
    int32_t offShoulderLook = -1; uint32_t maskShoulderLook = 0;
    int32_t offItemHolder = -1; // SmashAndGrabItemBase.Holder
    // SwatAI / SwatAICharacter live non-lethal stun tracking (zero ProcessEvent overhead!)
    int32_t offAiCommander = -1;
    int32_t offLastTimeFlash = -1, offFlashDur = -1;
    int32_t offLastTimeGas = -1, offGasDur = -1;
    int32_t offLastTimePepper = -1, offPepperDur = -1;
    int32_t offLastTimeStung = -1, offStungDur = -1;
    int32_t offLastTimeTased = -1, offTasedDur = -1;
    int32_t offLastTimeC2 = -1, offC2Dur = -1;
    // Tyrion AI_Goal & CommanderAction stun goals (works identically for SwatOfficer, SwatEnemy, and SwatHostage!)
    int32_t offGoalAction = -1;
    int32_t offGoalDeleted = -1; uint32_t maskGoalDeleted = 0;
    int32_t offGoalFailed = -1; uint32_t maskGoalFailed = 0;
    int32_t offGoalAchieved = -1; uint32_t maskGoalAchieved = 0;
    int32_t offStungIsMelee = -1; uint32_t maskStungIsMelee = 0;
    int32_t offStungGrenade = -1;
    int32_t offLastStingWeapon = -1; // SwatPlayer.LastStingWeapon (enum: 4 == MeleeAttack)
    int32_t offHitEvent = -1; uint32_t maskHitEvent = 0; // FR/SEF_FR/FRTE SwatPlayer.HitEvent (hit-punch/shake reusing LastStungTime)
    int32_t offCmdFlashGoal = -1, offCmdGasGoal = -1, offCmdPepperGoal = -1;
    int32_t offCmdStungGoal = -1, offCmdTasedGoal = -1, offCmdC2Goal = -1;
    // SwatAI speech state + SwatGamePlayerController.ComplianceTimer -> Engine.Timer (pure-memory CO-OP shout detection!)
    int32_t offCurEffectEventName = -1, offCurEffectSeed = -1;
    int32_t offEffectStillPlaying = -1; uint32_t maskEffectStillPlaying = 0;
    int32_t offComplianceTimer = -1;
    int32_t offTimerLastStart = -1;
    int32_t offTimerRunning = -1; uint32_t maskTimerRunning = 0;

    // PRI / TeamInfo
    int32_t offPlayerName = -1, offTeamObj = -1, offTeamIndex = -1, offPlayerId = -1, offSwatPlayerId = -1;
    int32_t offPriVip = -1; uint32_t maskPriVip = 0;
    int32_t offPriLeader = -1; uint32_t maskPriLeader = 0;
    int32_t offPriDead = -1; uint32_t maskPriDead = 0;
    int32_t offPriSpec = -1; uint32_t maskPriSpec = 0;
    int32_t offPriOnlySpec = -1; uint32_t maskPriOnlySpec = 0;

    // LoadOut / Equipment / Ammunition
    bool isClipAmmo = false;
    bool isRoundAmmo = false;
    bool isNoAmmo = false;
    int32_t offPocketEquip = -1;
    int32_t offGivenEquip = -1; // FRTE2 EliteLoadout.GivenEquipment (reclaimed wedges & passed tactical items)
    int32_t offFriendlyName = -1;
    int32_t offWepAmmo = -1;
    int32_t offNextFireTime = -1;
    int32_t offWepRange = -1;
    uint8_t wepRangeKind = 0; // 1=IntProperty (UE2 HandheldEquipment.Range), 2=FloatProperty (custom mod override)
    int32_t offAimError = -1;
    int32_t offStandingAimError = -1;
    int32_t offCanShootThroughGlass = -1; uint32_t maskCanShootThroughGlass = 0;
    int32_t offTaserProbes = -1;
    int32_t taserProbeArrayDim = 0;
    int32_t taserProbeElemSize = 0;
    int32_t offMuzzleVelocity = -1;
    int32_t offPenetratesDoors = -1; uint32_t maskPenetratesDoors = 0;
    int32_t offShotgunPenDoor = -1; uint32_t maskShotgunPenDoor = 0;
    int32_t offWepIsLessLethal = -1; uint32_t maskWepIsLessLethal = 0;
    int32_t offUseBeginTime = -1;
    int32_t offMeleeingStatus = -1;
    int32_t offInterrupted = -1; uint32_t maskInterrupted = 0;
    int32_t offEquipOther = -1;
    int32_t offAvailable = -1; uint32_t maskAvailable = 0;
    int32_t offAvailableCount = -1;
    int32_t offClipRoundsRem = -1;
    int32_t offClipSize = -1;
    int32_t offCurrentClip = -1;
    int32_t offCurrentRounds = -1;
    int32_t offReserveRounds = -1;
    int32_t offShotsPerRound = -1;
    int32_t offProjLauncher = -1;
    int32_t offStunRadius = -1, offDamageRadius = -1, offGasDuration = -1, offDetonatedTime = -1, offLocationThrown = -1;
    int32_t offFuseTime = -1, offTimeThrown = -1, offGasRadius = -1, offExpansionTime = -1;
    int32_t offCloudRadius = -1, offCloudDuration = -1, offGlowLifetime = -1, offMPGlowMult = -1;
    int32_t offWasFired = -1; uint32_t maskWasFired = 0;
    int32_t offBounceCount = -1;
    int32_t offSpawnedOnBounce = -1; uint32_t maskSpawnedOnBounce = 0;
    int32_t offPhysics = -1, offDrawType = -1;
    int32_t offCurrentlyDeployed = -1; uint32_t maskCurrentlyDeployed = 0;
    int32_t offAssociatedDoor = -1;
    int32_t offC2DmgRad = -1, offC2DmgAng = -1, offC2StunRad = -1, offC2StunAng = -1, offC2StunDur = -1, offC2DeployedBy = -1, offC2BackVecOff = -1;

    // Door
    bool brokenDoorInteractive = false; // true on FR/SEF_FR/FRTE (has RemoveDoorFromFrame & CanInteract ignores IsBroken); false on Vanilla/TSS/SAS!
    int32_t offNoDoor = -1; uint32_t maskNoDoor = 0;
    int32_t offDoorIsBroken = -1; uint32_t maskDoorIsBroken = 0;
    int32_t offDoorIsLocked = -1; uint32_t maskDoorIsLocked = 0;
    int32_t offDoorModel = -1, offLeftModel = -1, offRightModel = -1;
    int32_t offDoorCurPos = -1, offDoorPendPos = -1, offDoorDesPos = -1;
    int32_t offDoorMoveReason = -1, offDoorRamDamage = -1;
    int32_t offDeployedWedge = -1, offDeployedC2L = -1, offDeployedC2R = -1;
    int32_t offDoorBoobyTrap = -1;
    int32_t offDoorIsBoobyTrapped = -1; uint32_t maskDoorIsBoobyTrapped = 0;
    int32_t offDoorBoobyTripped = -1; uint32_t maskDoorBoobyTripped = 0;
    int32_t offLastInteractor = -1, offPendingInteractor = -1;

    // BoobyTrap / BombBase / ReactiveWorldObject / TriggerVolume / Scripting.Script
    int32_t offTrapActive = -1; uint32_t maskTrapActive = 0;
    int32_t offTrapDoor = -1;
    int32_t offTrapSpawnedFrom = -1;
    int32_t offSpawnerDoorTag = -1;
    int32_t offTrapAttachSocket = -1;
    int32_t offTrapQualifyTime = -1;
    int32_t offTrapC2Disables = -1; uint32_t maskTrapC2Disables = 0;
    int32_t offTriggeredHandlers = -1, offDamagedHandlers = -1;
    int32_t offGrenadeHandlers = -1, offUsedHandlers = -1, offTimerHandlers = -1, offBumpedHandlers = -1;
    int32_t offRwoBroken = -1; uint32_t maskRwoBroken = 0;
    int32_t offHandlerReactions = -1;
    int32_t offReactionRadius = -1, offReactionDmg = -1, offReactionDropOff = -1;
    int32_t offReactionIntervalTime = -1, offReactionIntervals = -1;
    int32_t offReactionLastExec = -1, offReactionDeltCount = -1;
    int32_t offReactionInstigator = -1, offReactionSource = -1, offReactionAltOrigin = -1;
    int32_t offTvDisabled = -1; uint32_t maskTvDisabled = 0;
    int32_t offTvAlreadyEntered = -1; uint32_t maskTvAlreadyEntered = 0;
    int32_t offScriptEnabled = -1; uint32_t maskScriptEnabled = 0;
    int32_t offScriptMsgClass = -1, offScriptActions = -1;
    int32_t offActDoorLabel = -1;
    int32_t offActSetObj = -1, offActSetProp = -1, offActSetVal = -1;

    // Evidence & Dropped Weapon Model (CO-OP)
    int32_t offEvSecured = -1; uint32_t maskEvSecured = 0;
    int32_t offEvDestroyed = -1; uint32_t maskEvDestroyed = 0;
    int32_t offIsDropped = -1; uint32_t maskIsDropped = 0;
    int32_t offAtRestLoc = -1;
    int32_t offAtRestNotified = -1; uint32_t maskAtRestNotified = 0;
    int32_t offHandheldEquip = -1;

    // UFunctions
    UFunction* fnGetActiveItem = nullptr;
    UFunction* fnIsDead = nullptr;
    UFunction* fnIsIncapacitated = nullptr;
    UFunction* fnIsArrested = nullptr;
    UFunction* fnIsCompliant = nullptr;
    UFunction* fnHasBeenForcedArrested = nullptr;
    UFunction* fnHasFiredWeapon = nullptr;
    UFunction* fnIsNonReportable = nullptr;
    UFunction* fnShouldPlayWalking = nullptr;
    UFunction* fnIsLowerBodyInjured = nullptr;
    UFunction* fnCanBeArrestedNow = nullptr;
    UFunction* fnIsStunned = nullptr;
    UFunction* fnIsFlashbanged = nullptr;
    UFunction* fnIsGassed = nullptr;
    UFunction* fnIsPepperSprayed = nullptr;
    UFunction* fnIsStung = nullptr;
    UFunction* fnIsTased = nullptr;
    UFunction* fnIsStunnedByC2 = nullptr;
    UFunction* fnGetCommanderAction = nullptr;
    UFunction* fnGoalHasCompleted = nullptr;
    UFunction* fnIsInProcessOfThrowing = nullptr;
    UFunction* fnCanThrowPrep = nullptr;
    UFunction* fnGetTeamNumber = nullptr;
    UFunction* fnTeamGetTeamNumber = nullptr;
    UFunction* fnIsBeingUsed = nullptr;
    UFunction* fnCalcQualifyDuration = nullptr;
    UFunction* fnGetQualifyDuration = nullptr;
    UFunction* fnIsAvailable = nullptr;
    UFunction* fnGetAvailableCount = nullptr;
    UFunction* fnRoundsRemaining = nullptr;
    UFunction* fnGetClipCount = nullptr;
    UFunction* fnGetCurrentClip = nullptr;
    UFunction* fnGetMagSizeClip = nullptr;
    UFunction* fnGetReserveRounds = nullptr;
    UFunction* fnGetDoorwayWidth = nullptr;
    UFunction* fnIsEmptyDoorway = nullptr;
    UFunction* fnIsBroken = nullptr;
    UFunction* fnIsOpen = nullptr;
    UFunction* fnIsOpenLeft = nullptr;
    UFunction* fnIsOpenRight = nullptr;
    UFunction* fnIsOpening = nullptr;
    UFunction* fnIsOpeningLeft = nullptr;
    UFunction* fnIsOpeningRight = nullptr;
    UFunction* fnIsClosing = nullptr;
    UFunction* fnIsClosed = nullptr;
    UFunction* fnIsLocked = nullptr;
    UFunction* fnIsWedged = nullptr;
    UFunction* fnCanBeUsedNow = nullptr;
};

static std::unordered_map<UClass*, ClassOffsets> g_clsCache;
static uint32_t g_clsCacheEpoch = 0;

// Per-UClass single-pass own-field cache: each UClass's `Children` linked list is walked ONCE per round
// instead of repeating 40..150 full inheritance walks + VirtualQuery syscalls per class!
struct OwnPropEntry {
    uint64_t hash = 0;
    const wchar_t* nameW = nullptr;
    int32_t offset = -1;
    uint32_t bitMask = 0;
    int32_t arrayDim = 0;
    int32_t elemSize = 0;
    uint8_t numKind = 0; // 1=IntProperty, 2=FloatProperty
};

struct OwnFuncEntry {
    uint64_t hash = 0;
    const wchar_t* nameW = nullptr;
    UFunction* fn = nullptr;
};

struct OwnClassFields {
    UClass* superCls = nullptr;
    const wchar_t* nameW = nullptr;
    uint64_t nameHash = 0;
    std::vector<OwnPropEntry> ownProps;
    std::vector<OwnFuncEntry> ownFuncs;
};

static std::unordered_map<UClass*, OwnClassFields> g_ownFieldCache;
static std::unordered_map<UClass*, bool> g_isFuncClassCache;
static std::unordered_map<UClass*, std::string> g_ammoNameCache;

static void ClearPeNameCache() noexcept;

static inline void ClearAllReflectionCaches() {
    g_clsCache.clear();
    g_ownFieldCache.clear();
    g_isFuncClassCache.clear();
    g_ammoNameCache.clear();
    ClearPeNameCache();
    g_clsCacheEpoch = g_roundCacheEpoch;
}

static inline uint64_t Fnv1aLowerW(const wchar_t* s) noexcept {
    uint64_t h = 14695981039346656037ULL;
    if (!s) return h;
    for (const wchar_t* p = s; *p != 0; ++p) {
        wchar_t c = *p;
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c + 32);
        h ^= static_cast<uint64_t>(static_cast<uint16_t>(c));
        h *= 1099511628211ULL;
    }
    return h;
}

static bool IsFunctionMetaClassCached(UClass* fcls) {
    if (!IsValidPtr(fcls)) return false;
    auto it = g_isFuncClassCache.find(fcls);
    if (it != g_isFuncClassCache.end()) return it->second;
    bool res = false;
    UClass* cur = fcls;
    for (int depth = 0; depth < 32 && IsValidPtr(cur); ++depth) {
        if (!IsReadableRange(cur, 0x48)) break;
        const wchar_t* nm = SafeGetNameW(reinterpret_cast<const UObject*>(cur));
        if (!nm) break;
        if (_wcsicmp(nm, L"Function") == 0) { res = true; break; }
        UClass* next = static_cast<UClass*>(ReadPtr(cur, kOff_UField_SuperField));
        if (next == cur) break;
        cur = next;
    }
    g_isFuncClassCache.emplace(fcls, res);
    return res;
}

static const OwnClassFields* GetOrBuildOwnClassFields(UClass* cls) {
    if (!IsValidPtr(cls)) return nullptr;
    auto it = g_ownFieldCache.find(cls);
    if (it != g_ownFieldCache.end()) return &it->second;
    if (!IsReadableRange(cls, 0x48)) return nullptr;

    OwnClassFields ocf{};
    ocf.superCls = static_cast<UClass*>(ReadPtr(cls, kOff_UField_SuperField));
    ocf.nameW = SafeGetNameW(reinterpret_cast<const UObject*>(cls));
    ocf.nameHash = Fnv1aLowerW(ocf.nameW);

    UClass* propStaticCls = g_fnUPropertyStaticClass ? g_fnUPropertyStaticClass() : nullptr;
    UClass* boolStaticCls = g_fnUBoolPropertyStaticClass ? g_fnUBoolPropertyStaticClass() : nullptr;

    void* field = ReadPtr(cls, kOff_UStruct_Children);
    for (int guard = 0; guard < 1024 && IsValidPtr(field); ++guard) {
        if (!IsReadableRange(field, 0x48)) break;
        const wchar_t* nm = SafeGetNameW(reinterpret_cast<const UObject*>(field));
        if (nm && nm[0] != 0) {
            bool isProp = true;
            if (g_fnIsA && IsValidPtr(propStaticCls)) {
                isProp = (g_fnIsA(reinterpret_cast<const UObject*>(field), propStaticCls) != 0);
            }
            if (isProp && IsReadableRange(field, 0x58)) {
                const int32_t off = ReadInt32(field, kOff_UProperty_Offset);
                if (off >= 0 && off < 0x10000) {
                    OwnPropEntry pe{};
                    pe.hash = Fnv1aLowerW(nm);
                    pe.nameW = nm;
                    pe.offset = off;
                    pe.arrayDim = ReadInt32(field, kOff_UProperty_ArrayDim);
                    pe.elemSize = ReadInt32(field, kOff_UProperty_ElementSize);
                    if (g_fnGetClass) {
                        UClass* pcls = g_fnGetClass(reinterpret_cast<const UObject*>(field));
                        const wchar_t* pclsNm = IsValidPtr(pcls) ? SafeGetNameW(reinterpret_cast<const UObject*>(pcls)) : nullptr;
                        if (pclsNm) {
                            if (_wcsicmp(pclsNm, L"IntProperty") == 0) pe.numKind = 1u;
                            else if (_wcsicmp(pclsNm, L"FloatProperty") == 0) pe.numKind = 2u;
                        }
                    }
                    if (g_fnIsA && IsValidPtr(boolStaticCls) &&
                        g_fnIsA(reinterpret_cast<const UObject*>(field), boolStaticCls) != 0 &&
                        IsReadableRange(field, 0x78)) {
                        pe.bitMask = static_cast<uint32_t>(ReadInt32(field, kOff_UBoolProperty_BitMask));
                    }
                    ocf.ownProps.push_back(pe);
                }
            }
            if ((!isProp || !g_fnIsA || !IsValidPtr(propStaticCls)) && g_fnGetClass) {
                UClass* fcls = g_fnGetClass(reinterpret_cast<const UObject*>(field));
                if (IsValidPtr(fcls) && IsFunctionMetaClassCached(fcls)) {
                    OwnFuncEntry fe{};
                    fe.hash = Fnv1aLowerW(nm);
                    fe.nameW = nm;
                    fe.fn = static_cast<UFunction*>(field);
                    ocf.ownFuncs.push_back(fe);
                }
            }
        }
        field = ReadPtr(field, kOff_UField_Next);
    }

    if (ocf.ownProps.size() > 1) {
        std::stable_sort(ocf.ownProps.begin(), ocf.ownProps.end(),
                         [](const OwnPropEntry& a, const OwnPropEntry& b) { return a.hash < b.hash; });
    }
    if (ocf.ownFuncs.size() > 1) {
        std::stable_sort(ocf.ownFuncs.begin(), ocf.ownFuncs.end(),
                         [](const OwnFuncEntry& a, const OwnFuncEntry& b) { return a.hash < b.hash; });
    }
    auto res = g_ownFieldCache.emplace(cls, std::move(ocf));
    return &res.first->second;
}

static int BuildClassChain(UClass* cls, const OwnClassFields* outChain[32]) {
    int n = 0;
    UClass* cur = cls;
    while (n < 32 && IsValidPtr(cur)) {
        const OwnClassFields* ocf = GetOrBuildOwnClassFields(cur);
        if (!ocf) break;
        outChain[n++] = ocf;
        UClass* next = ocf->superCls;
        if (next == cur) break;
        cur = next;
    }
    return n;
}

static bool ChainInherits(const OwnClassFields* const* chain, int chainLen, const wchar_t* targetName) noexcept {
    if (!targetName || chainLen <= 0) return false;
    const uint64_t h = Fnv1aLowerW(targetName);
    for (int i = 0; i < chainLen; ++i) {
        if (chain[i]->nameHash == h && chain[i]->nameW && _wcsicmp(chain[i]->nameW, targetName) == 0) {
            return true;
        }
    }
    return false;
}

static bool FindPropInChain(const OwnClassFields* const* chain, int chainLen,
                            const wchar_t* propName, int32_t& outOffset,
                            uint32_t* outBitMask = nullptr,
                            int32_t* outArrayDim = nullptr, int32_t* outElemSize = nullptr,
                            uint8_t* outNumKind = nullptr) noexcept {
    if (!propName || chainLen <= 0) return false;
    const uint64_t h = Fnv1aLowerW(propName);
    for (int i = 0; i < chainLen; ++i) {
        const auto& vec = chain[i]->ownProps;
        if (vec.empty()) continue;
        auto it = std::lower_bound(vec.begin(), vec.end(), h,
                                   [](const OwnPropEntry& e, uint64_t target) { return e.hash < target; });
        for (; it != vec.end() && it->hash == h; ++it) {
            if (it->nameW && _wcsicmp(it->nameW, propName) == 0) {
                outOffset = it->offset;
                if (outArrayDim) *outArrayDim = it->arrayDim;
                if (outElemSize) *outElemSize = it->elemSize;
                if (outBitMask) *outBitMask = it->bitMask;
                if (outNumKind) *outNumKind = it->numKind;
                return true;
            }
        }
    }
    return false;
}

static UFunction* FindFuncInChain(const OwnClassFields* const* chain, int chainLen,
                                  const wchar_t* fnName) noexcept {
    if (!fnName || chainLen <= 0) return nullptr;
    const uint64_t h = Fnv1aLowerW(fnName);
    for (int i = 0; i < chainLen; ++i) {
        const auto& vec = chain[i]->ownFuncs;
        if (vec.empty()) continue;
        auto it = std::lower_bound(vec.begin(), vec.end(), h,
                                   [](const OwnFuncEntry& e, uint64_t target) { return e.hash < target; });
        for (; it != vec.end() && it->hash == h; ++it) {
            if (it->nameW && _wcsicmp(it->nameW, fnName) == 0) {
                return it->fn;
            }
        }
    }
    return nullptr;
}

static std::string ClassifyGadgetClass(const std::string& cn) {
    // In SEF-FRTE, SuicideVest & ExplosiveArmor fire HK69GL_RPGGrenadeAmmo -> RPGGrenadeProjectile (MuzzleVelocity=0, FuseTime=0.12)
    // while real RPGLauncher fires RPGL_Ammo -> RPGProjectile (MuzzleVelocity=50000), and RPGGrenade is a thrown Frag Grenade!
    if (ContainsAsciiI(cn, "SuicideVest") || ContainsAsciiI(cn, "ExplosiveArmor") ||
        ContainsAsciiI(cn, "Killself") || ContainsAsciiI(cn, "RPGGrenadeProjectile")) return "suicide_vest";
    if (ContainsAsciiI(cn, "RPGProjectile") || ContainsAsciiI(cn, "RPGLauncher")) return "rpg";
    if (ContainsAsciiI(cn, "RPGGrenade")) return "frag";
    if (ContainsAsciiI(cn, "Ninebang")) return "ninebang";
    if (ContainsAsciiI(cn, "Flashbang") ||
        (ContainsAsciiI(cn, "Flash") && !ContainsAsciiI(cn, "Flashlight") && !ContainsAsciiI(cn, "FlashHider") && !ContainsAsciiI(cn, "FlashSuppressor"))) return "flash";
    if (ContainsAsciiI(cn, "CSBall") || ContainsAsciiI(cn, "PepperBall") || ContainsAsciiI(cn, "Pepper-ball") || ContainsAsciiI(cn, "Paintball")) return "pepper_ball";
    if (ContainsAsciiI(cn, "CSGas") || ContainsAsciiI(cn, "TearGas") || ContainsAsciiI(cn, "GasGrenade") || ContainsAsciiI(cn, "EnemyGas") || ContainsAsciiI(cn, "VIPGrenade")) return "gas";
    if (ContainsAsciiI(cn, "SmokeGrenade") || ContainsAsciiI(cn, "EnemySmoke")) return "smoke";
    if (ContainsAsciiI(cn, "FragGrenade") || ContainsAsciiI(cn, "EnemyFrag")) return "frag";
    if (ContainsAsciiI(cn, "Stingray") || ContainsAsciiI(cn, "Taser") ||
        ContainsAsciiI(cn, "X12SG") || ContainsAsciiI(cn, "X12 Stun") ||
        ContainsAsciiI(cn, "StunShotgun") || ContainsAsciiI(cn, "Stun Shotgun") ||
        ContainsAsciiI(cn, "StunGun") || ContainsAsciiI(cn, "Stun Gun") ||
        ContainsAsciiI(cn, "XREP") || ContainsAsciiI(cn, "X26")) return "taser";
    if (ContainsAsciiI(cn, "StingGrenade") || ContainsAsciiI(cn, "Stinger") || ContainsAsciiI(cn, "EnemySting") || _stricmp(cn.c_str(), "Sting") == 0) return "sting";
    if (ContainsAsciiI(cn, "PepperSpray")) return "pepper_spray";
    if (ContainsAsciiI(cn, "C2Charge") || ContainsAsciiI(cn, "DeployedC2")) return "c2";
    if (ContainsAsciiI(cn, "Wedge")) return "wedge";
    if (ContainsAsciiI(cn, "Breach")) return "breach";
    if (ContainsAsciiI(cn, "GrenadeLauncher") || ContainsAsciiI(cn, "Arwen37") || ContainsAsciiI(cn, "HK69") || ContainsAsciiI(cn, "M320") || ContainsAsciiI(cn, "M203") || ContainsAsciiI(cn, "M79")) return "gl";
    if (ContainsAsciiI(cn, "Baton")) return "baton";
    if (ContainsAsciiI(cn, "Lightstick") || ContainsAsciiI(cn, "Chemlight")) return "lightstick";
    return {};
}

static std::string ClassifyBoobyTrapKind(const std::string& cn) {
    if (ContainsAsciiI(cn, "Alarm")) return "alarm";
    if (ContainsAsciiI(cn, "Flashbang") || ContainsAsciiI(cn, "Flash")) return "flash";
    if (ContainsAsciiI(cn, "Nuke") || ContainsAsciiI(cn, "Laser")) return "nuke";
    if (ContainsAsciiI(cn, "Claymore")) return "claymore";
    if (ContainsAsciiI(cn, "Frag")) return "frag";
    if (ContainsAsciiI(cn, "IED")) return "ied";
    if (ContainsAsciiI(cn, "Bomb")) return "bomb";
    return "explosive";
}

static const ClassOffsets& GetClassOffsets(UClass* cls) {
    if (g_clsCacheEpoch != g_roundCacheEpoch) {
        ClearAllReflectionCaches();
    }
    auto it = g_clsCache.find(cls);
    if (it != g_clsCache.end()) return it->second;

    static const ClassOffsets kEmptyCo{};
    ScopedReadableRegionCache readCacheGuard;
    if (!IsValidPtr(cls) || !IsReadableRange(cls, 0x48)) return kEmptyCo;

    const OwnClassFields* chain[32] = {};
    const int chainLen = BuildClassChain(cls, chain);
    if (chainLen <= 0) return kEmptyCo;

    ClassOffsets co{};
    co.probed = true;
    co.className = (chain[0]->nameW) ? WideToUtf8(std::wstring(chain[0]->nameW)) : std::string{};
    co.gadgetKind = ClassifyGadgetClass(co.className);

    auto inherits = [&](const wchar_t* targetName) noexcept -> bool {
        return ChainInherits(chain, chainLen, targetName);
    };
    auto nameContains = [&](const wchar_t* needleW) noexcept -> bool {
        return ContainsAsciiIW(co.className, needleW);
    };
    auto findProp = [&](const wchar_t* propName, int32_t& outOffset, uint32_t* outBitMask = nullptr,
                        int32_t* outArrayDim = nullptr, int32_t* outElemSize = nullptr,
                        uint8_t* outNumKind = nullptr) noexcept -> bool {
        return FindPropInChain(chain, chainLen, propName, outOffset, outBitMask, outArrayDim, outElemSize, outNumKind);
    };
    auto findFunc = [&](const wchar_t* fnName) noexcept -> UFunction* {
        return FindFuncInChain(chain, chainLen, fnName);
    };
    co.isTaserClass = inherits(L"Taser");
    if (co.isTaserClass) {
        co.gadgetKind = "taser";
        int32_t pOff = -1, pDim = 0, pSz = 0;
        if (findProp(L"probes", pOff, nullptr, &pDim, &pSz) &&
            pOff >= 0 && pDim >= 1 && pDim <= 8 && pSz >= 16 && pSz <= 256) {
            co.offTaserProbes = pOff;
            co.taserProbeArrayDim = pDim;
            co.taserProbeElemSize = pSz;
        }
    }
    co.isShieldEquip = inherits(L"ShieldEquip") || nameContains(L"ShieldEquip");
    co.isHandsActor = inherits(L"Hands");

    co.isDoorHelper = nameContains(L"DoorBuffer") || nameContains(L"AntiPortal");
    co.isDoor = !co.isDoorHelper && (inherits(L"SwatDoor") || inherits(L"Door"));
    co.isDoubleDoor = co.isDoor && (inherits(L"DoubleDoor") || nameContains(L"Double"));
    co.isSwatPlayer = inherits(L"SwatPlayer") || inherits(L"NetPlayer");
    co.isCoopPlayer = co.isSwatPlayer &&
                      inherits(L"NetPlayerCoop") &&
                      !inherits(L"NetPlayerCoopSuspects");
    co.isSwatTeamPlayer = co.isSwatPlayer && inherits(L"NetPlayerTeamA");
    co.isSuspectPlayer = co.isSwatPlayer &&
                         (inherits(L"NetPlayerTeamB") ||
                          inherits(L"NetPlayerCoopSuspects"));
    co.isSwatEnemy = inherits(L"SwatEnemy");
    co.isSwatEnemyExtend = co.isSwatEnemy && !inherits(L"SwatZombie") && !nameContains(L"Zombie");
    co.isSwatPolice = co.isSwatEnemy && inherits(L"SwatPolice");
    co.isSwatLabGuard = co.isSwatEnemy && inherits(L"SwatLabGuard");
    co.isSwatLabMember = co.isSwatEnemy && inherits(L"SwatLabMember");
    co.isFriendlyEnemyNpc = co.isSwatPolice || co.isSwatLabGuard || co.isSwatLabMember;
    co.isSwatHostage = inherits(L"SwatHostage");
    co.isSwatOfficer = inherits(L"SwatOfficer");
    co.isEmtRecord = inherits(L"FRTEEMTRecord");
    co.isSwatWeaponFR = inherits(L"SwatWeaponFR");
    co.isOfficerBlue1 = co.isSwatOfficer && (inherits(L"OfficerBlueOne") || nameContains(L"BlueOne"));
    co.isOfficerBlue2 = co.isSwatOfficer && (inherits(L"OfficerBlueTwo") || nameContains(L"BlueTwo"));
    co.isOfficerRed1 = co.isSwatOfficer && (inherits(L"OfficerRedOne") || nameContains(L"RedOne"));
    co.isOfficerRed2 = co.isSwatOfficer && (inherits(L"OfficerRedTwo") || nameContains(L"RedTwo"));
    co.isSniperPawn = inherits(L"SniperPawn");
    co.isSniperRifle = inherits(L"SierraTeamWeapon") || inherits(L"SniperRifle");
    co.isMeleeTaserEquip = inherits(L"Stingray") || inherits(L"X12SG") ||
                           nameContains(L"Stingray") || nameContains(L"X12SG");
    // Engine.u: SwatProjectile extends Actor (NOT Projectile!); TripleBatonProjectile & CSBallBase extend SwatProjectile directly!
    co.isProjectile = inherits(L"SwatProjectile") ||
                      inherits(L"SwatGrenadeProjectile") ||
                      inherits(L"Projectile") ||
                      inherits(L"LightstickProjectile");
    co.isBomb = inherits(L"BombBase") || nameContains(L"BombBase");
    co.isBoobyTrap = inherits(L"BoobyTrap");
    co.isBoobyTrapDoor = co.isBoobyTrap && inherits(L"BoobyTrap_Door");
    co.isBoobyTrapWorld = co.isBoobyTrap && inherits(L"BoobyTrap_World");
    co.isTriggerVolume = inherits(L"TriggerVolume");
    co.isReactionDmgRad = inherits(L"Reaction_DamageRadius");
    co.isActionKillAll = inherits(L"ActionKillAll");
    co.isScript = inherits(L"Script");
    co.isActionMoveDoor = inherits(L"ActionMoveDoor");
    co.isActionSetProp = inherits(L"ActionSetProperty");
    co.isVipGoal = (inherits(L"VIPGoalBase") || nameContains(L"VIPGoal")) &&
                   !nameContains(L"Roster") && !nameContains(L"Flare") && !nameContains(L"Smoke");
    co.isItemGoal = (inherits(L"ItemGoalBase") || nameContains(L"SmashAndGrabGoal")) &&
                    !nameContains(L"Roster");
    co.isBriefcase = (inherits(L"SmashAndGrabItemBase") || nameContains(L"SmashAndGrabItem")) &&
                     !nameContains(L"Roster");
    co.isThrownWeapon = inherits(L"ThrownWeapon");
    co.isDeployedWedge = inherits(L"DeployedWedgeBase");
    co.isDeployedC2 = inherits(L"DeployedC2ChargeBase");
    co.isReactiveWorldObj = inherits(L"ReactiveWorldObject");
    co.isWorldEvidence = inherits(L"StaticEvidence") ||
                         inherits(L"AnimatedEvidence") ||
                         inherits(L"KarmaEvidence") ||
                         inherits(L"ReactiveEvidence");
    co.isWieldEvidence = inherits(L"WieldableEvidenceEquipment");
    co.isEquipModel = inherits(L"HandheldEquipmentModel");
    co.isEventReportTOC = inherits(L"GameEvent_ReportableReportedToTOC");
    co.isEventEvSecured = inherits(L"GameEvent_EvidenceSecured");
    co.isEventPawnDamaged = inherits(L"GameEvent_PawnDamaged");
    co.isEventPawnIncap = inherits(L"GameEvent_PawnIncapacitated");
    co.isEventPawnDied = inherits(L"GameEvent_PawnDied");
    co.isEventPawnTased = inherits(L"GameEvent_PawnTased");
    co.isEventPawnArrested = inherits(L"GameEvent_PawnArrested");
    co.isProcedure = inherits(L"Procedure");
    co.isSpeechAction = inherits(L"OfficerSpeechManagerAction") || inherits(L"CharacterSpeechManagerAction");
    co.isController = inherits(L"Controller");
    co.isPlayerController = inherits(L"PlayerController");
    co.isPRI = inherits(L"PlayerReplicationInfo");
    co.isBeanbagWeapon =
        !co.isProjectile && !co.isThrownWeapon &&
        co.gadgetKind != "taser" && co.gadgetKind != "pepper_ball" && co.gadgetKind != "pepper_spray" &&
        co.gadgetKind != "baton" && co.gadgetKind != "gl" &&
        (inherits(L"BeanbagShotgunBase") || inherits(L"LessLethalBase") ||
         inherits(L"LLScopeBase") || inherits(L"LLShotgunScopsBase") ||
         nameContains(L"LessLethal") || nameContains(L"Beanbag") ||
         nameContains(L"NonLethal") || nameContains(L"Training"));
    co.isLessLethal =
        co.isBeanbagWeapon ||
        (co.gadgetKind == "taser" || co.gadgetKind == "pepper_ball" || co.gadgetKind == "pepper_spray" ||
         co.gadgetKind == "baton" || co.gadgetKind == "flash" || co.gadgetKind == "ninebang" ||
         co.gadgetKind == "gas" || co.gadgetKind == "smoke" || co.gadgetKind == "sting" ||
         co.gadgetKind == "lightstick") ||
        inherits(L"CSBallLauncher") || inherits(L"Taser") ||
        inherits(L"HK69GrenadeLauncher") || inherits(L"GrenadeLauncherBase") ||
        nameContains(L"Stun") || nameContains(L"Baton") || nameContains(L"Rubber");
    co.isAmmo = inherits(L"Ammunition");
    co.isDoorModel = inherits(L"DoorModel") || inherits(L"DoorAttachment");
    co.isMover = !co.isDoor && inherits(L"Mover");
    const bool endsWithSG =
        (co.className.size() >= 2 &&
         (co.className[co.className.size() - 2] == 'S' || co.className[co.className.size() - 2] == 's') &&
         (co.className[co.className.size() - 1] == 'G' || co.className[co.className.size() - 1] == 'g'));
    co.isShotgun =
        !inherits(L"Taser") && co.gadgetKind != "taser" &&
        (inherits(L"Shotgun") || inherits(L"BeanbagShotgunBase") ||
         inherits(L"LLShotgunScopsBase") || nameContains(L"Shotgun") ||
         nameContains(L"Beanbag") || nameContains(L"Breaching") ||
         (endsWithSG && inherits(L"RoundBasedWeapon")));
    co.isQualifiedUse = inherits(L"QualifiedUseEquipment");
    co.isToolkit = co.isQualifiedUse && (inherits(L"Toolkit") || nameContains(L"Toolkit"));
    co.isC2Equip = co.isQualifiedUse && (inherits(L"C2Charge") || nameContains(L"C2Charge"));
    co.isWedgeEquip = co.isQualifiedUse && (inherits(L"Wedge") || nameContains(L"Wedge"));
    co.isCuffsEquip = co.isQualifiedUse && (inherits(L"Cuffs") || nameContains(L"Cuff"));
    co.isHealEquip = co.isQualifiedUse && (
        inherits(L"FieldDress") || nameContains(L"FieldDress") ||
        nameContains(L"Bandage") || nameContains(L"Medkit") ||
        nameContains(L"MedPack") || nameContains(L"Medic") ||
        nameContains(L"FirstAid") || nameContains(L"Tourniquet") ||
        nameContains(L"Heal"));

    findProp(L"Location", co.offLoc);
    findProp(L"Rotation", co.offRot);
    findProp(L"Velocity", co.offVel);
    findProp(L"Owner", co.offOwner);
    findProp(L"Instigator", co.offInstigator);
    findProp(L"Level", co.offLevel);
    findProp(L"XLevel", co.offXLevel);
    findProp(L"Base", co.offBase);
    findProp(L"AttachmentBone", co.offAttachmentBone);
    findProp(L"Label", co.offLabel);
    findProp(L"TriggeredBy", co.offTriggeredBy);
    findProp(L"StaticMesh", co.offStaticMesh);
    findProp(L"LifeSpan", co.offLifeSpan);
    findProp(L"Region", co.offRegion);
    findProp(L"OctreeBoxCenter", co.offOctreeCenter);
    findProp(L"OctreeBoxRadii", co.offOctreeRadii);
    findProp(L"CollisionRadius", co.offColRadius);
    findProp(L"CollisionHeight", co.offColHeight);
    findProp(L"bDeleteMe", co.offDeleteMe, &co.maskDeleteMe);
    findProp(L"bHidden", co.offHidden, &co.maskHidden);
    findProp(L"bCollideActors", co.offCollideActors, &co.maskCollideActors);
    if (co.isMover) {
        findProp(L"Physics", co.offPhysics);
        findProp(L"DrawType", co.offDrawType);
        findProp(L"Brush", co.offBrush);
        findProp(L"DrawScale", co.offDrawScale);
        findProp(L"DrawScale3D", co.offDrawScale3D);
        findProp(L"PrePivot", co.offPrePivot);
        findProp(L"RotationRate", co.offRotRate);
        findProp(L"Tag", co.offTag);
        findProp(L"bBlockActors", co.offBlockActors, &co.maskBlockActors);
        findProp(L"bBlockPlayers", co.offBlockPlayers, &co.maskBlockPlayers);
        findProp(L"bInterpolating", co.offInterpolating, &co.maskInterpolating);
        findProp(L"BasePos", co.offBasePos);
        findProp(L"BaseRot", co.offBaseRot);
        findProp(L"KeyPos", co.offKeyPos);
        findProp(L"KeyRot", co.offKeyRot);
        findProp(L"NumKeys", co.offNumKeys);
        findProp(L"KeyNum", co.offKeyNum);
        findProp(L"MoveTime", co.offMoveTime);
        findProp(L"StayOpenTime", co.offStayOpenTime);
        findProp(L"SavedTrigger", co.offMoverSavedTrigger);
        findProp(L"bDamageTriggered", co.offMoverDmgTrig, &co.maskMoverDmgTrig);
        findProp(L"bTriggerOnceOnly", co.offMoverTrigOnce, &co.maskMoverTrigOnce);
        findProp(L"bOpening", co.offMoverOpening, &co.maskMoverOpening);
        findProp(L"bClosed", co.offMoverClosed, &co.maskMoverClosed);
    } else if (co.isReactiveWorldObj || co.isTriggerVolume || inherits(L"Triggers")) {
        findProp(L"Event", co.offEvent);
    }

    if (inherits(L"LevelInfo")) {
        findProp(L"Title", co.offTitle);
        findProp(L"NetMode", co.offNetMode);
        findProp(L"TimeSeconds", co.offTimeSeconds);
        findProp(L"GRI", co.offGRI);
        findProp(L"Game", co.offGame);
        findProp(L"Pauser", co.offPauser);
        findProp(L"Repo", co.offLevelRepo);
        findProp(L"CurrentServerSettings", co.offCurrentServerSettings);
        findProp(L"bLevelChange", co.offLevelChange, &co.maskLevelChange);
        findProp(L"bPlayersOnly", co.offPlayersOnly, &co.maskPlayersOnly);
        findProp(L"IsCOOPServer", co.offIsCoopServer, &co.maskIsCoopServer);
        findProp(L"IsPlayingCOOP", co.offIsPlayingCoop, &co.maskIsPlayingCoop);
    }
    if (inherits(L"ServerSettings")) {
        findProp(L"ServerName", co.offServerName);
    }
    if (co.isEmtRecord) {
        findProp(L"TargetPawn", co.offEmtTargetPawn);
        findProp(L"CleanupMode", co.offEmtCleanupMode);
        findProp(L"EventName", co.offEmtEventName);
        findProp(L"bEvacuated", co.offEmtEvacuated, &co.maskEmtEvacuated);
    }
    if (inherits(L"GameReplicationInfo")) {
        findProp(L"ServerName", co.offServerName);
        findProp(L"RoundTime", co.offRoundTime);
        findProp(L"bWaitingForPlayers", co.offWaiting, &co.maskWaiting);
        findProp(L"ObjectiveNames", co.offObjNames);
        findProp(L"ObjectiveStatus", co.offObjStatus);
        findProp(L"ObjectiveHidden", co.offObjHidden);
        findProp(L"TimedObjectiveIndex", co.offTimedObjIdx);
        findProp(L"SpecialTime", co.offSpecialTime);
        findProp(L"DiffusedBombs", co.offDiffusedBombs);
        findProp(L"TotalNumberOfBombs", co.offTotalBombs);
    }
    if (inherits(L"GameInfo")) {
        findProp(L"GameReplicationInfo", co.offGameGRI);
    }
    if (inherits(L"SwatGameInfo")) {
        findProp(L"GameMode", co.offGameMode);
        findProp(L"Repo", co.offRepo);
        findProp(L"bAlreadyEnded", co.offAlreadyEnded, &co.maskAlreadyEnded);
    }
    if (inherits(L"GameModeSmashAndGrab")) {
        findProp(L"bGoalAchieved", co.offSgGoalAchieved, &co.maskSgGoalAchieved);
    }
    if (inherits(L"SwatRepo")) {
        findProp(L"NetRoundInProgress", co.offNetRoundInProg, &co.maskNetRoundInProg);
        findProp(L"GuiConfig", co.offGuiConfig);
        findProp(L"Procedures", co.offRepoProcedures);
    }
    if (inherits(L"Procedures")) {
        findProp(L"Procedures", co.offProceduresList);
    }
    if (co.isProcedure) {
        if (ContainsAsciiI(co.className, "NoUnauthorizedUseOfDeadlyForce")) {
            co.procRoeCode = "udf";
            findProp(L"KilledEnemies", co.offProcArr);
        } else if (ContainsAsciiI(co.className, "NoUnauthorizedUseOfForce")) {
            co.procRoeCode = "uof";
            findProp(L"IncapacitatedEnemies", co.offProcArr);
        } else if (ContainsAsciiI(co.className, "NoHostageKilled")) {
            co.procRoeCode = "hk";
            findProp(L"KilledHostages", co.offProcArr);
        } else if (ContainsAsciiI(co.className, "NoHostageIncapacitated")) {
            co.procRoeCode = "hi";
            findProp(L"IncapacitatedHostages", co.offProcArr);
        } else if (ContainsAsciiI(co.className, "NoHostgeInjured") || ContainsAsciiI(co.className, "NoHostageInjured")) {
            co.procRoeCode = "hj";
            findProp(L"InjuredHostages", co.offProcArr);
        } else if (ContainsAsciiI(co.className, "AllCiviliansUnharmed")) {
            co.procRoeCode = "hj_allciv"; // SEF_FR / FR&BFHLR per-hostage array fallback when NoHostgeInjured does not exist
            findProp(L"InjuredCivilians", co.offProcArr);
        } else if (ContainsAsciiI(co.className, "NoCiviliansInjured")) {
            co.procRoeCode = "hj_civ"; // Vanilla/TSS fallback when NoHostgeInjured does not exist
            findProp(L"AnyoneDamaged", co.offProcAnyoneDmg, &co.maskProcAnyoneDmg);
        } else if (ContainsAsciiI(co.className, "NoOfficerIncapacitated")) {
            co.procRoeCode = "oi";
            findProp(L"IncapacitatedOfficers", co.offProcArr);
        } else if (ContainsAsciiI(co.className, "NoOfficerInjured")) {
            co.procRoeCode = "oj";
            findProp(L"InjuredOfficers", co.offProcArr);
        } else if (ContainsAsciiI(co.className, "NoOfficerTased")) {
            co.procRoeCode = "ot";
            findProp(L"numInfractions", co.offProcNumInf);
        } else if (ContainsAsciiI(co.className, "NoForcedArrest")) {
            co.procRoeCode = "fa";
            findProp(L"numInfractions", co.offProcNumInf);
        }
    }
    if (inherits(L"SwatGUIConfig")) {
        findProp(L"SwatGameState", co.offSwatGameState);
    }
    if (inherits(L"Pawn")) {
        findProp(L"Health", co.offHealth);
        findProp(L"PlayerReplicationInfo", co.offPRI);
        findProp(L"bIsCrouched", co.offCrouched, &co.maskCrouched);
        findProp(L"bIsWalking", co.offIsWalking, &co.maskIsWalking);
        findProp(L"bArrested", co.offArrested, &co.maskArrested);
        findProp(L"bArrestedOnFloor", co.offArrestedOnFloor, &co.maskArrestedOnFloor);
        findProp(L"BeingArrested", co.offBeingArrested, &co.maskBeingArrested);
        findProp(L"bIsFlashbanged", co.offFlash, &co.maskFlash);
        findProp(L"bIsGassed", co.offGas, &co.maskGas);
        findProp(L"bIsPepperSprayed", co.offPepper, &co.maskPepper);
        findProp(L"bIsStung", co.offStung, &co.maskStung);
        findProp(L"HitEvent", co.offHitEvent, &co.maskHitEvent);
        findProp(L"bIsTased", co.offTased, &co.maskTased);
        findProp(L"bIsStunnedByC2", co.offStunC2, &co.maskStunC2);
        findProp(L"LoadOut", co.offLoadOut);
        findProp(L"TeamNumber", co.offTeamNum);
        findProp(L"SwatPlayerID", co.offSwatPlayerId);
        findProp(L"ArrestedBy", co.offArrestedBy);
        findProp(L"bThisPlayerIsTheVIP", co.offVipBool, &co.maskVipBool);
        findProp(L"bThisPlayerHasTheItem", co.offHasItem, &co.maskHasItem);
        findProp(L"bHasBeenReportedToTOC", co.offReportedToTOC, &co.maskReportedToTOC);
        findProp(L"bIsCompliant", co.offIsCompliant, &co.maskIsCompliant);
        findProp(L"bIsIncapacitated", co.offIsIncapacitated, &co.maskIsIncapacitated);
        if (co.isSwatEnemy) {
            findProp(L"bThreat", co.offEnemyThreat, &co.maskEnemyThreat);
        }
        findProp(L"CurrentState", co.offCurrentState);
        findProp(L"PrimaryWeapon", co.offPrimaryWep);
        findProp(L"BackupWeapon", co.offBackupWep);
        findProp(L"OfficerFriendlyName", co.offOfficerFriendlyName);
        if (co.isSniperPawn) {
            findProp(L"SniperName", co.offSniperName);
            findProp(L"SniperRifle", co.offSniperRifle);
            findProp(L"InitialRotation", co.offSniperInitRot);
            findProp(L"bReloading", co.offSniperReloading, &co.maskSniperReloading);
        }
        findProp(L"ThrowHeldTime", co.offThrowHeldTime);
        findProp(L"LeanState", co.offLeanState);
        findProp(L"LeanLockedYaw", co.offLeanLockedYaw);
        findProp(L"LeanAlpha", co.offLeanAlpha);
        findProp(L"LWS", co.offLWS);
        findProp(L"LWSrollrate", co.offLwsRollRate);
        findProp(L"bShoulderLook", co.offShoulderLook, &co.maskShoulderLook);
        findProp(L"Controller", co.offController);
        findProp(L"EyeHeight", co.offEyeHeight);
        findProp(L"BaseEyeHeight", co.offBaseEyeHeight);
        findProp(L"LastAimRotator", co.offLastAimRot);
        findProp(L"AnimAimRotator", co.offAnimAimRot);
        findProp(L"CurrentWeaponTarget", co.offCurrentWeaponTarget);
        if (co.isSwatPlayer) {
            findProp(L"GivenFlashbangs", co.offGivenFlashbangs);
            findProp(L"GivenGas", co.offGivenGas);
            findProp(L"GivenStinger", co.offGivenStinger);
            findProp(L"GivenC2", co.offGivenC2);
            findProp(L"GivenWedge", co.offGivenWedge);
            findProp(L"GivenPepperSpray", co.offGivenPepperSpray);
        }
        // SwatAI (Officers + Suspects + Hostages) CommanderGoal + SwatAICharacter stun timers
        findProp(L"Commander", co.offAiCommander);
        findProp(L"LastTimeFlashBanged", co.offLastTimeFlash);
        findProp(L"FlashBangedDuration", co.offFlashDur);
        findProp(L"LastTimeGassed", co.offLastTimeGas);
        if (co.offLastTimeGas < 0) findProp(L"LastGassedTime", co.offLastTimeGas);
        findProp(L"GassedDuration", co.offGasDur);
        if (co.offGasDur < 0) findProp(L"LastGassedDuration", co.offGasDur);
        findProp(L"LastTimePepperSprayed", co.offLastTimePepper);
        if (co.offLastTimePepper < 0) findProp(L"LastPepperedTime", co.offLastTimePepper);
        findProp(L"PepperSprayedDuration", co.offPepperDur);
        if (co.offPepperDur < 0) findProp(L"LastPepperedDuration", co.offPepperDur);
        findProp(L"LastTimeStung", co.offLastTimeStung);
        if (co.offLastTimeStung < 0) findProp(L"LastStungTime", co.offLastTimeStung);
        findProp(L"StungDuration", co.offStungDur);
        if (co.offStungDur < 0) findProp(L"LastStungDuration", co.offStungDur);
        findProp(L"LastTimeTased", co.offLastTimeTased);
        if (co.offLastTimeTased < 0) findProp(L"LastTasedTime", co.offLastTimeTased);
        findProp(L"TasedDuration", co.offTasedDur);
        if (co.offTasedDur < 0) findProp(L"LastTasedDuration", co.offTasedDur);
        findProp(L"LastStingWeapon", co.offLastStingWeapon);
        findProp(L"LastTimeStunnedByC2", co.offLastTimeC2);
        findProp(L"StunnedByC2Duration", co.offC2Dur);
        findProp(L"CurrentEffectEventName", co.offCurEffectEventName);
        findProp(L"CurrentSeed", co.offCurEffectSeed);
        findProp(L"bEffectEventStillPlaying", co.offEffectStillPlaying, &co.maskEffectStillPlaying);

        co.fnGetActiveItem = findFunc(L"GetActiveItem");
        co.fnIsDead = findFunc(L"IsDead");
        co.fnIsIncapacitated = findFunc(L"IsIncapacitated");
        co.fnIsArrested = findFunc(L"IsArrested");
        co.fnIsCompliant = findFunc(L"IsCompliant");
        co.fnHasBeenForcedArrested = findFunc(L"HasBeenForcedArrested");
        co.fnHasFiredWeapon = findFunc(L"HasFiredWeaponEquipped");
        co.fnIsNonReportable = findFunc(L"FRTEIsNonReportableSuspect");
        co.fnShouldPlayWalking = findFunc(L"ShouldPlayWalkingAnimations");
        co.fnIsLowerBodyInjured = findFunc(L"IsLowerBodyInjured");
        co.fnCanBeArrestedNow = findFunc(L"CanBeArrestedNow");
        co.fnIsStunned = findFunc(L"IsStunned");
        co.fnIsFlashbanged = findFunc(L"IsFlashbanged");
        co.fnIsGassed = findFunc(L"IsGassed");
        co.fnIsPepperSprayed = findFunc(L"IsPepperSprayed");
        co.fnIsStung = findFunc(L"IsStung");
        co.fnIsTased = findFunc(L"IsTased");
        co.fnIsStunnedByC2 = findFunc(L"IsStunnedByC2");
        co.fnGetCommanderAction = findFunc(L"GetCommanderAction");
        co.fnIsInProcessOfThrowing = findFunc(L"IsInProcessOfThrowing");
        co.fnCanThrowPrep = findFunc(L"CanThrowPrep");
        co.fnGetTeamNumber = findFunc(L"GetTeamNumber");
    }
    if (co.isController) {
        findProp(L"PlayerReplicationInfo", co.offPRI);
        findProp(L"Pawn", co.offControllerPawn);
        findProp(L"ComplianceTimer", co.offComplianceTimer);
    }
    if (inherits(L"Timer")) {
        findProp(L"LastStartTime", co.offTimerLastStart);
        findProp(L"Running", co.offTimerRunning, &co.maskTimerRunning);
    }
    if (co.isSpeechAction || inherits(L"AI_CharacterAction") || inherits(L"SwatCharacterAction")) {
        if (!findProp(L"m_pawn", co.offActionPawn)) {
            findProp(L"pawn", co.offActionPawn);
        }
    }
    if (inherits(L"AI_Goal")) {
        findProp(L"achievingAction", co.offGoalAction);
        findProp(L"bDeleted", co.offGoalDeleted, &co.maskGoalDeleted);
        findProp(L"bGoalFailed", co.offGoalFailed, &co.maskGoalFailed);
        findProp(L"bGoalAchieved", co.offGoalAchieved, &co.maskGoalAchieved);
        findProp(L"isMelee", co.offStungIsMelee, &co.maskStungIsMelee);
        findProp(L"StingGrenade", co.offStungGrenade);
        co.fnGoalHasCompleted = findFunc(L"hasCompleted");
    }
    if (inherits(L"CommanderAction")) {
        findProp(L"CurrentFlashbangedGoal", co.offCmdFlashGoal);
        findProp(L"CurrentGassedGoal", co.offCmdGasGoal);
        findProp(L"CurrentPepperSprayedGoal", co.offCmdPepperGoal);
        findProp(L"CurrentStungGoal", co.offCmdStungGoal);
        findProp(L"CurrentTasedGoal", co.offCmdTasedGoal);
        findProp(L"CurrentStunnedByC2Goal", co.offCmdC2Goal);
    }
    if (inherits(L"PlayerReplicationInfo")) {
        findProp(L"PlayerName", co.offPlayerName);
        findProp(L"Team", co.offTeamObj);
        findProp(L"PlayerID", co.offPlayerId);
        findProp(L"SwatPlayerID", co.offSwatPlayerId);
        findProp(L"bIsTheVIP", co.offPriVip, &co.maskPriVip);
        findProp(L"IsLeader", co.offPriLeader, &co.maskPriLeader);
        findProp(L"bIsDead", co.offPriDead, &co.maskPriDead);
        findProp(L"bIsSpectator", co.offPriSpec, &co.maskPriSpec);
        findProp(L"bOnlySpectator", co.offPriOnlySpec, &co.maskPriOnlySpec);
    }
    if (inherits(L"TeamInfo")) {
        findProp(L"TeamIndex", co.offTeamIndex);
        co.isTeamCoopBlue = inherits(L"NetTeamCoopBlue");
        co.isTeamCoopRed = inherits(L"NetTeamCoopRed");
        co.isTeamCoopSuspects = inherits(L"NetTeamCoopSuspects");
        co.isTeamPvpSwat = inherits(L"NetTeamA");
        co.isTeamPvpSuspects = inherits(L"NetTeamB");
        co.fnTeamGetTeamNumber = findFunc(L"GetTeamNumber");
    }
    if (inherits(L"LoadOut")) {
        findProp(L"PocketEquipment", co.offPocketEquip);
        findProp(L"GivenEquipment", co.offGivenEquip);
    }
    if (inherits(L"HandheldEquipment") || inherits(L"ProtectiveEquipment") ||
        inherits(L"Ammunition") || inherits(L"Equipment")) {
        findProp(L"FriendlyName", co.offFriendlyName);
        findProp(L"Ammo", co.offWepAmmo);
        findProp(L"NextFireTime", co.offNextFireTime);
        findProp(L"Range", co.offWepRange, nullptr, nullptr, nullptr, &co.wepRangeKind);
        findProp(L"AimError", co.offAimError);
        findProp(L"StandingAimError", co.offStandingAimError);
        findProp(L"bCanShootThroughGlass", co.offCanShootThroughGlass, &co.maskCanShootThroughGlass);
        findProp(L"MuzzleVelocity", co.offMuzzleVelocity);
        findProp(L"bPenetratesDoors", co.offPenetratesDoors, &co.maskPenetratesDoors);
        findProp(L"bPenetratesDoor", co.offShotgunPenDoor, &co.maskShotgunPenDoor);
        findProp(L"bIsLessLethal", co.offWepIsLessLethal, &co.maskWepIsLessLethal);
        findProp(L"Available", co.offAvailable, &co.maskAvailable);
        findProp(L"AvailableCount", co.offAvailableCount);
        findProp(L"MeleeingStatus", co.offMeleeingStatus);
        co.fnIsBeingUsed = findFunc(L"IsBeingUsed");
        if (co.isQualifiedUse) {
            findProp(L"UseBeginTime", co.offUseBeginTime);
            findProp(L"Interrupted", co.offInterrupted, &co.maskInterrupted);
            findProp(L"Other", co.offEquipOther);
            co.fnCalcQualifyDuration = findFunc(L"CalcQualifyDuration");
            co.fnGetQualifyDuration = findFunc(L"GetQualifyDuration");
        }
        co.fnIsAvailable = findFunc(L"IsAvailable");
        co.fnGetAvailableCount = findFunc(L"GetAvailableCount");
        co.fnRoundsRemaining = findFunc(L"RoundsRemainingBeforeReload");
        findProp(L"ShotsPerRound", co.offShotsPerRound);

        co.isClipAmmo = inherits(L"ClipBasedAmmo");
        co.isRoundAmmo = inherits(L"RoundBasedAmmo");
        co.isNoAmmo = inherits(L"NoAmmo") ||
                      inherits(L"LessLethalNoAmmo") ||
                      inherits(L"BatteringRamAmmo");
        if (co.isClipAmmo) {
            findProp(L"ClipRoundsRemaining", co.offClipRoundsRem);
            findProp(L"ClipSize", co.offClipSize);
            findProp(L"CurrentClip", co.offCurrentClip);
            co.fnGetClipCount = findFunc(L"GetClipCount");
            co.fnGetCurrentClip = findFunc(L"GetCurrentClip");
            co.fnGetMagSizeClip = findFunc(L"GetMagazineSize");
        }
        if (co.isRoundAmmo) {
            findProp(L"CurrentRounds", co.offCurrentRounds);
            findProp(L"ReserveRounds", co.offReserveRounds);
            co.fnGetReserveRounds = findFunc(L"GetReserveRounds");
        }
    }
    if (co.isDeployedWedge || co.isDeployedC2) {
        findProp(L"AssociatedDoor", co.offAssociatedDoor);
    }
    if (co.isDeployedC2) {
        findProp(L"CurrentlyDeployed", co.offCurrentlyDeployed, &co.maskCurrentlyDeployed);
        findProp(L"DamageRadius", co.offC2DmgRad);
        findProp(L"DamageAngle", co.offC2DmgAng);
        findProp(L"StunRadius", co.offC2StunRad);
        findProp(L"StunAngle", co.offC2StunAng);
        findProp(L"StunDuration", co.offC2StunDur);
        findProp(L"DeployedBy", co.offC2DeployedBy);
        findProp(L"BackwardVectorOffset", co.offC2BackVecOff);
    }
    if (co.isProjectile) {
        if (!findProp(L"StunRadius", co.offStunRadius)) {
            if (!findProp(L"StingRadius", co.offStunRadius)) {
                findProp(L"DamageRadius", co.offStunRadius);
            }
        }
        findProp(L"DamageRadius", co.offDamageRadius);
        findProp(L"GasEmissionDuration", co.offGasDuration);
        findProp(L"DetonatedTime", co.offDetonatedTime);
        findProp(L"LocationThrown", co.offLocationThrown);
        findProp(L"FuseTime", co.offFuseTime);
        findProp(L"TimeThrown", co.offTimeThrown);
        findProp(L"Radius", co.offGasRadius);
        findProp(L"ExpansionTime", co.offExpansionTime);
        findProp(L"CloudRadius", co.offCloudRadius);
        findProp(L"CloudDuration", co.offCloudDuration);
        findProp(L"GlowLifetime", co.offGlowLifetime);
        findProp(L"MPGlowLifetimeMultiplier", co.offMPGlowMult);
        findProp(L"bWasFired", co.offWasFired, &co.maskWasFired);
        findProp(L"Launcher", co.offProjLauncher);
        findProp(L"BounceCount", co.offBounceCount);
        findProp(L"bSpawnedOnBounce", co.offSpawnedOnBounce, &co.maskSpawnedOnBounce);
        findProp(L"Physics", co.offPhysics);
        findProp(L"DrawType", co.offDrawType);
    }
    if (co.isDoor) {
        findProp(L"bNoDoor", co.offNoDoor, &co.maskNoDoor);
        findProp(L"bIsBroken", co.offDoorIsBroken, &co.maskDoorIsBroken);
        findProp(L"bIsLocked", co.offDoorIsLocked, &co.maskDoorIsLocked);
        findProp(L"DoorModel", co.offDoorModel);
        findProp(L"LeftHingeDoorModel", co.offLeftModel);
        findProp(L"RightHingeDoorModel", co.offRightModel);
        findProp(L"CurrentPosition", co.offDoorCurPos);
        findProp(L"PendingPosition", co.offDoorPendPos);
        findProp(L"DesiredPosition", co.offDoorDesPos);
        findProp(L"ReasonForMove", co.offDoorMoveReason);
        findProp(L"RamDamage", co.offDoorRamDamage);
        findProp(L"DeployedWedge", co.offDeployedWedge);
        findProp(L"DeployedC2ChargeLeft", co.offDeployedC2L);
        findProp(L"DeployedC2ChargeRight", co.offDeployedC2R);
        findProp(L"BoobyTrap", co.offDoorBoobyTrap);
        findProp(L"bIsBoobyTrapped", co.offDoorIsBoobyTrapped, &co.maskDoorIsBoobyTrapped);
        findProp(L"bBoobyTrapTripped", co.offDoorBoobyTripped, &co.maskDoorBoobyTripped);
        findProp(L"LastInteractor", co.offLastInteractor);
        findProp(L"PendingInteractor", co.offPendingInteractor);

        co.fnGetDoorwayWidth = findFunc(L"GetDoorwayWidth");
        co.fnIsEmptyDoorway = findFunc(L"IsEmptyDoorway");
        co.fnIsBroken = findFunc(L"IsBroken");
        co.fnIsOpen = findFunc(L"IsOpen");
        co.fnIsOpenLeft = findFunc(L"IsOpenLeft");
        co.fnIsOpenRight = findFunc(L"IsOpenRight");
        co.fnIsOpening = findFunc(L"IsOpening");
        co.fnIsOpeningLeft = findFunc(L"IsOpeningLeft");
        co.fnIsOpeningRight = findFunc(L"IsOpeningRight");
        co.fnIsClosing = findFunc(L"IsClosing");
        co.fnIsClosed = findFunc(L"IsClosed");
        co.fnIsLocked = findFunc(L"IsLocked");
        co.fnIsWedged = findFunc(L"IsWedged");
        // Verified across Vanilla 1.1 / TSS 1.0 / SAS Mod vs FR&BFHLR / SEF_FR / SEF-FRTE:
        // FR-family mods add RemoveDoorFromFrame() and allow interacting with broken hinged doors (CanInteract ignores IsBroken);
        // Vanilla / TSS / SAS Mod permanently lock broken doors open (CanInteract returns !IsBroken() && !IsWedged()).
        co.brokenDoorInteractive = (findFunc(L"RemoveDoorFromFrame") != nullptr);
    }
    if (co.isBoobyTrap || co.isBomb || co.isReactiveWorldObj) {
        findProp(L"bActive", co.offTrapActive, &co.maskTrapActive);
        findProp(L"BoobyTrapDoor", co.offTrapDoor);
        findProp(L"SpawnedFrom", co.offTrapSpawnedFrom);
        findProp(L"AttachSocket", co.offTrapAttachSocket);
        if (!findProp(L"QualifyTime", co.offTrapQualifyTime)) {
            findProp(L"TimeToQualify", co.offTrapQualifyTime);
        }
        findProp(L"C2DisablesThis", co.offTrapC2Disables, &co.maskTrapC2Disables);
        findProp(L"TriggeredHandlers", co.offTriggeredHandlers);
        findProp(L"DamagedHandlers", co.offDamagedHandlers);
        findProp(L"GrenadeDetonatedHandlers", co.offGrenadeHandlers);
        findProp(L"UsedHandlers", co.offUsedHandlers);
        findProp(L"TimerExpiredHandlers", co.offTimerHandlers);
        findProp(L"BumpedHandlers", co.offBumpedHandlers);
        findProp(L"IsConseptuallyBroken", co.offRwoBroken, &co.maskRwoBroken);
    }
    if (inherits(L"Handler")) {
        findProp(L"Reactions", co.offHandlerReactions);
    }
    if (co.isReactionDmgRad) {
        findProp(L"Radius", co.offReactionRadius);
        findProp(L"DamagePerInterval", co.offReactionDmg);
        findProp(L"DropOffMode", co.offReactionDropOff);
        findProp(L"IntervalTime", co.offReactionIntervalTime);
        findProp(L"Intervals", co.offReactionIntervals);
        findProp(L"LastExecuteTime", co.offReactionLastExec);
        findProp(L"DeltCount", co.offReactionDeltCount);
        findProp(L"DamageInstigator", co.offReactionInstigator);
        findProp(L"DamageSource", co.offReactionSource);
        findProp(L"DamageAlternateOrigin", co.offReactionAltOrigin);
    }
    if (co.isTriggerVolume) {
        findProp(L"Disabled", co.offTvDisabled, &co.maskTvDisabled);
        findProp(L"AlreadyTriggeredEntered", co.offTvAlreadyEntered, &co.maskTvAlreadyEntered);
    }
    if (co.isScript) {
        findProp(L"Enabled", co.offScriptEnabled, &co.maskScriptEnabled);
        findProp(L"MessageClass", co.offScriptMsgClass);
        findProp(L"Actions", co.offScriptActions);
    }
    if (co.isActionMoveDoor) {
        findProp(L"DoorLabel", co.offActDoorLabel);
    }
    if (co.isActionSetProp) {
        findProp(L"Object", co.offActSetObj);
        findProp(L"Property", co.offActSetProp);
        findProp(L"NewValue", co.offActSetVal);
    }
    if (inherits(L"BoobyTrapSpawner")) {
        findProp(L"DoorTag", co.offSpawnerDoorTag);
    }
    if (co.isBriefcase) {
        findProp(L"Holder", co.offItemHolder);
    }
    if (co.isWorldEvidence || co.isWieldEvidence) {
        findProp(L"Secured", co.offEvSecured, &co.maskEvSecured);
        if (co.isWieldEvidence) {
            findProp(L"Destroyed", co.offEvDestroyed, &co.maskEvDestroyed);
        }
        co.fnCanBeUsedNow = findFunc(L"CanBeUsedNow");
    }
    if (co.isEquipModel) {
        findProp(L"bIsDropped", co.offIsDropped, &co.maskIsDropped);
        findProp(L"AtRestLocation", co.offAtRestLoc);
        findProp(L"bNotifiedOfWeaponAtRest", co.offAtRestNotified, &co.maskAtRestNotified);
        findProp(L"HandheldEquipment", co.offHandheldEquip);
        co.fnCanBeUsedNow = findFunc(L"CanBeUsedNow");
    }

    auto res = g_clsCache.emplace(cls, std::move(co));
    return res.first->second;
}

static std::string FriendlyEquipmentName(UObject* item) {
    if (!IsValidPtr(item) || !g_fnGetClass) return {};
    UClass* cls = g_fnGetClass(item);
    if (!IsValidPtr(cls)) return {};
    const auto& co = GetClassOffsets(cls);
    // FRTE ExplosiveArmor reuses "40mm Grenade Launcher" as FriendlyName -> override cleanly by class!
    if (co.gadgetKind == "suicide_vest") return "Suicide Vest";
    if (ContainsAsciiI(co.className, "EnemyFragGrenade")) return "Frag Grenade";
    if (ContainsAsciiI(co.className, "EnemyStingGrenade")) return "Stinger Grenade";
    if (ContainsAsciiI(co.className, "EnemySmokeGrenade")) return "Smoke Grenade";
    if (ContainsAsciiI(co.className, "EnemyGasGrenade")) return "CS Gas Grenade";
    if (ContainsAsciiI(co.className, "EnemyFlashGrenade")) return "Flashbang";
    if (co.offFriendlyName >= 0) {
        std::string fn = ReadFStringProp(item, co.offFriendlyName);
        if (!fn.empty()) return fn;
    }
    // Clean class name fallback (works across Base, TSS, SEF, FR, FRTE)
    std::string cn = co.className;
    if (cn.empty()) cn = GetObjNameUtf8(item);
    // Strip common prefixes/suffixes for compact display
    auto stripPrefix = [&](const char* p) {
        const size_t n = std::strlen(p);
        if (cn.size() > n && _strnicmp(cn.c_str(), p, n) == 0) cn = cn.substr(n);
    };
    stripPrefix("Swat");
    stripPrefix("SEF_");
    return cn;
}

// ============================================================================
// Replay Data Model (swat4-replay-v2, 100% compatible with web-player)
// ============================================================================
struct DoorLeafModel {
    char side = 'L';
    float x = 0.0f, y = 0.0f;
    int32_t yaw = 0;
};

struct DoorSnapshot {
    std::string id;
    std::string name;
    std::string cls;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int32_t yaw = 0;
    float w = 78.0f;
    bool dbl = false;
    bool interactive = true;
    bool open = false;
    int32_t openDir = 0;
    uint8_t doorPos = 0;       // 0=Closed, 1=OpenLeft, 2=OpenRight, 3=PartialOpenLeft, 4=PartialOpenRight
    float openAngleDeg = 0.0f; // 0=Closed, ~35=PartialOpen (FR/FRTE FreezeAnimAt 15), 84=FullOpen
    uint8_t moveReason = 0;    // SwatDoor::EMoveReason: 0=MR_Interacted, 1=MR_Breached (C2), 2=MR_Blasted (Shotgun/Ram)
    bool abortedWedgedBlast = false; // True after BeingBlasted aborted on a wedged door (stale Pending/Desired/MR_Blasted)
    float ramDamage = 0.0f;    // FR/FRTE SwatDoor::RamDamage (incremented on every BatteringRam impact)
    int32_t lastRamDamageMs = -999999;
    bool locked = false;
    bool wedged = false;
    bool broken = false;
    bool brokenFixed = false; // Vanilla/TSS/SAS: broken door permanently fixed open (non-interactive, never detaches)
    bool detached = false;
    bool hadVisibleModel = false;
    bool hadStaticMesh = false;
    bool hasC2 = false;
    int32_t c2Side = 0; // 1=DeployedC2ChargeLeft (blasts OpenRight=2), 2=DeployedC2ChargeRight (blasts OpenLeft=1)
    float c2DmgRad = 0.0f;
    float c2DmgAng = 0.0f;
    float c2StunRad = 0.0f;
    float c2StunAng = 0.0f;
    float c2StunDur = 0.0f;
    float c2BlastYaw = 0.0f;
    bool hasC2BlastYaw = false;
    float c2X = 0.0f, c2Y = 0.0f, c2Z = 0.0f;
    bool hasC2Loc = false;
    std::string c2PlanterId;
    bool trapped = false;
    bool trapTripped = false;
    std::string trapKind;
    std::string trapId;
    float trapRadius = 0.0f;
    float trapQualifySec = 0.0f;
    AActor* trapPtr = nullptr;
    int32_t trapNameIdx = -1;
    std::vector<DoorLeafModel> models;
    AActor* actorPtr = nullptr;
    // Pure-memory idle fast-exit fingerprint for PollLiveDoorsFast (skips 5 VM CallBoolUFunc calls/tick on idle doors!)
    bool pollCached = false;
    uint8_t prevRawCurPos = 255, prevRawPendPos = 255, prevRawDesPos = 255, prevRawMoveReason = 255;
    float prevRawRamDmg = -1.0f;
    bool prevRawBroken = false, prevRawLocked = false, prevRawTrapped = false, prevRawTripped = false;
    void* prevRawWedgePtr = nullptr;
    void* prevRawC2LPtr = nullptr;
    void* prevRawC2RPtr = nullptr;
    int32_t prevLeafYaw0 = 0, prevLeafYaw1 = 0;
};

struct TrapSnapshot {
    std::string id;       // "T1", "T2"...
    std::string kind;     // "bomb","nuke","ied","frag","claymore","flash","alarm","explosive"
    std::string label;
    std::string doorId;   // empty for standalone world trap / bomb
    std::string attach;   // "leaf" (moves with DoorHinge/DoorHingeL/R) | "frame" (fixed on DoorParent) | "world" (fixed in world)
    std::string socket;   // exact runtime AttachmentBone / AttachSocket name (e.g. "FragTrap","BoomTrap","C2ChargeLeft","BoobyTrapTriggerLeft")
    int32_t leaf = 0;     // 0=single or left leaf (DoorHinge/DoorHingeL), 1=right leaf (DoorHingeR)
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float radius = 0.0f;
    float qualifySec = 4.0f;
    bool isBomb = false;
    bool active = true;
    bool tripped = false;
    bool disarmed = false;
    bool initialHidden = false;
    bool c2Disables = false;
    bool hasLaser = false;
    bool laserArmed = false;
    bool hiddenBase = false;
    bool hasLaserSwitch = false;
    int32_t regionLeaf = -2; // Cached live Actor.Region.iLeaf (-2=unknown, -1=solid BSP, >=0=open BSP leaf)
    uint8_t regionZone = 0;  // Cached live Actor.Region.ZoneNumber so post-Reaction_Destroy blasts keep true SameZone
    float laserSwitchX = 0.0f, laserSwitchY = 0.0f, laserSwitchZ = 0.0f;
    AActor* laserScriptPtr = nullptr;
    int32_t laserScriptNameIdx = -1;
    AActor* laserMeshPtr = nullptr;
    int32_t laserMeshNameIdx = -1;
    AActor* actorPtr = nullptr;
    UClass* actorClass = nullptr;
    int32_t actorNameIdx = -1;
    std::vector<UObject*> reactionPtrs;
};

struct ExplosivePropSnapshot {
    std::string id;       // "X1", "X2"...
    std::string kind;     // "gascan", "barrel", "prop_explosive"
    std::string label;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float radius = 0.0f;
    float duration = 0.0f;
    bool exploded = false;
    bool initialHidden = false;
    bool initialBroken = false;
    int32_t regionLeaf = -2; // Cached live Actor.Region.iLeaf (-2=unknown, -1=solid BSP, >=0=open BSP leaf)
    uint8_t regionZone = 0;  // Cached live Actor.Region.ZoneNumber so post-Reaction_Destroy blasts keep true SameZone
    AActor* actorPtr = nullptr;
    UClass* actorClass = nullptr;
    int32_t actorNameIdx = -1;
    std::vector<UObject*> reactionPtrs;
};

struct ZoneSnapshot {
    std::string id;       // "Z1", "Z2"...
    std::string kind;     // "claymore" | "trap_zone"
    std::string label;
    std::string actorLabel;
    std::string linkedTrapId;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float rx = 64.0f, ry = 64.0f;
    bool active = true;
    bool triggered = false;
    bool isHazard = false;
    AActor* actorPtr = nullptr;
    UClass* actorClass = nullptr;
    int32_t actorNameIdx = -1;
};

struct ObjectiveSnapshot {
    int32_t idx = 0;
    std::string name;
    int32_t status = 0;   // 0=InProgress, 1=Completed, 2=Failed
    bool hidden = false;
    bool timed = false;
    int32_t timeSec = 0;
};

struct PoiSnapshot {
    std::string kind;
    std::string label;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float radius = 0.0f;
};

struct EvSample {
    int32_t tMs = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct EvidenceSnapshot {
    std::string id;        // "EV1", "EV2"...
    std::string kind;      // "weapon" | "world" | "wield" (all displayed as Evidence)
    int32_t spawnMs = 0;   // 0 for pre-placed map evidence, >0 when dropped mid-round
    int32_t secureMs = -1;
    int32_t destroyMs = -1;
    int32_t reclaimMs = -1; // >0 when a surrendered suspect stood up and picked this weapon back up (NOT destroyed!)
    std::string securerId;
    std::string reclaimerId;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    bool active = true;
    bool isEquipModel = false;
    bool isWieldEv = false;
    // Dedicated-server stale AttachToBone drop guard + dual-track real-time physics path:
    // On NM_DedicatedServer, UE2 never updates bone-attached weapon/evidence Location during pawn movement,
    // and older servers without FRTE2's AtRest sync run non-deterministic Havok physics per machine.
    // We record BOTH the bounded safe path (`path`) and the uncapped real server physics path (`rawPath`)
    // so MarkEvidenceSecured can reconcile against the actual securing officer's live position with zero false clamps!
    bool useOwnerDropPos = false;
    bool hasDropOwner = false;
    float dropOwnerX = 0.0f, dropOwnerY = 0.0f, dropOwnerZ = 0.0f;
    float dropModelOrigX = 0.0f, dropModelOrigY = 0.0f, dropModelOrigZ = 0.0f;
    bool hasDropModelOrig = false;
    float rawX = 0.0f, rawY = 0.0f, rawZ = 0.0f;
    bool hasRawPos = false;
    bool atRestSynced = false;
    float lastPolledX = 0.0f, lastPolledY = 0.0f, lastPolledZ = 0.0f;
    bool hasLastPolledLoc = false;
    std::vector<EvSample> path;
    std::vector<EvSample> rawPath;
    std::string ownerUnitId;
    AActor* actorPtr = nullptr;
    UClass* actorClass = nullptr;
    int32_t actorNameIdx = -1;
};

struct LoadoutInfo {
    std::string primary;
    std::string primaryAmmo;
    std::string secondary;
    std::string secondaryAmmo;
    std::string armor;
    std::string helmet;
    std::string breaching;
    std::vector<std::string> tactical;
    bool captured = false;
};

struct UnitMeta {
    std::string id;       // "P1", "E1", "H1"
    std::string name;     // Player nickname or "Suspect #1" / "Hostage #1"
    std::string role;     // "player" | "ai_suspect" | "hostage" | "ai_officer"
    std::string team;     // "swat" | "sus" | "hostage"
    std::string squad;    // "" | "blue" | "red" (CO-OP SWAT squad element)
    bool vip = false;
    bool leader = false;
    bool initialLeader = false; // Latched true while leader is alive so death at round end never wipes static players[].leader!
    bool noReport = false;
    int32_t maxHp = 100;
    bool maxHpCaptured = false;
    std::string threat;   // "" | "bomber" | "rpg" | "gl"
    LoadoutInfo loadout;
    AActor* actorPtr = nullptr;
    UClass* actorClass = nullptr;
    int32_t actorNameIdx = -1;
    int32_t swatPlayerId = 0;
    int32_t priPlayerId = -1;
    bool teamLocked = false;
    bool squadConfirmed = false;
    bool everSeenConnectedPc = false;
    bool hasLeftServer = false;
    int32_t pcMissingSinceMs = -1;
    bool isSpectating = false;
    int32_t specSinceMs = -1;
    int32_t lastTeamSwitchMs = -999999;
    size_t pendingTeamSwitchEventIdx = static_cast<size_t>(-1);
    std::string pendingTeamSwitchTo;
};

struct UnitLastSample {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float firstX = 0.0f, firstY = 0.0f, firstZ = 0.0f;
    bool hasFirstSample = false;
    float yawDeg = 0.0f;
    int32_t hp = 100;
    uint32_t flags = 0;
    uint32_t stunMask = 0;
    std::string weapon;
    std::string ammo;
    std::string inv;
    std::string lastEmittedInv;
    void* lastWeaponPtr = nullptr;
    UClass* lastWeaponClass = nullptr;
    int32_t lastWeaponNameIdx = -1;
    float lastNextFireTime = -1.0f;
    int32_t lastAmmoRounds = -1;
    int32_t lastSampleMs = -999999;
    int32_t lastKeyMs = -999999;
    int32_t lastInvScanMs = -999999;
    bool hasSample = false;
    // Live QualifiedUseEquipment interaction progress tracking (Toolkit / C2 / Wedge / Cuffs / Bomb / Trap / Heal)
    bool qualifyActive = false;
    void* qualifyEquipPtr = nullptr;
    UClass* qualifyEquipClass = nullptr;
    int32_t qualifyEquipNameIdx = -1;
    void* qualifyLastSeenPtr = nullptr;
    UClass* qualifyLastSeenClass = nullptr;
    int32_t qualifyLastSeenNameIdx = -1;
    float qualifyLastSeenUbt = -1.0f;
    float qualifyBeginSec = -1.0f;
    float qualifyCompletedUbt = -1.0f;
    float qualifyDurSec = 0.0f;
    int32_t qualifyStartMs = -1;
    size_t qualifyStartEventIdx = static_cast<size_t>(-1);
    std::string qualifyKind;
    std::string qualifyDoorId;
    std::string qualifyTargetId;
    float qualifyTx = 0.0f, qualifyTy = 0.0f, qualifyTz = 0.0f;
    // Live ThrownWeapon pre-throw windup tracking (Flash / Ninebang / CS Gas / Stinger / Frag / Smoke / Lightstick)
    bool throwWindupActive = false;
    bool throwWindupReleased = false;
    std::string throwWindupGadget;
    // Live SniperPawn bolt-cycle reload edge tracking
    bool sniperReloadingPrev = false;
    // Live CO-OP Officer Compliance Shout pure-memory state (works in SP Career & MP CO-OP, Human & AI!)
    int32_t lastShoutSeed = -999999;
    int32_t lastShoutEffectIdx = -1;
    float lastComplyTimerStart = -1.0f;
    int32_t lastComplySuppressUntilMs = -999999;
    // Live Melee / Melee-Taser & Non-Lethal Impact tracking (SP Career + MP PVE + MP PVP across all unit types!)
    uint8_t lastMeleeStatus = 0;
    bool stungIsMelee = false;
    bool tasedIsMelee = false;
    uint8_t activeStingKind = 0;  // 0=stinger grenade, 1=beanbag/less-lethal ammo, 2=triple baton/direct hit, 4=melee
    uint8_t pendingStingKind = 0;
    int32_t pendingStingMs = -999999;
    int32_t appliedStingMs = -999999;
    std::string pendingStingActor;
    std::string pendingStingWeapon;
    float pendingStingAx = 0.0f, pendingStingAy = 0.0f, pendingStingAz = 0.0f;
    bool pendingStingHasActorLoc = false;

    bool activeGasIsPepperBall = false;
    bool pendingGasIsPepperBall = false;
    int32_t pendingGasMs = -999999;
    int32_t appliedGasMs = -999999;
    std::string pendingGasActor;
    std::string pendingGasWeapon;
    float pendingGasAx = 0.0f, pendingGasAy = 0.0f, pendingGasAz = 0.0f;
    bool pendingGasHasActorLoc = false;

    int32_t pendingPepperMs = -999999;
    std::string pendingPepperActor;
    std::string pendingPepperWeapon;
    float pendingPepperAx = 0.0f, pendingPepperAy = 0.0f, pendingPepperAz = 0.0f;
    bool pendingPepperHasActorLoc = false;

    float lastStungTimeSec = -1.0f;
    float lastTasedTimeSec = -1.0f;
    float lastGasTimeSec = -1.0f;
    float lastPepperTimeSec = -1.0f;
    // Remember last resolved non-lethal subtype for each LastTime* so Tyrion StunnedAction preemption-restarts
    // (same LastTime* resuming after a cuffing/kneeling gap) preserve the exact icon without emitting phantom hit events.
    uint8_t lastImpactStingKind = 0;
    bool lastImpactTasedIsMelee = false;
    bool lastImpactGasIsPepperBall = false;
    int32_t stunStartMs = -999999;
    std::string lastStingActor;
    std::string lastStingWeapon;
    int32_t lastNlEventBeanbagMs = -999999;
    int32_t lastNlEventBatonMs = -999999;
    int32_t lastNlEventPballMs = -999999;
    int32_t lastNlEventPsprayMs = -999999;
    // Surrender / stand-up counter-attack (revolt) & floor weapon rearm tracking (SwatEnemy / SwatHostage)
    int32_t compliantSinceMs = -999999;
    int32_t lastCompliantMs = -999999;
    int32_t lastSurrenderEvMs = -999999;
    int32_t lastRevoltMs = -999999;
    size_t lastRevoltEventIdx = static_cast<size_t>(-1);
    int32_t weaponGainedMs = -999999;
    bool hadEmptyWeaponBefore = false;
    // Live tactical item counts for pure-memory wedge reclaim & teammate equipment handoff tracking
    std::unordered_map<std::string, int32_t> tacticalCounts;
    bool tacticalCountsReady = false;
};

struct RecentMeleeSwing {
    int32_t tMs = 0;
    std::string attackerId;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float yawDeg = 0.0f;
    bool isMeleeTaser = false;
    std::string weapon;
};

struct BulletPathNode {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int32_t tag = 0; // 0=start, 1=penetrate, 2=ricochet, 3=end
};

struct AmmoImpactSample {
    int64_t qpc = 0;
    uint64_t tickSeq = 0;
    int32_t tMs = 0;
    void* wepPtr = nullptr;
    int32_t wepNameIdx = -1;
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct FrameUnitSample {
    std::string id;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float yawDeg = 0.0f;
    int32_t hp = 100;
    uint32_t flags = 0;
    uint32_t stunMask = 0;
    std::string weapon;
    std::string ammo;
    std::string inv;
};

struct FrameMoverSample {
    std::string id;
    float cx = 0.0f, cy = 0.0f, zMin = 0.0f, zMax = 0.0f;
    float yawDeg = 0.0f;
    float w = 0.0f, d = 0.0f;
    bool hasCustomDims = false;
    uint8_t keyNum = 0;
    uint8_t flags = 0; // bit0: moving/interpolating, bit1: open/away-from-key0, bit2: hidden
};

struct MoverSnapshot {
    std::string id;      // "M1", "M2"...
    std::string name;
    std::string tag;
    std::string cls;
    swat4mover::MoverKind kind = swat4mover::MoverKind::None;
    int32_t pairGroup = 0;
    uint8_t keyNum = 0;
    uint8_t numKeys = 2;
    float moveTime = 1.0f;
    float stayOpenTime = 4.0f;
    bool triggerOnce = false;
    bool isContinuousSpin = false;
    int8_t majLocalAxis = 0;
    float dPRDeg = 0.0f;
    swat4mover::FBox localBox{};
    float drawScale = 1.0f;
    swat4mover::Vec3 drawScale3D{1.0f, 1.0f, 1.0f};
    swat4mover::Vec3 prePivot{};
    swat4mover::Obb2D initialObb{};
    std::vector<swat4mover::Obb2D> keyObbs;
    float moveDx = 0.0f, moveDy = 0.0f, moveDz = 0.0f;
    // Live polling state (runtime only)
    AActor* actorPtr = nullptr;
    UClass* actorClass = nullptr;
    int32_t actorNameIdx = -1;
    FVector prevLoc{};
    FRotator prevRot{};
    uint8_t prevKeyNum = 0;
    bool prevInterp = false;
    bool prevOpen = false;
    bool prevHidden = false;
    swat4mover::Obb2D lastEmittedObb{};
    uint8_t lastEmittedKey = 0;
    uint8_t lastEmittedFlags = 0;
    int32_t lastEmittedMs = -999999;
    int32_t lastEventMs = -999999;
    bool lastEventOpen = false;
    bool hasLastEvent = false;
};

struct ReplayFrame {
    int32_t tMs = 0;
    std::vector<FrameUnitSample> units;
    std::vector<FrameMoverSample> movers;
};

struct ProjectilePoint {
    int32_t tMs = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct ProjectileTrack {
    std::string id;
    std::string kind;     // "flash","ninebang","gas","smoke","frag","sting","baton","lightstick"
    std::string throwerId;
    int32_t startMs = 0;
    int32_t detonateMs = -1;
    float detX = 0.0f, detY = 0.0f, detZ = 0.0f;
    float radius = 240.0f;
    float minRadius = 0.0f;
    float expandSec = 0.0f;
    float duration = 0.0f;
    float fuseSec = 0.0f;
    float timeThrownSec = 0.0f;
    float initialLifeSpan = 0.0f;
    std::vector<ProjectilePoint> path;
    AActor* actorPtr = nullptr;
    int32_t actorNameIdx = -1;
    int32_t regionLeaf = -2;
    uint8_t regionZone = 0; // Cached live Actor.Region.ZoneNumber for fallback-polled indoor flashbang/ninebang blasts
    bool active = true;
};

struct ReplayEvent {
    int32_t tMs = 0;
    std::string type;
    std::string actorId;
    std::string targetId;
    std::string doorId;
    std::string gadget;   // "flash","ninebang","gas","smoke","frag","sting","pepper_spray","pepper_ball","taser","c2","wedge","breach","gl"
    std::string weapon;
    std::string text;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float effZ = 0.0f;
    float tx = 0.0f, ty = 0.0f, tz = 0.0f;
    float yawDeg = 0.0f;
    float pitchDeg = 0.0f;
    float radius = 0.0f;
    float minRadius = 0.0f;
    float angleDeg = 0.0f;
    float dmgAngleDeg = 0.0f;
    float expandSec = 0.0f;
    float duration = 0.0f;
    int32_t openDir = 0;
    int32_t objIdx = -1;
    int32_t objState = -1; // 0=in_progress, 1=completed, 2=failed, 3=revealed
    bool hasEffZ = false;
    bool hasEnd = false;
    bool hasYaw = false;
    bool keepWedge = false;
    std::vector<int32_t> blastPoly;
    std::vector<BulletPathNode> bulletPath;
};

struct RoundArchive {
    std::string serverTag;
    std::string serverName;
    std::string instanceKey;
    std::string map;
    std::string title;
    std::string mode;
    bool isCoop = false;
    std::string startedIso;
    std::string fileStamp;
    int32_t roundNumber = 1;
    int32_t durationMs = 0;
    float sampleHz = 32.0f;
    uint64_t profTicks = 0;
    uint64_t profSamples = 0;
    int64_t profTotalUs = 0;
    int64_t profMaxUs = 0;
    uint32_t profOver500Us = 0;
    uint32_t profOver1000Us = 0;
    std::vector<DoorSnapshot> initialDoors;
    std::vector<MoverSnapshot> initialMovers;
    std::vector<TrapSnapshot> initialTraps;
    std::vector<ExplosivePropSnapshot> initialProps;
    std::vector<ZoneSnapshot> initialZones;
    std::vector<ObjectiveSnapshot> initialObjectives;
    std::vector<PoiSnapshot> pois;
    std::vector<EvidenceSnapshot> evidence;
    std::vector<UnitMeta> units;
    std::vector<ReplayFrame> frames;
    std::vector<ProjectileTrack> projectiles;
    std::vector<ReplayEvent> events;
};

// ============================================================================
// Background Writer Thread & Auto-Retention Cleanup
// ============================================================================
static WinLock g_writeQueueLock;
static std::deque<std::unique_ptr<RoundArchive>> g_writeQueue;
static HANDLE g_writeEvent = nullptr;
static HANDLE g_writerThread = nullptr;
static std::atomic<bool> g_writerStop{false};

static void WriteRoundJsonToDisk(RoundArchive& r) {
    // Guarantee strictly monotonic event timestamps on ALL save paths (async writer, SP sync flush, exit flush)!
    if (r.events.size() > 1) {
        std::stable_sort(r.events.begin(), r.events.end(),
                         [](const ReplayEvent& a, const ReplayEvent& b) { return a.tMs < b.tMs; });
    }
    std::wstring outDir = ResolvePathRelativeToWorkDir(g_cfg.outputDir) + L"\\" +
        (g_cfg.instanceKey.empty() ? L"Default" : g_cfg.instanceKey);
    EnsureDirectoryTreeW(outDir);

    char fnameBuf[256] = {};
    std::snprintf(fnameBuf, sizeof(fnameBuf), "%s_%s_r%d.replay.json",
                  r.fileStamp.c_str(), SanitizeFilename(r.map).c_str(), r.roundNumber);
    std::wstring finalPath = outDir + L"\\" + Utf8ToWide(fnameBuf);
    std::wstring tmpPath = finalPath + L".tmp";

    FILE* fp = _wfopen(tmpPath.c_str(), L"wb");
    if (!fp) {
        RecLog("Writer failed to open %s", WideToUtf8(tmpPath).c_str());
        return;
    }

    std::vector<char> ioBuf(1 << 18);
    std::setvbuf(fp, ioBuf.data(), _IOFBF, ioBuf.size());

    const std::string effectiveServer =
        (!r.serverName.empty() && r.serverTag == r.instanceKey) ? r.serverName : r.serverTag;
    std::fprintf(fp, "{\n");
    std::fprintf(fp, "  \"format\": \"swat4-replay-v2\",\n");
    std::fprintf(fp, "  \"server\": \"%s\",\n", JsonEscape(effectiveServer).c_str());
    if (!r.serverName.empty()) {
        std::fprintf(fp, "  \"server_name\": \"%s\",\n", JsonEscape(r.serverName).c_str());
    }
    std::fprintf(fp, "  \"instance\": \"%s\",\n", JsonEscape(r.instanceKey).c_str());
    std::fprintf(fp, "  \"map\": \"%s\",\n", JsonEscape(r.map).c_str());
    std::fprintf(fp, "  \"title\": \"%s\",\n", JsonEscape(r.title).c_str());
    std::fprintf(fp, "  \"mode\": \"%s\",\n", JsonEscape(r.mode).c_str());
    std::fprintf(fp, "  \"is_coop\": %s,\n", r.isCoop ? "true" : "false");
    std::fprintf(fp, "  \"started_at\": \"%s\",\n", JsonEscape(r.startedIso).c_str());
    std::fprintf(fp, "  \"round\": %d,\n", r.roundNumber);
    std::fprintf(fp, "  \"duration_ms\": %d,\n", r.durationMs);
    std::fprintf(fp, "  \"sample_hz\": %.1f,\n", JsonF(r.sampleHz));
    std::fprintf(fp, "  \"fog_of_war\": false,\n");

    // Per-round initial doors snapshot
    std::fprintf(fp, "  \"doors\": [\n");
    for (size_t i = 0; i < r.initialDoors.size(); ++i) {
        const auto& d = r.initialDoors[i];
        std::fprintf(fp,
            "    {\"id\":\"%s\",\"name\":\"%s\",\"cls\":\"%s\",\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,"
            "\"yaw\":%d,\"w\":%.1f,\"dbl\":%d,\"interactive\":%d,\"open\":%d,\"open_dir\":%d,"
            "\"locked\":%d,\"wedged\":%d,\"broken\":%d,\"c2\":%d,\"models\":[",
            JsonEscape(d.id).c_str(), JsonEscape(d.name).c_str(), JsonEscape(d.cls).c_str(),
            JsonF(d.x), JsonF(d.y), JsonF(d.z), d.yaw, JsonF(d.w), d.dbl ? 1 : 0, d.interactive ? 1 : 0,
            d.open ? 1 : 0, d.openDir, d.locked ? 1 : 0, d.wedged ? 1 : 0,
            d.broken ? 1 : 0, d.hasC2 ? 1 : 0);
        for (size_t j = 0; j < d.models.size(); ++j) {
            const auto& m = d.models[j];
            std::fprintf(fp, "%s{\"side\":\"%c\",\"x\":%.1f,\"y\":%.1f,\"yaw\":%d}",
                         (j > 0) ? "," : "", m.side, JsonF(m.x), JsonF(m.y), m.yaw);
        }
        std::fprintf(fp, "]");
        if (d.brokenFixed) {
            std::fprintf(fp, ",\"broken_fixed\":1");
        }
        if (d.open && d.openAngleDeg > 1.0f && d.openAngleDeg < 80.0f) {
            std::fprintf(fp, ",\"open_angle\":%.1f", JsonF(d.openAngleDeg));
        }
        if (d.trapped) {
            std::fprintf(fp, ",\"trap_kind\":\"%s\",\"trap_active\":1,\"trap_radius\":%.0f",
                         JsonEscape(d.trapKind).c_str(), JsonF(d.trapRadius));
            if (!d.trapId.empty()) std::fprintf(fp, ",\"trap_id\":\"%s\"", JsonEscape(d.trapId).c_str());
        }
        std::fprintf(fp, "}%s\n", (i + 1 < r.initialDoors.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // Interactive dynamic Engine.Mover actors (electric doors, rolling gates, rotating/sliding bridges, elevators)
    if (!r.initialMovers.empty()) {
        std::fprintf(fp, "  \"movers\": [\n");
        for (size_t i = 0; i < r.initialMovers.size(); ++i) {
            const auto& m = r.initialMovers[i];
            const auto& ob = m.initialObb;
            std::fprintf(fp,
                "    {\"id\":\"%s\",\"name\":\"%s\",\"tag\":\"%s\",\"cls\":\"%s\",\"kind\":\"%s\",\"pair\":%d,"
                "\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,\"z_min\":%.1f,\"z_max\":%.1f,\"yaw\":%.1f,\"w\":%.1f,\"d\":%.1f,\"h\":%.1f,"
                "\"key\":%u,\"num_keys\":%u,\"move_time\":%.2f,\"stay_open\":%.1f,\"once\":%d,\"keys\":[",
                JsonEscape(m.id).c_str(), JsonEscape(m.name).c_str(), JsonEscape(m.tag).c_str(),
                JsonEscape(m.cls).c_str(), swat4mover::MoverKindName(m.kind), m.pairGroup,
                JsonF(ob.cx), JsonF(ob.cy), JsonF((ob.zMin + ob.zMax) * 0.5f), JsonF(ob.zMin), JsonF(ob.zMax),
                JsonF(ob.yawDeg), JsonF(ob.w), JsonF(ob.d), JsonF(ob.h),
                static_cast<unsigned>(m.keyNum), static_cast<unsigned>(m.numKeys),
                JsonF(m.moveTime), JsonF(m.stayOpenTime), m.triggerOnce ? 1 : 0);
            for (size_t k = 0; k < m.keyObbs.size(); ++k) {
                const auto& ko = m.keyObbs[k];
                std::fprintf(fp, "%s[%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f]",
                             (k > 0) ? "," : "", JsonF(ko.cx), JsonF(ko.cy), JsonF(ko.zMin), JsonF(ko.zMax),
                             JsonF(ko.yawDeg), JsonF(ko.w), JsonF(ko.d));
            }
            std::fprintf(fp, "]}%s\n", (i + 1 < r.initialMovers.size()) ? "," : "");
        }
        std::fprintf(fp, "  ],\n");
    }

    // Interactive Traps & Bombs (BoobyTrap + BombBase)
    std::fprintf(fp, "  \"traps\": [\n");
    for (size_t i = 0; i < r.initialTraps.size(); ++i) {
        const auto& tr = r.initialTraps[i];
        std::fprintf(fp,
            "    {\"id\":\"%s\",\"kind\":\"%s\",\"label\":\"%s\",\"door\":\"%s\",\"attach\":\"%s\"",
            JsonEscape(tr.id).c_str(), JsonEscape(tr.kind).c_str(), JsonEscape(tr.label).c_str(),
            JsonEscape(tr.doorId).c_str(), JsonEscape(tr.attach.empty() ? "world" : tr.attach).c_str());
        if (!tr.socket.empty()) {
            std::fprintf(fp, ",\"socket\":\"%s\"", JsonEscape(tr.socket).c_str());
        }
        if (tr.leaf != 0) {
            std::fprintf(fp, ",\"leaf\":%d", tr.leaf);
        }
        std::fprintf(fp,
            ",\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,\"radius\":%.0f,\"qualify_sec\":%.1f,\"is_bomb\":%d,\"active\":%d",
            JsonF(tr.x), JsonF(tr.y), JsonF(tr.z), JsonF(tr.radius), JsonF(tr.qualifySec),
            tr.isBomb ? 1 : 0, tr.active ? 1 : 0);
        if (tr.hasLaser) {
            std::fprintf(fp, ",\"laser_armed\":%d", tr.laserArmed ? 1 : 0);
        }
        if (tr.hasLaserSwitch) {
            std::fprintf(fp, ",\"sw_x\":%.1f,\"sw_y\":%.1f,\"sw_z\":%.1f",
                         JsonF(tr.laserSwitchX), JsonF(tr.laserSwitchY), JsonF(tr.laserSwitchZ));
        }
        if (tr.hiddenBase) {
            std::fprintf(fp, ",\"hidden_base\":1");
        }
        std::fprintf(fp, "}%s\n", (i + 1 < r.initialTraps.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // Explosive World Props (Gas Canisters, Propane Tanks, Fuel Barrels, RWO DamageRadius objects)
    std::fprintf(fp, "  \"props\": [\n");
    for (size_t i = 0; i < r.initialProps.size(); ++i) {
        const auto& pr = r.initialProps[i];
        std::fprintf(fp,
            "    {\"id\":\"%s\",\"kind\":\"%s\",\"label\":\"%s\",\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,\"radius\":%.0f}%s\n",
            JsonEscape(pr.id).c_str(), JsonEscape(pr.kind).c_str(), JsonEscape(pr.label).c_str(),
            JsonF(pr.x), JsonF(pr.y), JsonF(pr.z), JsonF(pr.radius), (i + 1 < r.initialProps.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // Functional TriggerVolume Hazard / Infrared Zones
    std::fprintf(fp, "  \"zones\": [\n");
    for (size_t i = 0; i < r.initialZones.size(); ++i) {
        const auto& z = r.initialZones[i];
        std::fprintf(fp,
            "    {\"id\":\"%s\",\"kind\":\"%s\",\"label\":\"%s\",\"trap\":\"%s\",\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,"
            "\"rx\":%.1f,\"ry\":%.1f,\"active\":%d,\"triggered\":%d}%s\n",
            JsonEscape(z.id).c_str(), JsonEscape(z.kind.empty() ? "laser" : z.kind).c_str(),
            JsonEscape(z.label).c_str(), JsonEscape(z.linkedTrapId).c_str(), JsonF(z.x), JsonF(z.y), JsonF(z.z),
            JsonF(z.rx), JsonF(z.ry), z.active ? 1 : 0, z.triggered ? 1 : 0,
            (i + 1 < r.initialZones.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // Mission Objectives (SwatGameReplicationInfo)
    std::fprintf(fp, "  \"objectives\": [\n");
    for (size_t i = 0; i < r.initialObjectives.size(); ++i) {
        const auto& ob = r.initialObjectives[i];
        std::fprintf(fp,
            "    {\"idx\":%d,\"name\":\"%s\",\"status\":%d,\"hidden\":%d,\"timed\":%d,\"time_sec\":%d}%s\n",
            ob.idx, JsonEscape(ob.name).c_str(), ob.status, ob.hidden ? 1 : 0,
            ob.timed ? 1 : 0, ob.timeSec, (i + 1 < r.initialObjectives.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // Dynamic POIs (Bombs / VIP goals / Smash & Grab goals / Briefcases)
    std::fprintf(fp, "  \"pois\": [\n");
    for (size_t i = 0; i < r.pois.size(); ++i) {
        const auto& p = r.pois[i];
        std::fprintf(fp, "    {\"kind\":\"%s\",\"label\":\"%s\",\"x\":%.1f,\"y\":%.1f,\"z\":%.1f",
                     JsonEscape(p.kind).c_str(), JsonEscape(p.label).c_str(),
                     JsonF(p.x), JsonF(p.y), JsonF(p.z));
        if (p.radius > 0.5f) std::fprintf(fp, ",\"radius\":%.1f", JsonF(p.radius));
        std::fprintf(fp, "}%s\n", (i + 1 < r.pois.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // CO-OP Collectible Evidence (Dropped Weapons + World/Held Drugs & Mission Evidence)
    std::fprintf(fp, "  \"evidence\": [\n");
    for (size_t i = 0; i < r.evidence.size(); ++i) {
        const auto& ev = r.evidence[i];
        std::fprintf(fp,
            "    {\"id\":\"%s\",\"kind\":\"%s\",\"spawn_ms\":%d,\"secure_ms\":%d,\"destroy_ms\":%d",
            JsonEscape(ev.id).c_str(), JsonEscape(ev.kind).c_str(),
            ev.spawnMs, ev.secureMs, ev.destroyMs);
        if (ev.reclaimMs >= 0) {
            std::fprintf(fp, ",\"reclaim_ms\":%d", ev.reclaimMs);
            if (!ev.reclaimerId.empty()) {
                std::fprintf(fp, ",\"reclaimer\":\"%s\"", JsonEscape(ev.reclaimerId).c_str());
            }
        }
        if (!ev.securerId.empty()) {
            std::fprintf(fp, ",\"securer\":\"%s\"", JsonEscape(ev.securerId).c_str());
        }
        std::fprintf(fp, ",\"x\":%.1f,\"y\":%.1f,\"z\":%.1f", JsonF(ev.x), JsonF(ev.y), JsonF(ev.z));
        if (ev.path.size() >= 2) {
            std::fprintf(fp, ",\"path\":[");
            for (size_t j = 0; j < ev.path.size(); ++j) {
                const auto& pt = ev.path[j];
                std::fprintf(fp, "%s[%d,%.1f,%.1f,%.1f]", (j > 0) ? "," : "", pt.tMs, JsonF(pt.x), JsonF(pt.y), JsonF(pt.z));
            }
            std::fprintf(fp, "]");
        }
        std::fprintf(fp, "}%s\n", (i + 1 < r.evidence.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // Units (players + Coop suspects + hostages) with full loadout
    std::fprintf(fp, "  \"players\": [\n");
    for (size_t i = 0; i < r.units.size(); ++i) {
        const auto& u = r.units[i];
        std::fprintf(fp, "    {\"id\":\"%s\",\"name\":\"%s\",\"role\":\"%s\",\"team\":\"%s\",\"vip\":%d,\"max_hp\":%d",
                     JsonEscape(u.id).c_str(), JsonEscape(u.name).c_str(),
                     JsonEscape(u.role).c_str(), JsonEscape(u.team).c_str(), u.vip ? 1 : 0, u.maxHp);
        if (!u.squad.empty()) std::fprintf(fp, ",\"squad\":\"%s\"", JsonEscape(u.squad).c_str());
        if (u.leader || u.initialLeader) std::fprintf(fp, ",\"leader\":1");
        if (u.noReport) std::fprintf(fp, ",\"no_report\":1");
        if (!u.threat.empty()) std::fprintf(fp, ",\"threat\":\"%s\"", JsonEscape(u.threat).c_str());
        if (u.loadout.captured) {
            std::fprintf(fp,
                ",\"loadout\":{\"primary\":\"%s\",\"primary_ammo\":\"%s\",\"secondary\":\"%s\","
                "\"secondary_ammo\":\"%s\",\"armor\":\"%s\",\"helmet\":\"%s\",\"breaching\":\"%s\",\"tactical\":[",
                JsonEscape(u.loadout.primary).c_str(), JsonEscape(u.loadout.primaryAmmo).c_str(),
                JsonEscape(u.loadout.secondary).c_str(), JsonEscape(u.loadout.secondaryAmmo).c_str(),
                JsonEscape(u.loadout.armor).c_str(), JsonEscape(u.loadout.helmet).c_str(),
                JsonEscape(u.loadout.breaching).c_str());
            for (size_t j = 0; j < u.loadout.tactical.size(); ++j) {
                std::fprintf(fp, "%s\"%s\"", (j > 0) ? "," : "", JsonEscape(u.loadout.tactical[j]).c_str());
            }
            std::fprintf(fp, "]}");
        }
        std::fprintf(fp, "}%s\n", (i + 1 < r.units.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // Projectile / grenade flight tracks
    std::fprintf(fp, "  \"projectiles\": [\n");
    for (size_t i = 0; i < r.projectiles.size(); ++i) {
        const auto& pr = r.projectiles[i];
        std::fprintf(fp,
            "    {\"id\":\"%s\",\"kind\":\"%s\",\"thrower\":\"%s\",\"start_ms\":%d,\"det_ms\":%d,"
            "\"det_x\":%.1f,\"det_y\":%.1f,\"det_z\":%.1f,\"radius\":%.0f,\"duration\":%.1f,\"path\":[",
            JsonEscape(pr.id).c_str(), JsonEscape(pr.kind).c_str(), JsonEscape(pr.throwerId).c_str(),
            pr.startMs, pr.detonateMs, JsonF(pr.detX), JsonF(pr.detY), JsonF(pr.detZ), JsonF(pr.radius), JsonF(pr.duration));
        for (size_t j = 0; j < pr.path.size(); ++j) {
            const auto& pt = pr.path[j];
            std::fprintf(fp, "%s[%d,%.1f,%.1f,%.1f]", (j > 0) ? "," : "", pt.tMs, JsonF(pt.x), JsonF(pt.y), JsonF(pt.z));
        }
        std::fprintf(fp, "]}%s\n", (i + 1 < r.projectiles.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // Events (compact)
    std::fprintf(fp, "  \"events\": [\n");
    for (size_t i = 0; i < r.events.size(); ++i) {
        const auto& e = r.events[i];
        std::fprintf(fp, "    {\"t\":%d,\"type\":\"%s\"", e.tMs, JsonEscape(e.type).c_str());
        if (!e.actorId.empty()) std::fprintf(fp, ",\"actor\":\"%s\"", JsonEscape(e.actorId).c_str());
        if (!e.targetId.empty()) std::fprintf(fp, ",\"target\":\"%s\"", JsonEscape(e.targetId).c_str());
        if (!e.doorId.empty()) std::fprintf(fp, ",\"door\":\"%s\"", JsonEscape(e.doorId).c_str());
        if (!e.gadget.empty()) std::fprintf(fp, ",\"gadget\":\"%s\"", JsonEscape(e.gadget).c_str());
        if (!e.weapon.empty()) std::fprintf(fp, ",\"weapon\":\"%s\"", JsonEscape(e.weapon).c_str());
        if (!e.text.empty()) std::fprintf(fp, ",\"text\":\"%s\"", JsonEscape(e.text).c_str());
        std::fprintf(fp, ",\"x\":%.1f,\"y\":%.1f,\"z\":%.1f", JsonF(e.x), JsonF(e.y), JsonF(e.z));
        if (e.hasEffZ) std::fprintf(fp, ",\"eff_z\":%.1f", JsonF(e.effZ));
        if (e.hasEnd) std::fprintf(fp, ",\"tx\":%.1f,\"ty\":%.1f,\"tz\":%.1f", JsonF(e.tx), JsonF(e.ty), JsonF(e.tz));
        if (e.hasYaw) std::fprintf(fp, ",\"yaw\":%.1f", JsonF(e.yawDeg));
        if (e.radius > 0.0f) std::fprintf(fp, ",\"radius\":%.0f", JsonF(e.radius));
        if (e.minRadius > 0.0f) std::fprintf(fp, ",\"min_radius\":%.0f", JsonF(e.minRadius));
        if (e.angleDeg > 0.0f) std::fprintf(fp, ",\"angle\":%.1f", JsonF(e.angleDeg));
        if (e.dmgAngleDeg > 0.0f) std::fprintf(fp, ",\"dmg_angle\":%.1f", JsonF(e.dmgAngleDeg));
        if (e.expandSec > 0.0f) std::fprintf(fp, ",\"expand\":%.1f", JsonF(e.expandSec));
        if (e.duration > 0.0f) std::fprintf(fp, ",\"duration\":%.2f", JsonF(e.duration));
        if (e.openDir != 0) std::fprintf(fp, ",\"open_dir\":%d", e.openDir);
        if (e.keepWedge) std::fprintf(fp, ",\"keep_wedge\":1");
        if (e.objIdx >= 0) std::fprintf(fp, ",\"obj_idx\":%d", e.objIdx);
        if (e.objState >= 0) std::fprintf(fp, ",\"obj_state\":%d", e.objState);
        if (!e.blastPoly.empty()) {
            std::fprintf(fp, ",\"poly\":[");
            for (size_t k = 0; k < e.blastPoly.size(); ++k) {
                std::fprintf(fp, "%s%d", (k > 0) ? "," : "", e.blastPoly[k]);
            }
            std::fprintf(fp, "]");
        }
        if (e.bulletPath.size() >= 2) {
            std::fprintf(fp, ",\"bpath\":[");
            for (size_t k = 0; k < e.bulletPath.size(); ++k) {
                const auto& bp = e.bulletPath[k];
                std::fprintf(fp, "%s[%.1f,%.1f,%.1f,%d]", (k > 0) ? "," : "", JsonF(bp.x), JsonF(bp.y), JsonF(bp.z), bp.tag);
            }
            std::fprintf(fp, "]");
        }
        std::fprintf(fp, "}%s\n", (i + 1 < r.events.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // Delta-compressed trajectory frames: [id, x, y, z, yawDeg, hp, flags, stunMask, weapon, ammo?, inv?]
    std::fprintf(fp, "  \"frames\": [\n");
    for (size_t i = 0; i < r.frames.size(); ++i) {
        const auto& fr = r.frames[i];
        std::fprintf(fp, "    {\"t\":%d,\"u\":[", fr.tMs);
        for (size_t j = 0; j < fr.units.size(); ++j) {
            const auto& u = fr.units[j];
            if (!u.inv.empty()) {
                std::fprintf(fp, "%s[\"%s\",%.1f,%.1f,%.1f,%.1f,%d,%u,%u,\"%s\",\"%s\",\"%s\"]",
                             (j > 0) ? "," : "", JsonEscape(u.id).c_str(),
                             JsonF(u.x), JsonF(u.y), JsonF(u.z), JsonF(u.yawDeg), u.hp, u.flags, u.stunMask,
                             JsonEscape(u.weapon).c_str(), JsonEscape(u.ammo).c_str(),
                             JsonEscape(u.inv).c_str());
            } else if (!u.ammo.empty()) {
                std::fprintf(fp, "%s[\"%s\",%.1f,%.1f,%.1f,%.1f,%d,%u,%u,\"%s\",\"%s\"]",
                             (j > 0) ? "," : "", JsonEscape(u.id).c_str(),
                             JsonF(u.x), JsonF(u.y), JsonF(u.z), JsonF(u.yawDeg), u.hp, u.flags, u.stunMask,
                             JsonEscape(u.weapon).c_str(), JsonEscape(u.ammo).c_str());
            } else {
                std::fprintf(fp, "%s[\"%s\",%.1f,%.1f,%.1f,%.1f,%d,%u,%u,\"%s\"]",
                             (j > 0) ? "," : "", JsonEscape(u.id).c_str(),
                             JsonF(u.x), JsonF(u.y), JsonF(u.z), JsonF(u.yawDeg), u.hp, u.flags, u.stunMask,
                             JsonEscape(u.weapon).c_str());
            }
        }
        if (!fr.movers.empty()) {
            std::fprintf(fp, "],\"m\":[");
            for (size_t j = 0; j < fr.movers.size(); ++j) {
                const auto& mv = fr.movers[j];
                if (mv.hasCustomDims) {
                    std::fprintf(fp, "%s[\"%s\",%.1f,%.1f,%.1f,%.1f,%.1f,%u,%u,%.1f,%.1f]",
                                 (j > 0) ? "," : "", JsonEscape(mv.id).c_str(),
                                 JsonF(mv.cx), JsonF(mv.cy), JsonF(mv.zMin), JsonF(mv.zMax), JsonF(mv.yawDeg),
                                 static_cast<unsigned>(mv.keyNum), static_cast<unsigned>(mv.flags),
                                 JsonF(mv.w), JsonF(mv.d));
                } else {
                    std::fprintf(fp, "%s[\"%s\",%.1f,%.1f,%.1f,%.1f,%.1f,%u,%u]",
                                 (j > 0) ? "," : "", JsonEscape(mv.id).c_str(),
                                 JsonF(mv.cx), JsonF(mv.cy), JsonF(mv.zMin), JsonF(mv.zMax), JsonF(mv.yawDeg),
                                 static_cast<unsigned>(mv.keyNum), static_cast<unsigned>(mv.flags));
                }
            }
        }
        std::fprintf(fp, "]}%s\n", (i + 1 < r.frames.size()) ? "," : "");
    }
    std::fprintf(fp, "  ]\n");
    std::fprintf(fp, "}\n");
    const bool writeOk = (std::ferror(fp) == 0) && (std::fclose(fp) == 0);
    if (!writeOk) {
        DeleteFileW(tmpPath.c_str());
        RecLog("Writer I/O error saving %s -> aborted cleanly (temp file removed)", WideToUtf8(finalPath).c_str());
        return;
    }

    if (!MoveFileExW(tmpPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD err = GetLastError();
        DeleteFileW(tmpPath.c_str());
        RecLog("Writer MoveFileExW failed for %s (err=%lu)", WideToUtf8(finalPath).c_str(), static_cast<unsigned long>(err));
        return;
    }
    {
        const int64_t nowQpc = QpcNow();
        g_consecutiveTrips.store(0, std::memory_order_relaxed);
        WinLockGuard lk(g_healthLock);
        g_health.roundsSaved++;
        g_health.lastSavedUtc = FormatUtcIsoNow();
        g_health.lastSavedFile = fnameBuf;
        g_health.lastCleanRoundQpc = nowQpc;
    }
    WriteHealthJsonToDisk();
    const int64_t avgUs = (r.profSamples > 0) ? (r.profTotalUs / static_cast<int64_t>(r.profSamples)) : 0;
    const double srvTickHz = (r.durationMs > 500) ? (static_cast<double>(r.profTicks) * 1000.0 / static_cast<double>(r.durationMs)) : 0.0;
    RecLog("Saved replay: %s (dur=%.1fs units=%zu doors=%zu frames=%zu events=%zu projs=%zu) | Perf: hz=%.1f srvTick~%.1fHz samples=%llu avg=%lldus max=%lldus (>0.5ms:%u >1ms:%u)",
           WideToUtf8(finalPath).c_str(), r.durationMs * 0.001f,
           r.units.size(), r.initialDoors.size(), r.frames.size(),
           r.events.size(), r.projectiles.size(),
           r.sampleHz, srvTickHz,
           static_cast<unsigned long long>(r.profSamples),
           static_cast<long long>(avgUs),
           static_cast<long long>(r.profMaxUs),
           r.profOver500Us, r.profOver1000Us);

    // Retention cleanup (runs off main thread!)
    if (g_cfg.maxKeepDays > 0 || g_cfg.maxKeepFiles > 0) {
        struct FileEntry { std::wstring path; uint64_t ft; };
        std::vector<FileEntry> files;
        WIN32_FIND_DATAW fd{};
        HANDLE hFind = FindFirstFileW((outDir + L"\\*.replay.json").c_str(), &fd);
        if (hFind != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    uint64_t t = (static_cast<uint64_t>(fd.ftLastWriteTime.dwHighDateTime) << 32) |
                                 fd.ftLastWriteTime.dwLowDateTime;
                    files.push_back({outDir + L"\\" + fd.cFileName, t});
                }
            } while (FindNextFileW(hFind, &fd));
            FindClose(hFind);
        }
        std::sort(files.begin(), files.end(), [](const FileEntry& a, const FileEntry& b) { return a.ft > b.ft; });
        FILETIME nowFt{};
        GetSystemTimeAsFileTime(&nowFt);
        const uint64_t now64 = (static_cast<uint64_t>(nowFt.dwHighDateTime) << 32) | nowFt.dwLowDateTime;
        const uint64_t maxAge100ns = static_cast<uint64_t>(g_cfg.maxKeepDays) * 86400ULL * 10000000ULL;
        for (size_t i = 0; i < files.size(); ++i) {
            const bool tooMany = (g_cfg.maxKeepFiles > 0 && static_cast<int32_t>(i) >= g_cfg.maxKeepFiles);
            const bool tooOld = (g_cfg.maxKeepDays > 0 && now64 > files[i].ft && (now64 - files[i].ft) > maxAge100ns);
            if (tooMany || tooOld) {
                DeleteFileW(files[i].path.c_str());
            }
        }
    }
}

static void SignalHealthWrite() {
    g_healthDirty.store(true, std::memory_order_release);
    if (g_writeEvent) SetEvent(g_writeEvent);
}

static void WriteHealthJsonToDisk() {
    const int64_t nowQpc = QpcNow();
    const int32_t bState = g_breakerState.load(std::memory_order_acquire);
    const int64_t untilQpc = g_breakerCooldownUntilQpc.load(std::memory_order_acquire);
    const int32_t totalFaults = g_faultTotalCount.load(std::memory_order_relaxed);
    const int32_t trips = g_consecutiveTrips.load(std::memory_order_relaxed);
    const int64_t startQpc = g_processStartQpc.load(std::memory_order_relaxed);
    const int64_t uptimeSec = (startQpc > 0) ? (QpcUs(nowQpc - startQpc) / 1000000LL) : 0;
    const int64_t cooldownRemSec = (bState != kBreakerClosed && untilQpc > nowQpc)
        ? ((QpcUs(untilQpc - nowQpc) + 999999LL) / 1000000LL) : 0;

    std::string mapName, serverName, lastSavedUtc, lastSavedFile, lastFaultUtc, lastFaultSite;
    int32_t roundNumber = 0;
    uint32_t roundsSaved = 0;
    bool recording = false, stopped = false;
    DWORD lastFaultCode = 0;
    uintptr_t lastFaultEip = 0, lastFaultAddr = 0;
    int32_t faults60s = 0;
    bool recentDegraded = false;
    {
        WinLockGuard lk(g_healthLock);
        while (!g_health.recentFaultQpcs.empty() && QpcUs(nowQpc - g_health.recentFaultQpcs.front()) > 60000000LL) {
            g_health.recentFaultQpcs.pop_front();
        }
        faults60s = static_cast<int32_t>(g_health.recentFaultQpcs.size());
        mapName = g_health.mapName;
        serverName = g_health.serverName;
        roundNumber = g_health.roundNumber;
        recording = g_health.recording;
        stopped = g_health.stopped;
        roundsSaved = g_health.roundsSaved;
        lastSavedUtc = g_health.lastSavedUtc;
        lastSavedFile = g_health.lastSavedFile;
        lastFaultUtc = g_health.lastFaultUtc;
        lastFaultSite = g_health.lastFaultSite;
        lastFaultCode = g_health.lastFaultCode;
        lastFaultEip = g_health.lastFaultEip;
        lastFaultAddr = g_health.lastFaultAddr;
        recentDegraded = (faults60s > 0) ||
            (g_health.lastFaultQpc > 0 &&
             g_health.lastCleanRoundQpc < g_health.lastFaultQpc &&
             QpcUs(nowQpc - g_health.lastFaultQpc) <= 600000000LL);
    }

    const char* statusStr = stopped ? "stopped"
        : (bState == kBreakerTripped ? "tripped"
        : (bState == kBreakerCooldown ? "cooldown"
        : (recentDegraded ? "degraded" : "ok")));
    const char* breakerStr = (bState == kBreakerTripped) ? "tripped"
        : (bState == kBreakerCooldown ? "cooldown" : "closed");

    std::wstring logDir = ResolvePathRelativeToWorkDir(g_cfg.logDir);
    EnsureDirectoryTreeW(logDir);
    std::wstring finalPath = logDir + L"\\Swat4ReplayRec_" +
        (g_cfg.instanceKey.empty() ? L"Default" : g_cfg.instanceKey) + L"_health.json";
    std::wstring tmpPath = finalPath + L"." + std::to_wstring(GetCurrentProcessId()) +
        L"_" + std::to_wstring(GetCurrentThreadId()) + L".tmp";

    FILE* fp = _wfopen(tmpPath.c_str(), L"wb");
    if (!fp) return;

    const std::string utcNow = FormatUtcIsoNow();
    const std::string instUtf8 = WideToUtf8(g_cfg.instanceKey.empty() ? L"Default" : g_cfg.instanceKey);
    const std::string cfgTagUtf8 = WideToUtf8(g_cfg.serverTag);
    const std::string tagUtf8 = (!serverName.empty() && cfgTagUtf8 == instUtf8) ? serverName : cfgTagUtf8;
    std::fprintf(fp,
        "{\n"
        "  \"schema\": \"swat4-recorder-health/v1\",\n"
        "  \"instance\": \"%s\",\n"
        "  \"server_tag\": \"%s\",\n"
        "  \"server_name\": \"%s\",\n"
        "  \"pid\": %lu,\n"
        "  \"status\": \"%s\",\n"
        "  \"breaker\": \"%s\",\n"
        "  \"updated_utc\": \"%s\",\n"
        "  \"uptime_sec\": %lld,\n"
        "  \"map\": \"%s\",\n"
        "  \"round\": %d,\n"
        "  \"recording\": %s,\n"
        "  \"rounds_saved\": %u,\n"
        "  \"last_saved_utc\": \"%s\",\n"
        "  \"last_saved_file\": \"%s\",\n"
        "  \"faults_total\": %d,\n"
        "  \"faults_60s\": %d,\n"
        "  \"consecutive_trips\": %d,\n"
        "  \"cooldown_rem_sec\": %lld,\n",
        JsonEscape(instUtf8).c_str(),
        JsonEscape(tagUtf8).c_str(),
        JsonEscape(serverName).c_str(),
        static_cast<unsigned long>(GetCurrentProcessId()),
        statusStr, breakerStr, utcNow.c_str(),
        static_cast<long long>(uptimeSec),
        JsonEscape(mapName).c_str(), roundNumber,
        (recording && bState == kBreakerClosed && !stopped) ? "true" : "false",
        roundsSaved,
        JsonEscape(lastSavedUtc).c_str(),
        JsonEscape(lastSavedFile).c_str(),
        totalFaults, faults60s, trips,
        static_cast<long long>(cooldownRemSec));
    if (!lastFaultUtc.empty()) {
        std::fprintf(fp,
            "  \"last_fault\": {\"utc\":\"%s\",\"site\":\"%s\",\"exc\":\"0x%08lX\",\"eip\":\"0x%08X\",\"addr\":\"0x%08X\"}\n",
            JsonEscape(lastFaultUtc).c_str(), JsonEscape(lastFaultSite).c_str(),
            static_cast<unsigned long>(lastFaultCode),
            static_cast<unsigned>(lastFaultEip), static_cast<unsigned>(lastFaultAddr));
    } else {
        std::fprintf(fp, "  \"last_fault\": null\n");
    }
    std::fprintf(fp, "}\n");
    const bool ok = (std::ferror(fp) == 0) && (std::fclose(fp) == 0);
    if (!ok) {
        DeleteFileW(tmpPath.c_str());
        return;
    }
    bool moved = false;
    for (int tries = 0; tries < 3; ++tries) {
        if (MoveFileExW(tmpPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            moved = true;
            break;
        }
        Sleep(5);
    }
    if (!moved) {
        DeleteFileW(tmpPath.c_str());
    }
}

static DWORD WINAPI WriterThreadProc(LPVOID) {
    int64_t lastHealthQpc = 0;
    while (true) {
        std::unique_ptr<RoundArchive> item;
        {
            WinLockGuard lk(g_writeQueueLock);
            if (!g_writeQueue.empty()) {
                item = std::move(g_writeQueue.front());
                g_writeQueue.pop_front();
            }
        }
        if (item) {
            // Guarantee strictly monotonic event timestamps off the main server thread!
            if (item->events.size() > 1) {
                std::stable_sort(item->events.begin(), item->events.end(),
                                 [](const ReplayEvent& a, const ReplayEvent& b) { return a.tMs < b.tMs; });
            }
            WriteRoundJsonToDisk(*item);
            lastHealthQpc = QpcNow();
            g_healthDirty.store(false, std::memory_order_relaxed);
            continue;
        }
        const int64_t nowQpc = QpcNow();
        if (g_healthDirty.exchange(false, std::memory_order_acq_rel) ||
            lastHealthQpc == 0 || QpcUs(nowQpc - lastHealthQpc) >= 20000000LL) {
            WriteHealthJsonToDisk();
            lastHealthQpc = nowQpc;
        }
        if (g_writerStop.load(std::memory_order_acquire)) break;
        if (g_writeEvent) {
            WaitForSingleObject(g_writeEvent, 250);
        } else {
            Sleep(50);
        }
    }
    return 0;
}

static void StartWriterThread() {
    if (g_writerThread) return;
    g_writerStop.store(false, std::memory_order_release);
    g_writeEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_writerThread = CreateThread(nullptr, 0, &WriterThreadProc, nullptr, 0, nullptr);
    if (g_writerThread) {
        SetThreadPriority(g_writerThread, THREAD_PRIORITY_BELOW_NORMAL);
    }
}

static void EnqueueRoundArchive(std::unique_ptr<RoundArchive> arch) {
    if (!arch) return;
    if (arch->durationMs < static_cast<int32_t>(g_cfg.minRoundDurationSec * 1000.0f) ||
        arch->units.empty() || arch->frames.size() < 2) {
        RecLog("Skipping trivial round map='%s' dur=%.1fs units=%zu frames=%zu",
               arch->map.c_str(), arch->durationMs * 0.001f, arch->units.size(), arch->frames.size());
        return;
    }
    {
        WinLockGuard lk(g_writeQueueLock);
        // Cap queue length at 16 rounds to protect 32-bit VA space if disk stalls on 24/7 servers
        while (g_writeQueue.size() >= 16) {
            g_writeQueue.pop_front();
            RecLog("Warning: replay write queue full (>16), dropping oldest pending archive to protect RAM");
        }
        g_writeQueue.push_back(std::move(arch));
    }
    if (g_writeEvent) SetEvent(g_writeEvent);
}

static WinLock g_sessionLock;
static std::atomic<bool> g_everInitialized{false};
static std::atomic<bool> g_recShuttingDown{false};
static std::atomic<bool> g_exitFlushDone{false};
static std::atomic<bool> g_hasFlyingProjHint{false};
static uint64_t g_levelTickSeq = 0;
static uint64_t g_pendingProfTicks = 0;

// ============================================================================
// Live Recording Session State (Main Server Thread Only)
// ============================================================================
struct ActorArrayView {
    AActor** data = nullptr;
    int32_t count = 0;
    int32_t offset = -1;
};

struct ActiveSession {
    ULevel* level = nullptr;
    AActor* lastLevelInfo = nullptr; // Cached LevelInfo* for fast bLevelChange safety guard in ProcessEvent / FarMoveActor
    int32_t lastLevelChangeOff = -1;
    uint32_t lastLevelChangeMask = 0;
    bool levelUnloaded = false; // Latched true across entire map-teardown window once LevelInfo unmaps or bLevelChange fires
    ULevel* entryLevel = nullptr; // Persistent UE2 GEntry level (ticks every frame alongside GLevel in Swat4.exe / Swat4X.exe!)
    ULevel* endedStandaloneLevel = nullptr; // Prevent post-debrief bogus round on same SP ULevel* after MissionEnded
    UObject* endedStandaloneGame = nullptr; // Guard against UE2 ULevel* heap reuse on same-map Restart Mission!
    UObject* lastGameInfo = nullptr;
    UObject* lastGameModePtr = nullptr;     // Guard against single-tick MP NetQuickStartNextRound() without map reload!
    int32_t lastGameModeNameIdx = -1;
    float endedStandaloneTs = -1.0f;
    int32_t actorsArrayOff = -1;
    std::string mapName;
    int32_t roundCounter = 0;
    int64_t roundStartQpc = 0;
    int64_t pausedTotalQpc = 0;
    int64_t pauseStartQpc = 0;
    int64_t pauseCheckLastQpc = 0;
    float pauseCheckLastTs = -1.0f;
    bool isPaused = false;
    int64_t lastSampleQpc = 0;
    int64_t lastFastPollQpc = 0;
    int64_t fastProjBurstUntilQpc = 0;
    int32_t forceProjDiscoverTicks = 0;
    uint64_t lastRoundEndWallMs = 0;
    uint64_t humanEmptySinceMs = 0;
    int32_t lastRoundTimeSec = -1;
    int32_t lastObjPollMs = -999999;
    int32_t lastTimedObjSec = -1;
    float lastLevelTimeSec = 0.0f;
    uint8_t lastNetMode = 1;
    float cachedPepperBallRad = 50.0f;
    float cachedPepperBallDur = 2.0f;
    bool initialSnapshotDone = false;
    bool hasHumanPlayer = false;
    bool lastNetRoundInProg = false;
    bool mpPostRoundBlock = false;
    uint8_t lastMpGameState = 0;
    bool clockAnchored = false;
    bool forceInvRefresh = false;
    int64_t mpEndTailStartQpc = 0;       // Non-zero during 5.0s MP post-end tail while bAlreadyEnded==1 && MidGame && NetInProg
    bool mpEndTailSawAlreadyEnded = false;
    bool mpEndTailTriggeredByProcEv = false;
    bool spEndTriggeredByProcEv = false;
    bool forceFinalSampleTick = false;   // Set by ProcessEvent(isRoundEnd) so DetourLevelTick samples THIS tick immediately!

    std::unique_ptr<RoundArchive> arch;
    std::unordered_map<AActor*, size_t> unitByPtr;
    std::unordered_map<std::string, size_t> unitIdxById;
    std::unordered_map<std::string, UnitLastSample> unitLast;
    struct RetiredPawnInfo {
        UClass* cls = nullptr;
        int32_t nameIdx = -1;
    };
    std::unordered_map<AActor*, RetiredPawnInfo> retiredPlayerPawns;
    std::unordered_map<std::string, size_t> playerLastUnitIdx; // Tracks each human player's latest active unit across teams (for team_switch events)
    struct SpectatorSessionInfo {
        std::string id; // "O1", "O2", ... (pure spectators who haven't spawned a combat Pawn)
        int32_t swatPlayerId = 0;
        int32_t priPlayerId = -1;
        std::string name;
        bool active = false;
        int32_t missingSinceMs = -1;
    };
    std::vector<SpectatorSessionInfo> pureSpectators;
    int32_t nextSpectatorSeq = 1;
    std::unordered_map<std::string, int32_t> lastFireEventMs;
    std::unordered_map<std::string, uint64_t> lastPeFireTickSeq;
    uint64_t lastSampleTickSeq = 0;
    std::unordered_map<std::string, int32_t> lastTaserFireMs;
    std::unordered_map<std::string, int32_t> lastShoutMs;
    std::unordered_map<UObject*, std::unordered_set<uint64_t>> procSeenVictims;
    std::unordered_map<UObject*, int32_t> procPrevInfCount;
    std::unordered_map<UObject*, bool> procPrevFlag;
    std::vector<RecentMeleeSwing> recentMelees;
    std::unordered_map<std::string, std::vector<AmmoImpactSample>> ammoImpacts;
    std::unordered_map<std::string, int32_t> lastC2DisarmMsByDoor;
    std::unordered_map<std::string, std::string> lastC2DisarmActorByDoor;
    struct DoorActionRecord {
        int32_t tMs = -1;
        std::string actorId;
    };
    std::unordered_map<std::string, DoorActionRecord> lastWedgePlaceByDoor;
    std::unordered_map<std::string, DoorActionRecord> lastWedgeRemoveByDoor;
    std::unordered_map<std::string, DoorActionRecord> lastLockpickByDoor;
    std::unordered_map<std::string, DoorActionRecord> lastC2PlantByDoor;
    struct PendingDoorBreach {
        int32_t tMs = -999999;
        std::string actorId;
        std::string gadget; // "c2" | "ram" | "breach" | ""
        bool isRam = false;
    };
    std::unordered_map<AActor*, PendingDoorBreach> pendingDoorBreach;
    struct PendingDoorInteract {
        int32_t tMs = -999999;
        int32_t doorNameIdx = -1;
        std::string actorId;
    };
    std::unordered_map<AActor*, PendingDoorInteract> pendingDoorInteract;
    std::unordered_map<AActor*, size_t> doorByPtr;
    std::unordered_map<std::string, DoorSnapshot> liveDoors;
    std::vector<MoverSnapshot> liveMovers;
    struct MoverButtonRef {
        std::string eventTag;
        float x = 0.0f, y = 0.0f, z = 0.0f;
    };
    std::vector<MoverButtonRef> moverButtons;
    std::unordered_map<AActor*, std::string> trapIdByPtr;
    std::unordered_map<std::string, TrapSnapshot> liveTraps;
    std::unordered_map<AActor*, std::string> propIdByPtr;
    std::unordered_set<uint64_t> nonExplosiveRwoChecked;
    std::unordered_map<std::string, ExplosivePropSnapshot> liveProps;
    std::unordered_map<AActor*, std::string> zoneIdByPtr;
    std::unordered_map<std::string, ZoneSnapshot> liveZones;
    std::unordered_map<int32_t, ObjectiveSnapshot> liveObjectives;
    struct PepperBallState {
        int32_t firstSeenMs = 0;
        int32_t hitMs = -1;
        int32_t actorNameIdx = -1;
        float lastX = 0.0f, lastY = 0.0f, lastZ = 0.0f;
        std::string actorId;
        bool initialized = false;
        bool hasFlightPos = false;
        bool cloudEmitted = false;
    };
    std::unordered_map<AActor*, PepperBallState> pepperBalls;
    std::unordered_map<std::string, std::deque<size_t>> pendingPepperFireIdx;
    struct UnmatchedPepperCloud {
        int32_t tMs = 0;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float rad = 50.0f;
        float dur = 2.0f;
    };
    std::unordered_map<std::string, std::deque<UnmatchedPepperCloud>> recentUnmatchedPepperClouds;
    bool vipExtractEmitted = false;
    bool briefcaseGoalEmitted = false;
    // Reusable per-tick scratch buffers (eliminates ~115,000 alloc/free cycles/hour & prevents VEH longjmp leaks!)
    struct InterestingActorRef {
        AActor* actor = nullptr;
        UClass* cls = nullptr;
        const ClassOffsets* co = nullptr;
    };
    std::vector<InterestingActorRef> scratchInterestingActors;
    std::unordered_set<uint64_t> scratchSeenProjs;
    std::unordered_set<uint64_t> scratchSeenEvidence;
    std::unordered_set<AActor*> scratchSeenUnitPtrs;
    std::unordered_set<std::string> scratchSampledUnitIds;
    std::unordered_map<AActor*, size_t> projByPtr;
    std::unordered_map<AActor*, size_t> evidenceByPtr;
    std::unordered_map<AActor*, size_t> poiByPtr;
    std::unordered_set<std::string> reportedUnits;
    std::unordered_set<uint64_t> evacuatedPawns; // FRTE2 FRTEEMTRecord terminal evacuated Pawn (ptr, Name.Index) keys
    struct ItemDeltaSample {
        int32_t tMs = 0;
        std::string unitId;
        std::string itemName;
        std::string itemNorm;
        int32_t delta = 0;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        bool consumed = false;
    };
    std::vector<ItemDeltaSample> recentItemLosses;
    std::vector<ItemDeltaSample> recentItemGains;
    struct RecentNonLethalShot {
        int32_t tMs = 0;
        uint8_t kind = 1; // 1=beanbag/less-lethal shot, 2=triple-baton/GL rubber round
        std::string shooterId;
        std::string weapon;
        float ox = 0.0f, oy = 0.0f, oz = 0.0f;
        float ex = 0.0f, ey = 0.0f, ez = 0.0f;
        float dirX = 0.0f, dirY = 0.0f, dirZ = 0.0f;
        float maxRange = 2200.0f;
        bool hasEnd = false;
        std::vector<FVector> impactPts;
    };
    std::vector<RecentNonLethalShot> recentNlShots;
    AActor* briefcasePtr = nullptr;
    std::string briefcaseHolderId;
    float briefcaseX = 0.0f, briefcaseY = 0.0f, briefcaseZ = 0.0f;
    bool briefcaseKnown = false;
    int32_t nextPlayerSeq = 1;
    int32_t nextEnemySeq = 1;
    int32_t nextHostageSeq = 1;
    int32_t nextOfficerSeq = 1;
    int32_t nextAllySeq = 1;
    int32_t nextSniperSeq = 1;
    int32_t nextDoorSeq = 1;
    int32_t nextTrapSeq = 1;
    int32_t nextPropSeq = 1;
    int32_t nextZoneSeq = 1;
    int32_t nextProjSeq = 1;
    int32_t nextEvidenceSeq = 1;
};

static ActiveSession g_sess;
static thread_local bool g_inRecorder = false;
static thread_local uintptr_t g_inRecorderGuardEsp = 0;

static bool IsEntryLevelName(const std::string& mapName) {
    if (mapName.empty()) return true;
    return _stricmp(mapName.c_str(), "Entry") == 0 || mapName == "UnknownMap";
}

static bool IsGuiMenuMap(const std::string& mapName) {
    return ContainsAsciiI(mapName, "swat_gui") || ContainsAsciiI(mapName, "splashscene");
}

static std::string ResolveMapPackageName(ULevel* level, AActor* levelInfo) {
    auto walkOutermost = [](UObject* start) -> std::string {
        UObject* cur = start;
        UObject* last = nullptr;
        for (int i = 0; i < 8 && IsValidPtr(cur); ++i) {
            last = cur;
            UObject* outer = SafeGetOuter(cur);
            if (!IsValidPtr(outer) || outer == cur) break;
            cur = outer;
        }
        if (IsValidPtr(last)) {
            std::string nm = GetObjNameUtf8(last);
            if (!nm.empty() && _stricmp(nm.c_str(), "None") != 0 && _stricmp(nm.c_str(), "myLevel") != 0) {
                return nm;
            }
        }
        return {};
    };
    std::string pkg = walkOutermost(reinterpret_cast<UObject*>(level));
    if (pkg.empty() && IsValidPtr(levelInfo)) {
        pkg = walkOutermost(reinterpret_cast<UObject*>(levelInfo));
    }
    return pkg.empty() ? "UnknownMap" : pkg;
}

static ActorArrayView DiscoverLevelActors(ULevel* level, int32_t cachedOff) {
    ActorArrayView v{};
    if (!IsValidPtr(level)) return v;

    auto validateAt = [&](int32_t off) -> bool {
        void* dataPtr = ReadPtr(level, off);
        const int32_t num = ReadInt32(level, off + 4);
        const int32_t maxCap = ReadInt32(level, off + 8);
        if (!IsValidPtr(dataPtr) || num < 2 || num > 65536 || maxCap < num || maxCap > 131072) return false;
        if (!IsReadableRange(dataPtr, static_cast<size_t>(num) * sizeof(void*))) return false;
        auto** arr = static_cast<AActor**>(dataPtr);
        if (!IsValidPtr(arr[0]) || !g_fnGetClass) return false;
        UClass* cls0 = g_fnGetClass(reinterpret_cast<const UObject*>(arr[0]));
        if (!IsValidPtr(cls0) || !ClassInheritsNameI(cls0, L"LevelInfo")) return false;
        v.data = arr;
        v.count = num;
        v.offset = off;
        return true;
    };

    if (cachedOff >= 0 && validateAt(cachedOff)) return v;
    for (int32_t off = 0x20; off <= 0x140; off += 4) {
        if (validateAt(off)) return v;
    }
    return v;
}

static int32_t CurRoundMs() noexcept {
    if (g_sess.roundStartQpc <= 0) return 0;
    const int64_t now = (g_sess.isPaused && g_sess.pauseStartQpc > 0) ? g_sess.pauseStartQpc : QpcNow();
    const int64_t activeTicks = (now - g_sess.roundStartQpc) - g_sess.pausedTotalQpc;
    const int64_t us = QpcUs(activeTicks);
    return (us > 0) ? static_cast<int32_t>(us / 1000LL) : 0;
}

static bool IsActorLive(AActor* a, const ClassOffsets& co) noexcept {
    if (!IsValidPtr(a)) return false;
    if (co.offDeleteMe >= 0 && co.maskDeleteMe && ReadBoolProp(a, co.offDeleteMe, co.maskDeleteMe)) {
        return false;
    }
    return true;
}

static bool IsActorVisibleLive(AActor* a) noexcept {
    if (!IsValidPtr(a) || !g_fnGetClass) return false;
    UClass* cls = g_fnGetClass(reinterpret_cast<const UObject*>(a));
    if (!IsValidPtr(cls)) return false;
    const auto& co = GetClassOffsets(cls);
    if (!IsActorLive(a, co)) return false;
    if (co.offHidden >= 0 && co.maskHidden && ReadBoolProp(a, co.offHidden, co.maskHidden)) return false;
    return true;
}

// On DedicatedServer / ListenServer / Standalone, LevelInfo.GRI is client-only (nullptr);
// the authoritative SwatGameReplicationInfo lives at LevelInfo.Game->GameReplicationInfo!
static UObject* ResolveLiveGRI(AActor* levelInfo, const ClassOffsets& lco) {
    if (!IsValidPtr(levelInfo) || !g_fnGetClass) return nullptr;
    if (lco.offGame >= 0) {
        UObject* game = static_cast<UObject*>(ReadPtr(levelInfo, lco.offGame));
        if (IsValidPtr(game)) {
            UClass* gcls = g_fnGetClass(game);
            if (IsValidPtr(gcls)) {
                const auto& gco = GetClassOffsets(gcls);
                if (gco.offGameGRI >= 0) {
                    UObject* gri = static_cast<UObject*>(ReadPtr(game, gco.offGameGRI));
                    if (IsValidPtr(gri)) return gri;
                }
            }
        }
    }
    if (lco.offGRI >= 0) {
        UObject* gri = static_cast<UObject*>(ReadPtr(levelInfo, lco.offGRI));
        if (IsValidPtr(gri)) return gri;
    }
    return nullptr;
}

static std::string ResolveLiveServerName(AActor* levelInfo, const ClassOffsets& lco, uint8_t netMode) {
    if (netMode == 0 || !IsValidPtr(levelInfo) || !g_fnGetClass) return {};
    if (lco.offCurrentServerSettings >= 0) {
        UObject* ss = static_cast<UObject*>(ReadPtr(levelInfo, lco.offCurrentServerSettings));
        if (IsValidPtr(ss)) {
            UClass* scls = g_fnGetClass(ss);
            if (IsValidPtr(scls)) {
                const auto& sco = GetClassOffsets(scls);
                if (sco.offServerName >= 0) {
                    std::string cleaned = StripUe2FormatTags(ReadUe2FStringSmartUtf8(ss, sco.offServerName));
                    if (!cleaned.empty()) return cleaned;
                }
            }
        }
    }
    if (UObject* gri = ResolveLiveGRI(levelInfo, lco)) {
        UClass* gcls = g_fnGetClass(gri);
        if (IsValidPtr(gcls)) {
            const auto& gco = GetClassOffsets(gcls);
            if (gco.offServerName >= 0) {
                std::string cleaned = StripUe2FormatTags(ReadUe2FStringSmartUtf8(gri, gco.offServerName));
                if (!cleaned.empty()) return cleaned;
            }
        }
    }
    return {};
}

static constexpr int64_t kMpPostEndTailUs = 5000000LL; // Fixed 5.0s MP post-end tail buffer while bAlreadyEnded==1 && MidGame && NetInProg

enum class MpEndDecision : uint8_t {
    Continue = 0,          // Normal live gameplay
    EnterOrContinueTail,   // bAlreadyEnded==1 (or ProcessEvent isRoundEnd) while still MidGame + NetInProg, < 5.0s elapsed
    FinalizeAfterSample,   // Hard end (PostGame / !NetInProg / non-MidGame) OR 5.0s tail expired -> sample this tick FIRST, then close
    FinalizeBeforeSample   // Custom-mod edge case: bAlreadyEnded flipped 1->0 mid-tail without GameMode ptr change -> close old round first
};

struct MpEndEvalInput {
    bool hasNetRoundInProg = false;
    bool lastNetRoundInProg = false;
    bool curNetRoundInProg = true;
    uint8_t curGameState = 0;         // 4 = GAMESTATE_MidGame, 5 = GAMESTATE_PostGame
    bool curAlreadyEnded = false;
    bool tailActive = false;
    bool tailSawAlreadyEnded = false;
    bool tailTriggeredByProcEv = false;
    int64_t tailElapsedUs = 0;
    int64_t tailMaxUs = kMpPostEndTailUs;
};

static inline MpEndDecision EvaluateMpRoundEndTick(const MpEndEvalInput& in) noexcept {
    const bool netDropped = in.hasNetRoundInProg && !in.curNetRoundInProg &&
                            (in.lastNetRoundInProg || in.tailActive);
    const bool stateEnded = (in.curGameState == 5u) ||
                            (in.tailActive && in.curGameState != 0u && in.curGameState != 4u);
    if (netDropped || stateEnded) {
        return MpEndDecision::FinalizeAfterSample;
    }
    if (in.tailActive && in.tailSawAlreadyEnded && !in.curAlreadyEnded) {
        return MpEndDecision::FinalizeBeforeSample;
    }
    const bool softEnded = in.curAlreadyEnded || in.tailTriggeredByProcEv || in.tailActive;
    if (!softEnded) {
        return MpEndDecision::Continue;
    }
    if (in.tailActive && in.tailElapsedUs >= in.tailMaxUs) {
        return MpEndDecision::FinalizeAfterSample;
    }
    return MpEndDecision::EnterOrContinueTail;
}

static inline void AppendRoundEndEventIfMissing(RoundArchive& arch, int32_t tMs) {
    if (!arch.events.empty() && arch.events.back().type == "round_end") return;
    ReplayEvent ev{};
    ev.tMs = tMs;
    ev.type = "round_end";
    arch.events.push_back(std::move(ev));
}

static inline void ResetRoundEndTailState() noexcept {
    g_sess.mpEndTailStartQpc = 0;
    g_sess.mpEndTailSawAlreadyEnded = false;
    g_sess.mpEndTailTriggeredByProcEv = false;
    g_sess.spEndTriggeredByProcEv = false;
    g_sess.forceFinalSampleTick = false;
}

static void BeginNewRound(ULevel* level, AActor* levelInfo, const std::string& mapName, const char* reason) {
    if (g_sess.arch) {
        g_sess.arch->durationMs = CurRoundMs();
        if (g_sess.clockAnchored &&
            (g_sess.mpEndTailStartQpc != 0 || g_sess.spEndTriggeredByProcEv)) {
            AppendRoundEndEventIfMissing(*g_sess.arch, g_sess.arch->durationMs);
        }
        if (g_sess.clockAnchored &&
            g_sess.arch->durationMs >= static_cast<int32_t>(g_cfg.minRoundDurationSec * 1000.0f) &&
            !g_sess.arch->units.empty() && g_sess.arch->frames.size() >= 2) {
            RecLog("Queueing active round asynchronously on boundary (%s, dur=%.1fs units=%zu frames=%zu)",
                   reason ? reason : "unknown",
                   g_sess.arch->durationMs * 0.001f, g_sess.arch->units.size(), g_sess.arch->frames.size());
            EnqueueRoundArchive(std::move(g_sess.arch));
        } else {
            g_sess.arch.reset();
        }
    }
    ResetRoundEndTailState();

    // Drop UClass* / UFunction* caches across round/map boundaries so UE2 CollectGarbage()
    // never leaves stale pointers behind across multi-round Career/Server reloads!
    ++g_roundCacheEpoch;
    ClearAllReflectionCaches();

    g_sess.level = level;
    g_sess.mapName = mapName;
    // NOTE: roundCounter increments only when clockAnchored transitions false -> true
    // so unanchored pre-GC / lobby transitions never skip round numbers by +2!
    const int32_t nextRoundNum = g_sess.roundCounter + 1;
    {
        WinLockGuard lk(g_healthLock);
        g_health.mapName = mapName;
        g_health.roundNumber = nextRoundNum;
        g_health.recording = true;
    }
    SignalHealthWrite();
    g_sess.roundStartQpc = QpcNow();
    g_sess.pausedTotalQpc = 0;
    g_sess.pauseStartQpc = 0;
    g_sess.pauseCheckLastQpc = 0;
    g_sess.pauseCheckLastTs = -1.0f;
    g_sess.isPaused = false;
    g_sess.lastSampleQpc = 0;
    g_sess.lastFastPollQpc = 0;
    g_sess.fastProjBurstUntilQpc = 0;
    g_sess.forceProjDiscoverTicks = 0;
    g_sess.humanEmptySinceMs = 0;
    g_sess.lastRoundTimeSec = -1;
    g_sess.lastObjPollMs = -999999;
    g_sess.lastTimedObjSec = -1;
    g_sess.initialSnapshotDone = false;
    g_sess.hasHumanPlayer = false;
    g_sess.clockAnchored = false;
    g_sess.forceInvRefresh = false;
    g_sess.unitByPtr.clear();
    g_sess.unitIdxById.clear();
    g_sess.unitLast.clear();
    g_sess.retiredPlayerPawns.clear();
    g_sess.playerLastUnitIdx.clear();
    g_sess.pureSpectators.clear();
    g_sess.nextSpectatorSeq = 1;
    g_sess.lastGameModePtr = nullptr;
    g_sess.lastGameModeNameIdx = -1;
    g_sess.lastFireEventMs.clear();
    g_sess.lastPeFireTickSeq.clear();
    g_sess.lastSampleTickSeq = 0;
    g_hasFlyingProjHint.store(false, std::memory_order_relaxed);
    g_sess.lastTaserFireMs.clear();
    g_sess.lastShoutMs.clear();
    g_sess.procSeenVictims.clear();
    g_sess.procPrevInfCount.clear();
    g_sess.procPrevFlag.clear();
    g_sess.recentMelees.clear();
    g_sess.ammoImpacts.clear();
    g_sess.lastC2DisarmMsByDoor.clear();
    g_sess.lastC2DisarmActorByDoor.clear();
    g_sess.lastWedgePlaceByDoor.clear();
    g_sess.lastWedgeRemoveByDoor.clear();
    g_sess.lastLockpickByDoor.clear();
    g_sess.lastC2PlantByDoor.clear();
    g_sess.pendingDoorBreach.clear();
    g_sess.pendingDoorInteract.clear();
    g_sess.doorByPtr.clear();
    g_sess.liveDoors.clear();
    g_sess.liveMovers.clear();
    g_sess.moverButtons.clear();
    g_sess.trapIdByPtr.clear();
    g_sess.liveTraps.clear();
    g_sess.propIdByPtr.clear();
    g_sess.nonExplosiveRwoChecked.clear();
    g_sess.liveProps.clear();
    g_sess.zoneIdByPtr.clear();
    g_sess.liveZones.clear();
    g_sess.liveObjectives.clear();
    g_sess.pepperBalls.clear();
    g_sess.pendingPepperFireIdx.clear();
    g_sess.recentUnmatchedPepperClouds.clear();
    g_sess.vipExtractEmitted = false;
    g_sess.briefcaseGoalEmitted = false;
    g_sess.projByPtr.clear();
    g_sess.evidenceByPtr.clear();
    g_sess.poiByPtr.clear();
    g_sess.reportedUnits.clear();
    g_sess.evacuatedPawns.clear();
    g_sess.recentItemLosses.clear();
    g_sess.recentItemGains.clear();
    g_sess.recentNlShots.clear();
    g_sess.briefcasePtr = nullptr;
    g_sess.briefcaseHolderId.clear();
    g_sess.briefcaseX = 0.0f; g_sess.briefcaseY = 0.0f; g_sess.briefcaseZ = 0.0f;
    g_sess.briefcaseKnown = false;
    g_sess.nextPlayerSeq = 1;
    g_sess.nextEnemySeq = 1;
    g_sess.nextHostageSeq = 1;
    g_sess.nextOfficerSeq = 1;
    g_sess.nextAllySeq = 1;
    g_sess.nextSniperSeq = 1;
    g_sess.nextDoorSeq = 1;
    g_sess.nextTrapSeq = 1;
    g_sess.nextPropSeq = 1;
    g_sess.nextZoneSeq = 1;
    g_sess.nextProjSeq = 1;
    g_sess.nextEvidenceSeq = 1;

    auto arch = std::make_unique<RoundArchive>();
    arch->serverTag = WideToUtf8(g_cfg.serverTag);
    arch->instanceKey = WideToUtf8(g_cfg.instanceKey);
    arch->map = mapName;
    arch->roundNumber = nextRoundNum;
    arch->sampleHz = g_cfg.sampleHz;

    SYSTEMTIME st{};
    GetLocalTime(&st);
    char isoBuf[64] = {}, stampBuf[32] = {};
    std::snprintf(isoBuf, sizeof(isoBuf), "%04u-%02u-%02uT%02u:%02u:%02u",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::snprintf(stampBuf, sizeof(stampBuf), "%04u%02u%02u_%02u%02u%02u",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    arch->startedIso = isoBuf;
    arch->fileStamp = stampBuf;

    if (IsValidPtr(levelInfo) && g_fnGetClass) {
        const auto& lco = GetClassOffsets(g_fnGetClass(reinterpret_cast<const UObject*>(levelInfo)));
        const uint8_t nm = (lco.offNetMode >= 0) ? ReadByte(levelInfo, lco.offNetMode) : g_sess.lastNetMode;
        arch->serverName = ResolveLiveServerName(levelInfo, lco, nm);
        if (!arch->serverName.empty()) {
            WinLockGuard lk(g_healthLock);
            g_health.serverName = arch->serverName;
        }
        arch->title = ReadFStringProp(levelInfo, lco.offTitle);
        if (arch->title.empty()) arch->title = mapName;
        const bool isCoopSrv = (lco.offIsCoopServer >= 0 && lco.maskIsCoopServer &&
                                ReadBoolProp(levelInfo, lco.offIsCoopServer, lco.maskIsCoopServer));
        const bool isPlayingCoop = (lco.offIsPlayingCoop >= 0 && lco.maskIsPlayingCoop &&
                                    ReadBoolProp(levelInfo, lco.offIsPlayingCoop, lco.maskIsPlayingCoop));
        arch->isCoop = isCoopSrv || isPlayingCoop;
        if (lco.offGame >= 0) {
            UObject* game = static_cast<UObject*>(ReadPtr(levelInfo, lco.offGame));
            if (IsValidPtr(game)) {
                UClass* gcls = g_fnGetClass(game);
                const auto& gico = GetClassOffsets(gcls);
                if (gico.offGameMode >= 0) {
                    UObject* gm = static_cast<UObject*>(ReadPtr(game, gico.offGameMode));
                    if (IsValidPtr(gm)) {
                        g_sess.lastGameModePtr = gm;
                        g_sess.lastGameModeNameIdx = ReadInt32(gm, 0x20);
                        UClass* gmCls = g_fnGetClass(gm);
                        if (IsValidPtr(gmCls)) {
                            arch->mode = GetClassNameUtf8(gmCls);
                            if (ClassInheritsNameI(gmCls, L"GameModeCOOP") ||
                                ClassInheritsNameI(gmCls, L"GameModeCOOPQMM") ||
                                ClassInheritsNameI(gmCls, L"GameModeStandalone") ||
                                ClassInheritsNameI(gmCls, L"GameModePatrolOfficer")) {
                                arch->isCoop = true;
                            }
                        }
                    }
                }
                if (arch->mode.empty()) arch->mode = GetClassNameUtf8(gcls);
            }
        }
        if (!arch->isCoop && (ContainsAsciiI(arch->mode, "COOP") ||
                              ContainsAsciiI(arch->mode, "PatrolOfficer") ||
                              ContainsAsciiI(arch->mode, "Standalone"))) {
            arch->isCoop = true;
        }
    }
    if (arch->mode.empty()) arch->mode = "SWAT4";

    g_sess.arch = std::move(arch);
    RecLog("Round #%d started map='%s' mode='%s' reason=%s",
           g_sess.arch->roundNumber, mapName.c_str(), g_sess.arch->mode.c_str(), reason);
}

static float MinDoorModelYawDeltaDeg(int32_t modelYaw, int32_t doorYaw) noexcept {
    auto wrapDeg = [](int32_t diff) -> float {
        const int32_t w = ((diff + 32768) & 65535) - 32768;
        return static_cast<float>(w) * (360.0f / 65536.0f);
    };
    const float d0 = wrapDeg(modelYaw - doorYaw);
    const float d1 = wrapDeg(modelYaw - (doorYaw + 32768));
    return (std::fabs(d0) <= std::fabs(d1)) ? d0 : d1;
}

static std::string LookupActorUnitId(AActor* a);

static bool CaptureActiveC2Specs(AActor* doorActor, const ClassOffsets& dco, DoorSnapshot& d) {
    auto findActiveC2 = [&](int32_t off) -> AActor* {
        if (off < 0) return nullptr;
        AActor* c2 = static_cast<AActor*>(ReadPtr(doorActor, off));
        if (!IsValidPtr(c2) || !g_fnGetClass) return nullptr;
        const auto& c2co = GetClassOffsets(g_fnGetClass(reinterpret_cast<const UObject*>(c2)));
        if (!IsActorLive(c2, c2co)) return nullptr;
        if (c2co.offCurrentlyDeployed >= 0 && c2co.maskCurrentlyDeployed) {
            return ReadBoolProp(c2, c2co.offCurrentlyDeployed, c2co.maskCurrentlyDeployed) ? c2 : nullptr;
        }
        return IsActorVisibleLive(c2) ? c2 : nullptr;
    };

    bool isRightSlot = false;
    AActor* c2 = findActiveC2(dco.offDeployedC2L);
    if (!c2) {
        c2 = findActiveC2(dco.offDeployedC2R);
        isRightSlot = (c2 != nullptr);
    }
    if (!c2) return false;
    d.c2Side = isRightSlot ? 2 : 1;

    const auto& c2co = GetClassOffsets(g_fnGetClass(reinterpret_cast<const UObject*>(c2)));
    if (c2co.offC2DmgRad >= 0) {
        const float v = ReadFloat(c2, c2co.offC2DmgRad);
        if (v >= 10.0f && v <= 1500.0f) d.c2DmgRad = v;
    }
    if (c2co.offC2DmgAng >= 0) {
        const float v = ReadFloat(c2, c2co.offC2DmgAng);
        if (v >= 5.0f && v <= 180.0f) d.c2DmgAng = v;
    }
    if (c2co.offC2StunRad >= 0) {
        const float v = ReadFloat(c2, c2co.offC2StunRad);
        if (v >= 20.0f && v <= 2000.0f) d.c2StunRad = v;
    }
    if (c2co.offC2StunAng >= 0) {
        const float v = ReadFloat(c2, c2co.offC2StunAng);
        if (v >= 5.0f && v <= 180.0f) d.c2StunAng = v;
    }
    if (c2co.offC2StunDur >= 0) {
        const float v = ReadFloat(c2, c2co.offC2StunDur);
        if (v >= 0.5f && v <= 30.0f) d.c2StunDur = v;
    }

    if (c2co.offC2DeployedBy >= 0) {
        AActor* planter = static_cast<AActor*>(ReadPtr(c2, c2co.offC2DeployedBy));
        std::string pid = LookupActorUnitId(planter);
        if (!pid.empty()) d.c2PlanterId = std::move(pid);
    }

    // Track live C2 attachment world position (moves dynamically with the swinging DoorModel leaf!)
    if (c2co.offLoc >= 0) {
        const FVector c2Loc = ReadVec(c2, c2co.offLoc);
        if (std::isfinite(c2Loc.X) && std::isfinite(c2Loc.Y) && std::isfinite(c2Loc.Z) &&
            std::hypot(c2Loc.X - d.x, c2Loc.Y - d.y) <= 220.0f) {
            d.c2X = c2Loc.X;
            d.c2Y = c2Loc.Y;
            d.c2Z = c2Loc.Z;
            d.hasC2Loc = true;
        }
    }

    // Exact SWAT4 engine formula (verified in DeployedC2ChargeBase.AffectVictims):
    //   AffectDirection = vector(c2.Rotation + c2.BackwardVectorOffset)
    // Automatically rotates with the door panel when opened before detonation, and never flips when the planter moves!
    if (c2co.offRot >= 0) {
        const FRotator c2Rot = ReadRot(c2, c2co.offRot);
        int32_t backYaw = 16384; // Verified default BackwardVectorOffset.Yaw = +16384 (+90 deg)
        if (c2co.offC2BackVecOff >= 0) {
            const FRotator bvo = ReadRot(c2, c2co.offC2BackVecOff);
            if (bvo.Yaw != 0 || bvo.Pitch != 0 || bvo.Roll != 0) backYaw = bvo.Yaw;
        }
        const int32_t affectYaw = (c2Rot.Yaw + backYaw) & 65535;
        d.c2BlastYaw = static_cast<float>(affectYaw) * (360.0f / 65536.0f);
        d.hasC2BlastYaw = true;
    } else {
        const float doorRad = static_cast<float>(d.yaw) * (6.28318530717958647692f / 65536.0f);
        const float sign = isRightSlot ? -1.0f : 1.0f;
        float yawDeg = std::atan2(sign * std::cos(doorRad), -sign * std::sin(doorRad)) * (180.0f / 3.14159265358979323846f);
        if (yawDeg < 0.0f) yawDeg += 360.0f;
        d.c2BlastYaw = yawDeg;
        d.hasC2BlastYaw = true;
    }
    return true;
}

static std::string ClassifyExplosivePropKind(const std::string& cn, const std::string& objName) {
    const std::string all = cn + " " + objName;
    if (ContainsAsciiI(all, "GasCan") || ContainsAsciiI(all, "Propane") || ContainsAsciiI(all, "Tank") ||
        ContainsAsciiI(all, "Cylinder") || ContainsAsciiI(all, "Canister") || ContainsAsciiI(all, "Heater") ||
        ContainsAsciiI(all, "Stove")) return "gascan";
    if (ContainsAsciiI(all, "Barrel") || ContainsAsciiI(all, "Drum") || ContainsAsciiI(all, "Fuel") ||
        ContainsAsciiI(all, "Oil")) return "barrel";
    return "prop_explosive";
}

static void CollectRwoDamageReactions(AActor* rwo, const ClassOffsets& co,
                                      std::vector<UObject*>& outReacts, float& outBestRad, float& outBestDur) {
    outReacts.clear();
    outBestRad = 0.0f;
    outBestDur = 0.0f;
    if (!IsValidPtr(rwo) || !g_fnGetClass) return;
    auto scanHandlerArray = [&](int32_t offArr) {
        if (offArr < 0) return;
        void* hData = ReadPtr(rwo, offArr);
        const int32_t hNum = ReadInt32(rwo, offArr + 4);
        if (!IsValidPtr(hData) || hNum <= 0 || hNum > 32) return;
        if (!IsReadableRange(hData, static_cast<size_t>(hNum) * sizeof(void*))) return;
        auto** handlers = static_cast<UObject**>(hData);
        for (int32_t hi = 0; hi < hNum; ++hi) {
            UObject* h = handlers[hi];
            if (!IsValidPtr(h) || !IsReadableRange(h, 0x28)) continue;
            UClass* hcls = g_fnGetClass(h);
            if (!IsValidPtr(hcls)) continue;
            const auto& hco = GetClassOffsets(hcls);
            if (hco.offHandlerReactions < 0) continue;
            void* rData = ReadPtr(h, hco.offHandlerReactions);
            const int32_t rNum = ReadInt32(h, hco.offHandlerReactions + 4);
            if (!IsValidPtr(rData) || rNum <= 0 || rNum > 32) continue;
            if (!IsReadableRange(rData, static_cast<size_t>(rNum) * sizeof(void*))) continue;
            auto** reacts = static_cast<UObject**>(rData);
            for (int32_t ri = 0; ri < rNum; ++ri) {
                UObject* r = reacts[ri];
                if (!IsValidPtr(r) || !IsReadableRange(r, 0x28)) continue;
                UClass* rcls = g_fnGetClass(r);
                if (!IsValidPtr(rcls)) continue;
                const auto& rco = GetClassOffsets(rcls);
                if (rco.isReactionDmgRad && rco.offReactionRadius >= 0) {
                    const float rad = ReadFloat(r, rco.offReactionRadius);
                    const float dmg = (rco.offReactionDmg >= 0) ? ReadFloat(r, rco.offReactionDmg) : 10.0f;
                    if (rad >= 20.0f && rad <= 3000.0f && dmg > 0.0f) {
                        bool dup = false;
                        for (UObject* prev : outReacts) { if (prev == r) { dup = true; break; } }
                        if (!dup) outReacts.push_back(r);
                        if (rad > outBestRad) outBestRad = rad;
                        if (rco.offReactionIntervals >= 0 && rco.offReactionIntervalTime >= 0) {
                            const int32_t ivs = ReadInt32(r, rco.offReactionIntervals);
                            const float ivt = ReadFloat(r, rco.offReactionIntervalTime);
                            if (ivs > 1 && ivs <= 120 && ivt > 0.01f && ivt <= 10.0f) {
                                const float d = static_cast<float>(ivs) * ivt;
                                if (d > outBestDur) outBestDur = d;
                            }
                        }
                    }
                }
            }
        }
    };
    scanHandlerArray(co.offTriggeredHandlers);
    scanHandlerArray(co.offDamagedHandlers);
    scanHandlerArray(co.offGrenadeHandlers);
    scanHandlerArray(co.offUsedHandlers);
    scanHandlerArray(co.offTimerHandlers);
    scanHandlerArray(co.offBumpedHandlers);
}

static float ReadRwoDamageRadius(AActor* rwo, const ClassOffsets& co) {
    std::vector<UObject*> reacts;
    float bestRad = 0.0f, bestDur = 0.0f;
    CollectRwoDamageReactions(rwo, co, reacts, bestRad, bestDur);
    return bestRad;
}

// Engine-verified DoorPosition resolver (Vanilla / TSS / SEF / FR / FRTE):
// Engine.Door::enum DoorPosition { 0=Closed, 1=OpenLeft, 2=OpenRight, 3=PartialOpenLeft, 4=PartialOpenRight }.
// Native Engine.dll IsOpenLeft()/IsOpenRight()/IsOpeningLeft()/IsOpeningRight() ONLY recognize 1 & 2 and return false
// for FR/FRTE partial-open values 3 & 4 (which freeze the door leaf at frame 15 / ~35 deg).
// Also during state BeingBreached / BeingBlasted (C2 / shotgun breach), IsOpening() & IsOpen() return FALSE while
// CurrentPosition is still 0 and PendingPosition / DesiredPosition already hold the exact breach direction (1 or 2)!
static void ResolveDoorPositionState(AActor* a, UObject* obj, const ClassOffsets& co,
                                     bool isClosing, bool isOpening, bool isOpen, bool isBroken,
                                     float maxYawDelta, float signedYawDelta,
                                     bool& outOpen, int32_t& outDir, uint8_t& outPos, float& outAngleDeg) {
    uint8_t curP = 255, pendP = 255, desP = 255;
    if (co.offDoorCurPos >= 0) curP = ReadByte(a, co.offDoorCurPos);
    if (co.offDoorPendPos >= 0) pendP = ReadByte(a, co.offDoorPendPos);
    if (co.offDoorDesPos >= 0) desP = ReadByte(a, co.offDoorDesPos);
    const bool hasCur = (curP <= 4);
    const bool hasPend = (pendP <= 4);
    const bool hasDes = (desP <= 4);

    uint8_t effPos = 255;
    const bool yawClearlyOpen = (maxYawDelta > 22.0f) && !(hasDes && desP == 0);
    if (isClosing) {
        effPos = 0;
    } else if (hasPend && pendP >= 1 && pendP <= 4 &&
               (isOpening || isOpen || isBroken || (hasCur && curP != 0) || (hasDes && desP == pendP) || yawClearlyOpen)) {
        effPos = pendP;
    } else if (hasCur && curP >= 1 && curP <= 4) {
        effPos = curP;
    } else if (hasDes && desP >= 1 && desP <= 4 && (isOpening || isOpen || isBroken || yawClearlyOpen)) {
        effPos = desP;
    } else if (hasCur && curP == 0 && !isOpening && !isOpen && !yawClearlyOpen) {
        effPos = 0;
    }

    if (effPos <= 4) {
        outPos = effPos;
        if (effPos == 0) {
            outOpen = false;
            outDir = 0;
            outAngleDeg = 0.0f;
        } else if (effPos == 1 || effPos == 2) {
            outOpen = true;
            outDir = (effPos == 1) ? 1 : 2;
            outAngleDeg = 84.0f;
        } else {
            // 3 = DoorPosition_PartialOpenLeft, 4 = DoorPosition_PartialOpenRight (FR/FRTE half-open / half-pull ~35 deg)
            outOpen = true;
            outDir = (effPos == 3) ? 1 : 2;
            outAngleDeg = 35.0f;
        }
        return;
    }

    // Legacy fallback when DoorPosition byte offsets are unavailable
    outOpen = false;
    outDir = 0;
    outPos = 0;
    outAngleDeg = 0.0f;
    if (isClosing) return;

    bool oL = false, oR = false;
    if ((CallBoolUFunc(obj, co.fnIsOpeningLeft, oL) && oL) ||
        (CallBoolUFunc(obj, co.fnIsOpenLeft, oL) && oL)) {
        outOpen = true; outDir = 1; outPos = 1; outAngleDeg = 84.0f;
    } else if ((CallBoolUFunc(obj, co.fnIsOpeningRight, oR) && oR) ||
               (CallBoolUFunc(obj, co.fnIsOpenRight, oR) && oR)) {
        outOpen = true; outDir = 2; outPos = 2; outAngleDeg = 84.0f;
    } else if (isOpening || isOpen) {
        outOpen = true;
        outDir = (maxYawDelta > 2.0f) ? ((signedYawDelta > 0.0f) ? 2 : 1) : 1;
        outPos = (outDir == 2) ? 2 : 1;
        outAngleDeg = 84.0f;
    } else if (maxYawDelta > 5.0f) {
        outOpen = true;
        outDir = (signedYawDelta > 0.0f) ? 2 : 1;
        outPos = (outDir == 2) ? 2 : 1;
        outAngleDeg = (maxYawDelta < 58.0f) ? std::max(22.0f, maxYawDelta) : 84.0f;
    }
}

static void ReadDoorState(AActor* a, const ClassOffsets& co, DoorSnapshot& d) {
    const FVector loc = ReadVec(a, co.offLoc);
    const FRotator rot = ReadRot(a, co.offRot);
    d.x = std::isfinite(loc.X) ? loc.X : 0.0f;
    d.y = std::isfinite(loc.Y) ? loc.Y : 0.0f;
    d.z = std::isfinite(loc.Z) ? loc.Z : 0.0f;
    d.yaw = rot.Yaw & 65535;
    d.dbl = co.isDoubleDoor;
    d.name = GetObjNameUtf8(reinterpret_cast<const UObject*>(a));
    d.cls = co.className;
    d.actorPtr = a;

    UObject* obj = reinterpret_cast<UObject*>(a);
    float w = 0.0f;
    if (CallFloatUFunc(obj, co.fnGetDoorwayWidth, w) && w >= 24.0f && w <= 240.0f) {
        d.w = w;
    } else {
        d.w = d.dbl ? 120.0f : 78.0f;
    }

    bool empty = ContainsAsciiI(co.className, "WithoutDoor");
    bool tmp = false;
    if (CallBoolUFunc(obj, co.fnIsEmptyDoorway, tmp) && tmp) empty = true;
    if (co.offNoDoor >= 0 && co.maskNoDoor && ReadBoolProp(a, co.offNoDoor, co.maskNoDoor)) empty = true;
    if (co.offHidden >= 0 && co.maskHidden && ReadBoolProp(a, co.offHidden, co.maskHidden)) empty = true;
    // Filter out unused mapper-leftover doors parked outside BSP void (e.g. SP-Hotel D20..D23 at Z=1988, 1635 UU in sky!):
    // PointRegion.iLeaf (offset +4) < 0 means outside all BSP leaves; double-verify via void/no-floor probes so real doors never reject.
    if (!empty && co.offRegion >= 0 && ReadInt32(a, co.offRegion + 4) < 0 && g_fnSingleLineCheck && IsValidPtr(g_sess.level)) {
        const FVector zeroExt{0.0f, 0.0f, 0.0f};
        FCheckResult fh{};
        fh.Time = 1.0f;
        const FVector downEnd{loc.X, loc.Y, loc.Z - 180.0f};
        const bool hasFloorBelow = (g_fnSingleLineCheck(g_sess.level, &fh, a, &downEnd, &loc, kTraceFlagsStaticWorld, zeroExt) == 0 && fh.Time > 0.001f);
        int solidCnt = 0;
        const FVector hEnds[4] = {
            {loc.X + 96.0f, loc.Y, loc.Z},
            {loc.X - 96.0f, loc.Y, loc.Z},
            {loc.X, loc.Y + 96.0f, loc.Z},
            {loc.X, loc.Y - 96.0f, loc.Z},
        };
        for (int hi = 0; hi < 4; ++hi) {
            FCheckResult hh{};
            hh.Time = 1.0f;
            if (g_fnSingleLineCheck(g_sess.level, &hh, a, &hEnds[hi], &loc, kTraceFlagsStaticWorld, zeroExt) == 0 && hh.Time <= 0.001f) {
                ++solidCnt;
            }
        }
        if (!hasFloorBelow || solidCnt == 4) {
            empty = true;
        }
    }

    bool broken = false;
    if (CallBoolUFunc(obj, co.fnIsBroken, tmp)) broken = tmp;
    d.broken = broken;

    // Read physical DoorModel leaves first so we can detect instant swing motion (zero 0.9s IsOpen() lag!)
    d.models.clear();
    float maxYawDelta = 0.0f;
    float signedYawDelta = 0.0f;
    bool anyStaticMesh = false;
    auto tryAddModel = [&](char side, int32_t off) {
        if (off < 0) return;
        AActor* m = static_cast<AActor*>(ReadPtr(a, off));
        if (!IsActorVisibleLive(m)) return;
        const auto& mco = GetClassOffsets(g_fnGetClass(reinterpret_cast<const UObject*>(m)));
        if (mco.offStaticMesh >= 0) {
            void* sm = ReadPtr(m, mco.offStaticMesh);
            if (IsValidPtr(sm)) anyStaticMesh = true;
        }
        const FVector ml = ReadVec(m, mco.offLoc);
        const FRotator mr = ReadRot(m, mco.offRot);
        if (std::isfinite(ml.X) && std::isfinite(ml.Y)) {
            const int32_t myaw = mr.Yaw & 65535;
            d.models.push_back({side, ml.X, ml.Y, myaw});
            const float delta = MinDoorModelYawDeltaDeg(myaw, d.yaw);
            if (std::fabs(delta) > maxYawDelta) {
                maxYawDelta = std::fabs(delta);
                signedYawDelta = delta;
            }
        }
    };
    if (co.offDoorModel >= 0) tryAddModel('L', co.offDoorModel);
    if (co.offLeftModel >= 0) tryAddModel('L', co.offLeftModel);
    if (co.offRightModel >= 0) tryAddModel('R', co.offRightModel);
    if (d.models.size() >= 2) d.dbl = true;
    d.hadVisibleModel = !d.models.empty();
    d.hadStaticMesh = anyStaticMesh;
    d.detached = broken && d.models.empty();
    d.brokenFixed = broken && !d.detached && !co.brokenDoorInteractive;

    bool isClosing = false, isOpening = false, isOpen = false;
    CallBoolUFunc(obj, co.fnIsClosing, isClosing);
    CallBoolUFunc(obj, co.fnIsOpening, isOpening);
    CallBoolUFunc(obj, co.fnIsOpen, isOpen);

    // SWAT4 pre-spawns DeployedWedge and DeployedC2ChargeLeft/Right as hidden placeholders on every door!
    // Read wedge state BEFORE ResolveDoorPositionState so a wedged door with an aborted BeingBlasted
    // (stale PendingPosition/DesiredPosition/MR_Blasted) is never initialized as open.
    AActor* wedgePtr = (co.offDeployedWedge >= 0) ? static_cast<AActor*>(ReadPtr(a, co.offDeployedWedge)) : nullptr;
    d.wedged = IsActorVisibleLive(wedgePtr);
    if (!d.wedged && co.fnIsWedged && CallBoolUFunc(obj, co.fnIsWedged, tmp) && tmp) {
        d.wedged = true;
    }

    // Resolve exact DoorPosition (Closed / OpenLeft / OpenRight / FRTE PartialOpenLeft / PartialOpenRight)
    if (co.offDoorMoveReason >= 0) {
        const uint8_t mr = ReadByte(a, co.offDoorMoveReason);
        d.moveReason = (mr <= 2) ? mr : 0;
    }
    if (co.offDoorRamDamage >= 0) {
        const float rd = ReadFloat(a, co.offDoorRamDamage);
        d.ramDamage = (std::isfinite(rd) && rd >= 0.0f && rd < 1000.0f) ? rd : 0.0f;
    }
    const uint8_t initRawCurP = (co.offDoorCurPos >= 0) ? ReadByte(a, co.offDoorCurPos) : 0;
    const uint8_t initRawPendP = (co.offDoorPendPos >= 0) ? ReadByte(a, co.offDoorPendPos) : 0;
    if (!d.detached && d.wedged && !isOpen && !isOpening && initRawCurP == 0 && maxYawDelta <= 5.0f &&
        d.moveReason != 1 && ((initRawPendP >= 1 && initRawPendP <= 4) || d.moveReason == 2)) {
        d.abortedWedgedBlast = true;
    }
    ResolveDoorPositionState(a, obj, co, isClosing, isOpening, isOpen, broken && !d.abortedWedgedBlast, maxYawDelta, signedYawDelta,
                             d.open, d.openDir, d.doorPos, d.openAngleDeg);
    if (!d.detached && ((d.wedged && d.moveReason != 1) || d.abortedWedgedBlast) &&
        !isOpen && !isOpening && maxYawDelta <= 5.0f && initRawCurP == 0) {
        d.open = false;
        d.openDir = 0;
        d.doorPos = 0;
        d.openAngleDeg = 0.0f;
    }

    bool locked = false;
    if (CallBoolUFunc(obj, co.fnIsLocked, tmp)) locked = tmp;
    d.locked = locked;

    d.hasC2 = CaptureActiveC2Specs(a, co, d);

    // Check FRTE door BoobyTrap attachment (BoobyTrap_Door_IED / Frag / Claymore / Bomb / Flashbang / Alarm / Nuke)
    AActor* trapPtr = (co.offDoorBoobyTrap >= 0) ? static_cast<AActor*>(ReadPtr(a, co.offDoorBoobyTrap)) : nullptr;
    bool doorTrapped = (co.offDoorIsBoobyTrapped >= 0 && co.maskDoorIsBoobyTrapped &&
                        ReadBoolProp(a, co.offDoorIsBoobyTrapped, co.maskDoorIsBoobyTrapped));
    bool doorTripped = (co.offDoorBoobyTripped >= 0 && co.maskDoorBoobyTripped &&
                        ReadBoolProp(a, co.offDoorBoobyTripped, co.maskDoorBoobyTripped));
    if (IsValidPtr(trapPtr) && g_fnGetClass) {
        UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(trapPtr));
        if (IsValidPtr(tcls)) {
            const auto& tco = GetClassOffsets(tcls);
            if (IsActorLive(trapPtr, tco)) {
                const bool tActive = (tco.offTrapActive >= 0 && tco.maskTrapActive)
                    ? ReadBoolProp(trapPtr, tco.offTrapActive, tco.maskTrapActive)
                    : true;
                if (tActive && !doorTripped) doorTrapped = true;
                d.trapPtr = trapPtr;
                d.trapNameIdx = ReadInt32(trapPtr, 0x20);
                d.trapKind = ClassifyBoobyTrapKind(tco.className);
                d.trapRadius = ReadRwoDamageRadius(trapPtr, tco);
                if (d.trapKind == "flash" && d.trapRadius < 40.0f) d.trapRadius = 500.0f;
                const float qt = (tco.offTrapQualifyTime >= 0) ? ReadFloat(trapPtr, tco.offTrapQualifyTime) : 4.0f;
                d.trapQualifySec = (qt >= 0.5f && qt <= 30.0f) ? qt : 4.0f;
            }
        }
    }
    d.trapped = doorTrapped && !doorTripped;
    d.trapTripped = doorTripped;

    d.interactive = !empty && (!broken || co.brokenDoorInteractive);
}

static bool IsConcreteAmmoUFunc(UFunction* fn) noexcept {
    if (!IsValidPtr(fn)) return false;
    UObject* outer = SafeGetOuter(reinterpret_cast<UObject*>(fn));
    if (!IsValidPtr(outer)) return false;
    const std::string outerName = GetObjNameUtf8(outer);
    return _stricmp(outerName.c_str(), "Ammunition") != 0;
}

static std::string ReadWeaponAmmoString(UObject* wepObj, int32_t* outTotalRounds = nullptr,
                                        int32_t* outInMagRounds = nullptr, bool* outHasInMag = nullptr) {
    if (outTotalRounds) *outTotalRounds = -1;
    if (outInMagRounds) *outInMagRounds = -1;
    if (outHasInMag) *outHasInMag = false;
    if (!IsValidPtr(wepObj) || !g_fnGetClass) return {};
    const auto& wco = GetClassOffsets(g_fnGetClass(wepObj));
    if (wco.offWepAmmo < 0) return {};
    UObject* ammoObj = static_cast<UObject*>(ReadPtr(wepObj, wco.offWepAmmo));
    if (!IsValidPtr(ammoObj)) return {};
    const auto& aco = GetClassOffsets(g_fnGetClass(ammoObj));
    if (aco.isNoAmmo) return {};

    char buf[64] = {};
    // Pure-memory fast path for ClipBasedAmmo (zero ProcessEvent VM calls on 32Hz hot path!):
    // Verified in ClipBasedAmmo.uc: ClipRoundsRemaining[10] holds exact per-mag counts (-2 == INVALID_CLIP),
    // CurrentClip is active magazine index, ClipSize is magazine capacity.
    if (aco.isClipAmmo) {
        const int32_t magSize = (aco.offClipSize >= 0) ? ReadInt32(ammoObj, aco.offClipSize) : 0;
        const int32_t curClip = (aco.offCurrentClip >= 0) ? ReadInt32(ammoObj, aco.offCurrentClip) : -1;
        if (aco.offClipRoundsRem >= 0 && curClip >= 0 && curClip < 10 &&
            IsReadableRange(reinterpret_cast<const uint8_t*>(ammoObj) + aco.offClipRoundsRem, 10 * sizeof(int32_t))) {
            const int32_t inMag = ReadInt32(ammoObj, aco.offClipRoundsRem + curClip * 4);
            if (inMag >= 0 && inMag <= 500) {
                if (outInMagRounds) *outInMagRounds = inMag;
                if (outHasInMag) *outHasInMag = true;
                int32_t clipCount = 0;
                int32_t reserveMags = 0;
                int32_t reserveRounds = 0;
                for (int32_t ci = 0; ci < 10; ++ci) {
                    const int32_t cr = ReadInt32(ammoObj, aco.offClipRoundsRem + ci * 4);
                    if (cr == -2) break; // ClipBasedAmmo::INVALID_CLIP
                    clipCount = ci + 1;
                    if (ci == curClip) continue;
                    if (cr > 0 && cr <= 500) {
                        ++reserveMags;
                        reserveRounds += cr;
                    }
                }
                if (outTotalRounds) *outTotalRounds = inMag + reserveRounds;
                if (magSize > 0 && clipCount > 0) {
                    std::snprintf(buf, sizeof(buf), "%d/%d +%d(%d)", inMag, magSize, reserveRounds, reserveMags);
                } else if (magSize > 0) {
                    std::snprintf(buf, sizeof(buf), "%d/%d", inMag, magSize);
                } else {
                    std::snprintf(buf, sizeof(buf), "%d", inMag);
                }
                return buf;
            }
        }
    }

    // Pure-memory fast path for RoundBasedAmmo (shotguns, grenade launchers, pepper-ball, beanbag, taser):
    if (aco.isRoundAmmo && aco.offCurrentRounds >= 0) {
        const int32_t inMag = ReadInt32(ammoObj, aco.offCurrentRounds);
        if (inMag >= 0 && inMag <= 5000) {
            if (outInMagRounds) *outInMagRounds = inMag;
            if (outHasInMag) *outHasInMag = true;
            int32_t reserve = (aco.offReserveRounds >= 0) ? ReadInt32(ammoObj, aco.offReserveRounds) : 0;
            if (reserve < 0 || reserve > 5000) reserve = 0;
            if (outTotalRounds) *outTotalRounds = inMag + reserve;
            if (reserve > 0) std::snprintf(buf, sizeof(buf), "%d+%d", inMag, reserve);
            else std::snprintf(buf, sizeof(buf), "%d", inMag);
            return buf;
        }
    }

    // Fallback for custom non-standard SwatAmmo subclasses: guard against abstract Ammunition::* { assert(false); }!
    int32_t inMag = -1;
    if (IsConcreteAmmoUFunc(aco.fnRoundsRemaining)) {
        int32_t rr = -1;
        if (CallIntUFunc(ammoObj, aco.fnRoundsRemaining, rr)) {
            inMag = rr;
            if (outInMagRounds) *outInMagRounds = rr;
            if (outHasInMag) *outHasInMag = true;
        }
    }
    if (aco.isClipAmmo) {
        int32_t magSize = (aco.offClipSize >= 0) ? ReadInt32(ammoObj, aco.offClipSize) : 0;
        if (magSize <= 0 && IsConcreteAmmoUFunc(aco.fnGetMagSizeClip)) {
            int32_t ms = 0;
            if (CallIntUFunc(ammoObj, aco.fnGetMagSizeClip, ms)) magSize = ms;
        }
        int32_t curClip = (aco.offCurrentClip >= 0) ? ReadInt32(ammoObj, aco.offCurrentClip) : 0;
        if (IsConcreteAmmoUFunc(aco.fnGetCurrentClip)) {
            int32_t cc = 0;
            if (CallIntUFunc(ammoObj, aco.fnGetCurrentClip, cc)) curClip = cc;
        }
        int32_t clipCount = 0;
        if (IsConcreteAmmoUFunc(aco.fnGetClipCount)) {
            int32_t cnt = 0;
            if (CallIntUFunc(ammoObj, aco.fnGetClipCount, cnt)) clipCount = cnt;
        }
        if (clipCount < 0) clipCount = 0;
        if (clipCount > 10) clipCount = 10;
        if (inMag < 0 && aco.offClipRoundsRem >= 0 && curClip >= 0 && curClip < clipCount) {
            inMag = ReadInt32(ammoObj, aco.offClipRoundsRem + curClip * 4);
        }
        if (inMag < 0 || inMag > 500) return {};
        int32_t reserveMags = 0;
        int32_t reserveRounds = 0;
        if (aco.offClipRoundsRem >= 0 && clipCount > 0) {
            for (int32_t ci = 0; ci < clipCount; ++ci) {
                if (ci == curClip) continue;
                const int32_t cr = ReadInt32(ammoObj, aco.offClipRoundsRem + ci * 4);
                if (cr > 0 && cr <= 500) {
                    ++reserveMags;
                    reserveRounds += cr;
                }
            }
        }
        if (outTotalRounds) *outTotalRounds = inMag + reserveRounds;
        if (magSize > 0 && clipCount > 0) {
            std::snprintf(buf, sizeof(buf), "%d/%d +%d(%d)", inMag, magSize, reserveRounds, reserveMags);
        } else if (magSize > 0) {
            std::snprintf(buf, sizeof(buf), "%d/%d", inMag, magSize);
        } else {
            std::snprintf(buf, sizeof(buf), "%d", inMag);
        }
        return buf;
    }
    if (aco.isRoundAmmo) {
        if (inMag < 0 && aco.offCurrentRounds >= 0) inMag = ReadInt32(ammoObj, aco.offCurrentRounds);
        if (inMag < 0 || inMag > 5000) return {};
        int32_t reserve = (aco.offReserveRounds >= 0) ? ReadInt32(ammoObj, aco.offReserveRounds) : 0;
        if (IsConcreteAmmoUFunc(aco.fnGetReserveRounds)) {
            int32_t rv = 0;
            if (CallIntUFunc(ammoObj, aco.fnGetReserveRounds, rv)) reserve = rv;
        }
        if (reserve < 0 || reserve > 5000) reserve = 0;
        if (outTotalRounds) *outTotalRounds = inMag + reserve;
        if (reserve > 0) std::snprintf(buf, sizeof(buf), "%d+%d", inMag, reserve);
        else std::snprintf(buf, sizeof(buf), "%d", inMag);
        return buf;
    }
    if (inMag >= 0 && inMag <= 5000) {
        if (outTotalRounds) *outTotalRounds = inMag;
        std::snprintf(buf, sizeof(buf), "%d", inMag);
        return buf;
    }
    return {};
}

static std::string ReadPlayerInventoryString(AActor* pawn, const ClassOffsets& co,
                                             std::unordered_map<std::string, int32_t>* outTacCounts = nullptr) {
    if (outTacCounts) outTacCounts->clear();
    if (!g_cfg.recordLoadouts || (!co.isSwatPlayer && !co.isSwatOfficer) || co.offLoadOut < 0) return {};
    UObject* loObj = static_cast<UObject*>(ReadPtr(pawn, co.offLoadOut));
    if (!IsValidPtr(loObj) || !g_fnGetClass) return {};
    const auto& lco = GetClassOffsets(g_fnGetClass(loObj));
    if (lco.offPocketEquip < 0) return {};

    auto readPocketObj = [&](int idx) -> UObject* {
        UObject* item = static_cast<UObject*>(ReadPtr(loObj, lco.offPocketEquip + idx * 4));
        return IsValidPtr(item) ? item : nullptr;
    };

    std::string out;
    auto appendKV = [&](const std::string& k, const std::string& v) {
        if (k.empty() || v.empty()) return;
        if (!out.empty()) out.push_back('|');
        // Strip delimiter chars from item name defensively
        for (char c : k) out.push_back((c == '|' || c == '=') ? ' ' : c);
        out.push_back('=');
        out += v;
    };

    if (UObject* priObj = readPocketObj(0)) {
        std::string pa = ReadWeaponAmmoString(priObj);
        if (!pa.empty()) appendKV("@P", pa);
    }
    if (UObject* secObj = readPocketObj(2)) {
        std::string sa = ReadWeaponAmmoString(secObj);
        if (!sa.empty()) appendKV("@S", sa);
    }

    // Aggregate tactical / breaching / lightstick remaining counts preserving slot order
    std::vector<std::pair<std::string, int32_t>> itemCounts;
    auto addItemCount = [&](const std::string& nm, int32_t cnt) {
        for (auto& kv : itemCounts) {
            if (kv.first == nm) { kv.second += cnt; return; }
        }
        itemCounts.emplace_back(nm, cnt);
    };

    auto isEmptyGearPlaceholder = [](UClass* icls, const std::string& nm) -> bool {
        if (nm.empty()) return true;
        if (IsValidPtr(icls) && ClassInheritsNameI(icls, L"NoEquipment")) return true;
        if (_stricmp(nm.c_str(), "None") == 0 ||
            _stricmp(nm.c_str(), "No Equipment") == 0 ||
            _stricmp(nm.c_str(), "NoEquipment") == 0 ||
            _stricmp(nm.c_str(), "Nothing") == 0 ||
            _stricmp(nm.c_str(), "Empty") == 0) {
            return true;
        }
        return false;
    };

    std::vector<UObject*> seenItems;
    seenItems.reserve(16);
    auto countTacticalItem = [&](UObject* item, bool skipIfZeroNew) {
        if (!IsValidPtr(item) || !g_fnGetClass) return;
        for (UObject* prev : seenItems) {
            if (prev == item) return;
        }
        seenItems.push_back(item);
        UClass* icls = g_fnGetClass(item);
        if (!IsValidPtr(icls)) return;
        const auto& ico = GetClassOffsets(icls);
        if (ico.offDeleteMe >= 0 && ico.maskDeleteMe && ReadBoolProp(item, ico.offDeleteMe, ico.maskDeleteMe)) return;
        std::string nm = FriendlyEquipmentName(item);
        if (isEmptyGearPlaceholder(icls, nm)) return;

        // Check HandheldEquipment availability FIRST (before FiredWeapon ammo):
        // SwatPlayer pre-spawns GivenPepperSpray with IsAvailable()==false / AvailableCount==0 even though its
        // PepperSprayAmmo starts with 20 rounds — skipping unavailable Given* items prevents phantom "Pepper Spray x20"!
        bool isAvail = true;
        if (ico.fnIsAvailable) {
            bool av = true;
            if (CallBoolUFunc(item, ico.fnIsAvailable, av)) isAvail = av;
        } else if (ico.offAvailable >= 0 && ico.maskAvailable) {
            isAvail = ReadBoolProp(item, ico.offAvailable, ico.maskAvailable);
        }

        int32_t availCnt = -1;
        if (ico.fnGetAvailableCount) {
            int32_t c = -1;
            if (CallIntUFunc(item, ico.fnGetAvailableCount, c)) availCnt = c;
        } else if (ico.offAvailableCount >= 0) {
            availCnt = ReadInt32(item, ico.offAvailableCount);
        }

        // 1) FiredWeapon-based tactical items (Breaching Shotgun, Pepper Spray, Taser, HK69 GL, PepperBall)
        int32_t totalAmmo = -1;
        if (ico.offWepAmmo >= 0) {
            if (!isAvail || availCnt == 0) {
                totalAmmo = 0;
            } else {
                std::string wa = ReadWeaponAmmoString(item, &totalAmmo);
                (void)wa;
            }
            if (totalAmmo >= 0) {
                if (skipIfZeroNew && totalAmmo <= 0) {
                    bool exists = false;
                    for (const auto& kv : itemCounts) { if (kv.first == nm) { exists = true; break; } }
                    if (!exists) return;
                }
                addItemCount(nm, totalAmmo);
                return;
            }
        }

        // 2) HandheldEquipment consumables (Stinger, Flashbang, CS Gas, Wedge, C2, Lightstick, Medic Pouch)
        int32_t cnt = 0;
        if (!isAvail) {
            cnt = 0;
        } else if (availCnt >= 0 && availCnt <= 500) {
            cnt = availCnt;
        } else {
            cnt = 1;
        }
        if (skipIfZeroNew && cnt <= 0) {
            bool exists = false;
            for (const auto& kv : itemCounts) { if (kv.first == nm) { exists = true; break; } }
            if (!exists) return;
        }
        addItemCount(nm, cnt);
    };

    const int pockets[] = {9, 4, 5, 6, 7, 8, 24};
    for (int p : pockets) {
        countTacticalItem(readPocketObj(p), false);
    }

    // FRTE2 EliteLoadout.GivenEquipment (reclaimed door wedges via FRTEGiveReclaimedWedge & passed items via GivenEquipmentFromPawn)
    if (lco.offGivenEquip >= 0) {
        void* gData = ReadPtr(loObj, lco.offGivenEquip);
        const int32_t gNum = ReadInt32(loObj, lco.offGivenEquip + 4);
        const int32_t gMax = ReadInt32(loObj, lco.offGivenEquip + 8);
        if (IsValidPtr(gData) && gNum > 0 && gNum <= 64 && gNum <= gMax &&
            IsReadableRange(gData, static_cast<size_t>(gNum) * sizeof(void*))) {
            auto** arr = static_cast<UObject**>(gData);
            for (int32_t gi = 0; gi < gNum; ++gi) {
                countTacticalItem(arr[gi], true);
            }
        }
    }

    // FRTE2 / SEF Dedicated & Listen Server MP: GivenEquipmentFromPawn increments SwatPlayer.Given* slots directly
    if (co.isSwatPlayer) {
        const int32_t givenOffs[6] = {
            co.offGivenFlashbangs, co.offGivenGas, co.offGivenStinger,
            co.offGivenC2, co.offGivenWedge, co.offGivenPepperSpray
        };
        for (int32_t goff : givenOffs) {
            if (goff >= 0) {
                countTacticalItem(static_cast<UObject*>(ReadPtr(pawn, goff)), true);
            }
        }
    }

    for (const auto& kv : itemCounts) {
        appendKV(kv.first, std::to_string(kv.second));
        if (outTacCounts) (*outTacCounts)[kv.first] = kv.second;
    }
    return out;
}

static std::string NormalizeTransferItemKey(const std::string& raw) {
    if (raw.empty()) return {};
    if (ContainsAsciiI(raw, "wedge") || raw.find("\xE9\x97\xA8\xE6\xA5\x94") != std::string::npos ||
        raw.find("\xE9\x98\xBB\xE9\x97\xA8") != std::string::npos) return "wedge";
    if (ContainsAsciiI(raw, "optiwand") || raw.find("\xE7\xAA\xA5\xE9\x95\x9C") != std::string::npos ||
        raw.find("\xE5\x85\x89\xE7\xBA\xA4") != std::string::npos) return "optiwand";
    if (ContainsAsciiI(raw, "c2") || ContainsAsciiI(raw, "breachcharge")) return "c2";
    if (ContainsAsciiI(raw, "flash") || ContainsAsciiI(raw, "9bang") || ContainsAsciiI(raw, "ninebang") ||
        ContainsAsciiI(raw, "m84") || raw.find("\xE9\x97\xAA\xE5\x85\x89") != std::string::npos ||
        raw.find("\xE8\xBF\x9E\xE9\x97\xAA") != std::string::npos) return "flash";
    if (ContainsAsciiI(raw, "cs gas") || ContainsAsciiI(raw, "csgas") || ContainsAsciiI(raw, "tear") ||
        raw.find("\xE7\x93\xA6\xE6\x96\xAF") != std::string::npos || raw.find("\xE5\x82\xAC\xE6\xB3\xAA") != std::string::npos) return "gas";
    if (ContainsAsciiI(raw, "sting") || raw.find("\xE9\x9C\x87\xE6\x92\xBC") != std::string::npos ||
        raw.find("\xE5\x88\xBA\xE7\x97\x9B") != std::string::npos) return "sting";
    if (ContainsAsciiI(raw, "pepper") && !ContainsAsciiI(raw, "ball") && !ContainsAsciiI(raw, "gun") &&
        !ContainsAsciiI(raw, "launcher")) return "pepper";
    if (raw.find("\xE8\x83\xA1\xE6\xA4\x92\xE5\x96\xB7") != std::string::npos) return "pepper";
    if (ContainsAsciiI(raw, "smoke") || raw.find("\xE7\x83\x9F\xE9\x9B\xBE") != std::string::npos) return "smoke";
    if (ContainsAsciiI(raw, "frag") || ContainsAsciiI(raw, "m67") || raw.find("\xE7\xA0\xB4\xE7\x89\x87") != std::string::npos ||
        raw.find("\xE6\x89\x8B\xE9\x9B\xB7") != std::string::npos) return "frag";
    if (ContainsAsciiI(raw, "lightstick") || ContainsAsciiI(raw, "chemlight") ||
        raw.find("\xE8\x8D\xA7\xE5\x85\x89\xE6\xA3\x92") != std::string::npos) return "lightstick";
    if (ContainsAsciiI(raw, "fielddress") || ContainsAsciiI(raw, "bandage") || ContainsAsciiI(raw, "medkit") ||
        ContainsAsciiI(raw, "medpack") || ContainsAsciiI(raw, "tourniquet") || ContainsAsciiI(raw, "firstaid") ||
        raw.find("\xE6\xAD\xA2\xE8\xA1\x80") != std::string::npos || raw.find("\xE7\xBB\xB7\xE5\xB8\xA6") != std::string::npos ||
        raw.find("\xE5\x8C\xBB\xE7\x96\x97") != std::string::npos) return "medkit";
    // Skip gun/launcher weapons (breaching shotgun, HK69, taser, pepperball) so firing ammo never looks like an item pass
    if (ContainsAsciiI(raw, "shotgun") || ContainsAsciiI(raw, "breach") || ContainsAsciiI(raw, "shorty") ||
        ContainsAsciiI(raw, "supershort") || ContainsAsciiI(raw, "taser") || ContainsAsciiI(raw, "launcher") ||
        ContainsAsciiI(raw, "hk69") || ContainsAsciiI(raw, "arwen") || ContainsAsciiI(raw, "ball") ||
        raw.find("\xE6\xA6\xB4\xE5\xBC\xB9") != std::string::npos || raw.find("\xE9\x9C\xB0\xE5\xBC\xB9") != std::string::npos ||
        raw.find("\xE7\x94\xB5\xE5\x87\xBB") != std::string::npos || raw.find("\xE8\x83\xA1\xE6\xA4\x92\xE7\x90\x83") != std::string::npos ||
        raw.find("\xE7\xA0\xB4\xE9\x97\xA8") != std::string::npos) return {};
    std::string low;
    for (unsigned char c : raw) {
        if (c == '(' || c == '[') break;
        if (c >= 'A' && c <= 'Z') low.push_back(static_cast<char>(c - 'A' + 'a'));
        else if (c != ' ' && c != '\t') low.push_back(static_cast<char>(c));
    }
    return low;
}

static std::string CleanTransferDisplayName(const std::string& raw, const std::string& norm) {
    // Strip pack-size suffixes like "(x4)", " (x2)", "[1+15]" for crisp map callout labels (e.g. "Reclaimed Wedge", "Gave C2")
    std::string s = raw;
    const size_t p1 = s.find('(');
    if (p1 != std::string::npos && p1 > 0) s = s.substr(0, p1);
    const size_t p2 = s.find('[');
    if (p2 != std::string::npos && p2 > 0) s = s.substr(0, p2);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    // Strip trailing pack suffix (UTF-8 "bao"/pack) or " Pack" on single-item handoffs/reclaims (e.g. "Wedge Pack" -> "Wedge")
    if (norm != "medkit" && !s.empty()) {
        if (s.size() > 3 && s.compare(s.size() - 3, 3, "\xE5\x8C\x85") == 0) {
            s.erase(s.size() - 3);
        } else if (s.size() > 5 && ContainsAsciiI(s.substr(s.size() - 5), " pack")) {
            s.erase(s.size() - 5);
        }
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    }
    if (!s.empty()) return s;
    if (norm == "wedge") return "\xE9\x97\xA8\xE6\xA5\x94";
    if (norm == "c2") return "C2";
    if (norm == "flash") return "\xE9\x97\xAA\xE5\x85\x89\xE5\xBC\xB9";
    if (norm == "gas") return "\xE5\x82\xAC\xE6\xB3\xAA\xE7\x93\xA6\xE6\x96\xAF";
    if (norm == "sting") return "\xE9\x9C\x87\xE6\x92\xBC\xE5\xBC\xB9";
    if (norm == "pepper") return "\xE8\x83\xA1\xE6\xA4\x92\xE5\x96\xB7\xE9\x9B\xBE";
    if (norm == "optiwand") return "\xE7\xAA\xA5\xE8\xA7\x86\xE9\x95\x9C";
    return raw;
}

static void ProcessEquipmentTransfersAndReclaims(int32_t tMs) {
    if (!g_sess.arch) return;
    auto pruneVec = [&](std::vector<ActiveSession::ItemDeltaSample>& v) {
        v.erase(std::remove_if(v.begin(), v.end(), [&](const ActiveSession::ItemDeltaSample& s) {
            return s.consumed || (tMs - s.tMs) > 1100;
        }), v.end());
    };
    pruneVec(g_sess.recentItemLosses);
    pruneVec(g_sess.recentItemGains);
    if (g_sess.recentItemGains.empty()) return;

    auto wasSelfConsumed = [&](const ActiveSession::ItemDeltaSample& loss) -> bool {
        const auto& evs = g_sess.arch->events;
        for (auto rit = evs.rbegin(); rit != evs.rend(); ++rit) {
            if (loss.tMs - rit->tMs > 950) break;
            if (rit->tMs - loss.tMs > 250) continue;
            if (rit->actorId != loss.unitId) continue;
            if (loss.itemNorm == "wedge" && (rit->type == "door_wedge" ||
                (rit->type == "action_end" && rit->gadget == "wedge_place" && rit->text != "interrupted"))) return true;
            if (loss.itemNorm == "c2" && (rit->type == "door_c2_plant" ||
                (rit->type == "action_end" && rit->gadget == "c2_plant" && rit->text != "interrupted"))) return true;
            if (loss.itemNorm == "pepper" && rit->type == "pepper_spray") return true;
            if ((loss.itemNorm == "flash" || loss.itemNorm == "gas" || loss.itemNorm == "sting" ||
                 loss.itemNorm == "smoke" || loss.itemNorm == "frag" || loss.itemNorm == "lightstick") &&
                (rit->type == "throw_release" || rit->type == "grenade_detonate")) return true;
            if (loss.itemNorm == "medkit" && rit->type == "action_end" &&
                (rit->gadget == "heal_self" || rit->gadget == "heal_other") && rit->text != "interrupted") return true;
        }
        return false;
    };

    for (auto& g : g_sess.recentItemGains) {
        if (g.consumed) continue;

        // 1. Try pairing with a nearby teammate who lost the same item category (Player<->Player, Player<->AI Officer)
        int bestIdx = -1;
        float bestDist = 270.0f;
        for (size_t li = 0; li < g_sess.recentItemLosses.size(); ++li) {
            const auto& l = g_sess.recentItemLosses[li];
            if (l.consumed || l.unitId == g.unitId || l.itemNorm != g.itemNorm) continue;
            if (std::abs(l.tMs - g.tMs) > 950) continue;
            if (std::fabs(l.z - g.z) > 130.0f) continue;
            const float d2 = std::hypot(l.x - g.x, l.y - g.y);
            if (d2 >= bestDist) continue;
            if (wasSelfConsumed(l)) continue;
            bestDist = d2;
            bestIdx = static_cast<int>(li);
        }
        if (bestIdx >= 0) {
            auto& l = g_sess.recentItemLosses[static_cast<size_t>(bestIdx)];
            l.consumed = true;
            g.consumed = true;
            ReplayEvent ev{};
            ev.tMs = tMs;
            ev.type = "item_give";
            ev.actorId = l.unitId;
            ev.targetId = g.unitId;
            ev.gadget = g.itemNorm;
            ev.weapon = CleanTransferDisplayName(!g.itemName.empty() ? g.itemName : l.itemName, g.itemNorm);
            ev.x = l.x; ev.y = l.y; ev.z = l.z;
            ev.tx = g.x; ev.ty = g.y; ev.tz = g.z;
            ev.hasEnd = true;
            g_sess.arch->events.push_back(std::move(ev));
            continue;
        }

        // 2. Unpaired Door Wedge (or C2 if modded) gain -> Reclaimed Door Wedge (DeployedWedgeBase::OnUsedByToolkit -> FRTEGiveReclaimedWedge)!
        if (g.itemNorm == "wedge" || g.itemNorm == "c2") {
            std::string matchedDoor;
            bool matchedReclaim = false;
            const auto& evs = g_sess.arch->events;
            for (auto rit = evs.rbegin(); rit != evs.rend(); ++rit) {
                if (g.tMs - rit->tMs > 1500) break;
                if (g.itemNorm == "wedge") {
                    if (rit->type == "door_unwedge" &&
                        (rit->actorId.empty() || rit->actorId == g.unitId) &&
                        std::fabs(rit->z - g.z) <= 130.0f &&
                        std::hypot(rit->x - g.x, rit->y - g.y) <= 230.0f) {
                        matchedReclaim = true;
                        matchedDoor = rit->doorId;
                        break;
                    }
                    if (rit->type == "action_end" && rit->actorId == g.unitId &&
                        rit->gadget == "wedge_remove" && rit->text != "interrupted") {
                        matchedReclaim = true;
                        if (!rit->doorId.empty()) matchedDoor = rit->doorId;
                        break;
                    }
                } else if (g.itemNorm == "c2") {
                    if (rit->type == "action_end" && rit->actorId == g.unitId &&
                        rit->gadget == "c2_disarm" && rit->text != "interrupted") {
                        matchedReclaim = true;
                        if (!rit->doorId.empty()) matchedDoor = rit->doorId;
                        break;
                    }
                    if (rit->type == "door_c2_remove" &&
                        (rit->actorId.empty() || rit->actorId == g.unitId) &&
                        std::fabs(rit->z - g.z) <= 130.0f &&
                        std::hypot(rit->x - g.x, rit->y - g.y) <= 230.0f) {
                        matchedReclaim = true;
                        matchedDoor = rit->doorId;
                        break;
                    }
                }
            }
            if (matchedReclaim || (g.itemNorm == "wedge" && (tMs - g.tMs) >= 320)) {
                g.consumed = true;
                ReplayEvent ev{};
                ev.tMs = tMs;
                ev.type = "item_reclaim";
                ev.actorId = g.unitId;
                ev.gadget = g.itemNorm;
                ev.weapon = CleanTransferDisplayName(g.itemName, g.itemNorm);
                ev.doorId = matchedDoor;
                ev.x = g.x; ev.y = g.y; ev.z = g.z;
                g_sess.arch->events.push_back(std::move(ev));
            }
        }
    }
    pruneVec(g_sess.recentItemLosses);
    pruneVec(g_sess.recentItemGains);
}

static void CapturePlayerLoadout(AActor* pawn, const ClassOffsets& co, LoadoutInfo& out) {
    if (!g_cfg.recordLoadouts || out.captured || co.offLoadOut < 0) return;
    UObject* loObj = static_cast<UObject*>(ReadPtr(pawn, co.offLoadOut));
    if (!IsValidPtr(loObj) || !g_fnGetClass) return;
    const auto& lco = GetClassOffsets(g_fnGetClass(loObj));
    if (lco.offPocketEquip < 0) return;

    // Verified Engine.u Pocket enum order:
    // 0:PrimaryWeapon 1:PrimaryAmmo 2:SecondaryWeapon 3:SecondaryAmmo
    // 4..8:EquipOne..EquipFive 9:Breaching 10:BodyArmor 11:HeadArmor 24:Lightstick
    auto readPocketObj = [&](int idx) -> UObject* {
        UObject* item = static_cast<UObject*>(ReadPtr(loObj, lco.offPocketEquip + idx * 4));
        return IsValidPtr(item) ? item : nullptr;
    };
    auto readPocket = [&](int idx) -> std::string {
        UObject* item = readPocketObj(idx);
        return item ? FriendlyEquipmentName(item) : std::string{};
    };
    auto readWeaponAmmoFallback = [&](UObject* wepObj) -> std::string {
        if (!IsValidPtr(wepObj) || !g_fnGetClass) return {};
        const auto& wco = GetClassOffsets(g_fnGetClass(wepObj));
        if (wco.offWepAmmo < 0) return {};
        UObject* ammo = static_cast<UObject*>(ReadPtr(wepObj, wco.offWepAmmo));
        return IsValidPtr(ammo) ? FriendlyEquipmentName(ammo) : std::string{};
    };

    UObject* priObj = readPocketObj(0);
    UObject* secObj = readPocketObj(2);
    out.primary = priObj ? FriendlyEquipmentName(priObj) : std::string{};
    out.primaryAmmo = readPocket(1);
    if (out.primaryAmmo.empty()) out.primaryAmmo = readWeaponAmmoFallback(priObj);
    out.secondary = secObj ? FriendlyEquipmentName(secObj) : std::string{};
    out.secondaryAmmo = readPocket(3);
    if (out.secondaryAmmo.empty()) out.secondaryAmmo = readWeaponAmmoFallback(secObj);
    auto isPlaceholderEquipObj = [&](UObject* item, const std::string& nm) -> bool {
        if (nm.empty()) return true;
        if (IsValidPtr(item) && g_fnGetClass) {
            UClass* icls = g_fnGetClass(item);
            if (IsValidPtr(icls) && ClassInheritsNameI(icls, L"NoEquipment")) return true;
        }
        return (_stricmp(nm.c_str(), "None") == 0 ||
                _stricmp(nm.c_str(), "No Equipment") == 0 ||
                _stricmp(nm.c_str(), "NoEquipment") == 0 ||
                _stricmp(nm.c_str(), "Nothing") == 0 ||
                _stricmp(nm.c_str(), "Empty") == 0);
    };
    auto readTacticalPocket = [&](int idx) -> std::string {
        UObject* item = readPocketObj(idx);
        if (!item) return {};
        std::string nm = FriendlyEquipmentName(item);
        return isPlaceholderEquipObj(item, nm) ? std::string{} : nm;
    };

    out.breaching = readTacticalPocket(9);
    out.armor = readPocket(10);
    out.helmet = readPocket(11);
    out.tactical.clear();
    for (int p = 4; p <= 8; ++p) {
        std::string t = readTacticalPocket(p);
        if (!t.empty()) out.tactical.push_back(std::move(t));
    }
    std::string ls = readTacticalPocket(24);
    if (!ls.empty()) out.tactical.push_back(std::move(ls));

    if (!out.primary.empty() || !out.secondary.empty() || !out.tactical.empty() || !out.armor.empty()) {
        out.captured = true;
    }
}

static void UpgradeUnitThreat(UnitMeta& um, const std::string& gadgetKind, bool isBomber) {
    if (um.role == "player" || um.role == "hostage") return;
    if (isBomber || gadgetKind == "suicide_vest") {
        um.threat = "bomber";
    } else if (gadgetKind == "rpg") {
        if (um.threat != "bomber") um.threat = "rpg";
    } else if (gadgetKind == "gl" || gadgetKind == "frag") {
        if (um.threat.empty()) um.threat = "gl";
    }
}

static void CaptureEnemyLoadout(AActor* enemy, const ClassOffsets& co, UnitMeta& um) {
    // Note: Do NOT infer suicide bomber from Pawn class name (SwatMarineBomber is also used for regular SP-Hotel rifle/GL heavies!).
    // Threat is upgraded authoritatively from actual SuicideVest / ExplosiveArmor / Killself / RPGLauncher / GL loadout items.
    if (!g_cfg.recordLoadouts || um.loadout.captured) return;
    auto inspectWep = [&](UObject* w, std::string& outSlot) {
        if (!IsValidPtr(w) || !g_fnGetClass) return;
        outSlot = FriendlyEquipmentName(w);
        UClass* wcls = g_fnGetClass(w);
        if (IsValidPtr(wcls)) {
            const auto& wco = GetClassOffsets(wcls);
            UpgradeUnitThreat(um, wco.gadgetKind, false);
        }
    };
    if (co.offPrimaryWep >= 0) {
        inspectWep(static_cast<UObject*>(ReadPtr(enemy, co.offPrimaryWep)), um.loadout.primary);
    }
    if (co.offBackupWep >= 0) {
        inspectWep(static_cast<UObject*>(ReadPtr(enemy, co.offBackupWep)), um.loadout.secondary);
    }
    if (!um.loadout.primary.empty() || !um.loadout.secondary.empty()) {
        um.loadout.captured = true;
    }
}

// Resolve authoritative player team & CO-OP squad element across ALL SWAT4 versions & mods:
//   - Vanilla 1.1 (Content): NetTeamA(0)/NetTeamB(1, TeamIndex=0!), NetPlayerTeamA/NetPlayerTeamB (no COOP Red/Blue)
//   - SWAT4X 1.0 (TSS) / SSF / MarkMod / AMMod / SEF / FR / FR-BFHLR / FRTE:
//       PVP:  NetTeamA(0)/NetPlayerTeamA -> team="swat" | NetTeamB(1)/NetPlayerTeamB -> team="sus"
//       COOP: NetTeamCoopBlue(0) -> team="swat", squad="blue"
//             NetTeamCoopRed(2)  -> team="swat", squad="red"  (both share Pawn class NetPlayerCoop!)
//             NetTeamCoopSuspects(1)/NetPlayerCoopSuspects -> team="sus", squad=""
//   - Also falls back to Pawn.Controller->PlayerReplicationInfo when Pawn.PRI is not attached yet.
struct ResolvedPlayerId {
    std::string name;
    std::string team;   // "swat" | "sus"
    std::string squad;  // "" | "blue" | "red"
    int32_t swatPlayerId = 0;
    int32_t priPlayerId = -1;
    bool isVip = false;
    bool isLeader = false;
    bool hasPri = false;
    bool hasTeam = false;
    bool teamAuthoritative = false;
    bool squadAuthoritative = false;
};

static bool ResolveTeamFromTeamInfo(UObject* tm, bool isCoopSession,
                                      std::string& outTeam, std::string& outSquad,
                                      bool& outAuthoritative, int32_t& outRawTeamNum) {
    if (!IsValidPtr(tm) || !g_fnGetClass) return false;
    UClass* tcls = g_fnGetClass(tm);
    if (!IsValidPtr(tcls)) return false;
    const auto& tco = GetClassOffsets(tcls);
    if (tco.isTeamCoopRed) {
        outTeam = "swat";
        outSquad = "red";
        outAuthoritative = true;
        outRawTeamNum = 2;
        return true;
    }
    if (tco.isTeamCoopBlue) {
        outTeam = "swat";
        outSquad = "blue";
        outAuthoritative = true;
        outRawTeamNum = 0;
        return true;
    }
    if (tco.isTeamCoopSuspects || tco.isTeamPvpSuspects) {
        outTeam = "sus";
        outSquad.clear();
        outAuthoritative = true;
        outRawTeamNum = 1;
        return true;
    }
    if (tco.isTeamPvpSwat) {
        outTeam = "swat";
        outSquad.clear();
        outAuthoritative = true;
        outRawTeamNum = 0;
        return true;
    }
    int32_t tmNum = -1;
    if (tco.fnTeamGetTeamNumber && CallIntUFunc(tm, tco.fnTeamGetTeamNumber, tmNum) && tmNum >= 0) {
        outRawTeamNum = tmNum;
    } else if (tco.offTeamIndex >= 0) {
        const int32_t tidx = ReadInt32(tm, tco.offTeamIndex);
        if (tidx >= 0) outRawTeamNum = tidx;
    }
    if (outRawTeamNum == 2) {
        outTeam = "swat";
        outSquad = "red";
        return true;
    }
    if (outRawTeamNum == 1) {
        if (isCoopSession) {
            outTeam = "swat";
            outSquad = "red";
        } else {
            outTeam = "sus";
            outSquad.clear();
        }
        return true;
    }
    if (outRawTeamNum == 0) {
        outTeam = "swat";
        if (isCoopSession) outSquad = "blue";
        else outSquad.clear();
        return true;
    }
    return false;
}

static ResolvedPlayerId ResolvePlayerIdentity(AActor* a, const ClassOffsets& co, bool readName) {
    ResolvedPlayerId res{};
    res.team = "swat";
    res.isVip = (co.offVipBool >= 0 && co.maskVipBool && ReadBoolProp(a, co.offVipBool, co.maskVipBool));
    if (co.offSwatPlayerId >= 0) {
        const int32_t spid = ReadInt32(a, co.offSwatPlayerId);
        if (spid > 0 && spid < 1000000) res.swatPlayerId = spid;
    }

    const bool isCoopSession = (g_sess.arch && g_sess.arch->isCoop) || co.isCoopPlayer;
    bool explicitSuspect = co.isSuspectPlayer;
    bool explicitSwat = co.isSwatTeamPlayer;
    int32_t rawTeamNum = -1;

    // Authoritative PVP Pawn class immediately locks team at spawn tick 0 (even before PRI.Team attaches!)
    if (co.isSuspectPlayer) {
        res.team = "sus";
        res.squad.clear();
        res.hasTeam = true;
        res.teamAuthoritative = true;
        res.squadAuthoritative = true;
        rawTeamNum = 1;
    } else if (co.isSwatTeamPlayer) {
        res.team = "swat";
        res.squad.clear();
        res.hasTeam = true;
        res.teamAuthoritative = true;
        res.squadAuthoritative = true;
        rawTeamNum = 0;
    }

    // Locate PRI from Pawn.PlayerReplicationInfo, falling back to Pawn.Controller->PlayerReplicationInfo
    UObject* pri = (co.offPRI >= 0) ? static_cast<UObject*>(ReadPtr(a, co.offPRI)) : nullptr;
    if (!IsValidPtr(pri) && co.offController >= 0 && g_fnGetClass) {
        UObject* ctrl = static_cast<UObject*>(ReadPtr(a, co.offController));
        if (IsValidPtr(ctrl)) {
            UClass* ccls = g_fnGetClass(ctrl);
            if (IsValidPtr(ccls)) {
                const auto& cco = GetClassOffsets(ccls);
                if (cco.offPRI >= 0) pri = static_cast<UObject*>(ReadPtr(ctrl, cco.offPRI));
            }
        }
    }

    if (IsValidPtr(pri) && g_fnGetClass) {
        UClass* pcls = g_fnGetClass(pri);
        if (IsValidPtr(pcls)) {
            res.hasPri = true;
            const auto& pco = GetClassOffsets(pcls);
            if (readName) res.name = ReadFStringProp(pri, pco.offPlayerName);
            if (pco.offSwatPlayerId >= 0) {
                const int32_t spid = ReadInt32(pri, pco.offSwatPlayerId);
                if (spid > 0 && spid < 1000000) res.swatPlayerId = spid;
            }
            if (pco.offPlayerId >= 0) {
                const int32_t pid = ReadInt32(pri, pco.offPlayerId);
                if (pid >= 0 && pid < 1000000) res.priPlayerId = pid;
            }
            if (pco.offPriVip >= 0 && pco.maskPriVip && ReadBoolProp(pri, pco.offPriVip, pco.maskPriVip)) {
                res.isVip = true;
            }
            if (pco.offPriLeader >= 0 && pco.maskPriLeader && ReadBoolProp(pri, pco.offPriLeader, pco.maskPriLeader)) {
                res.isLeader = true;
            }
            if (!res.teamAuthoritative && pco.offTeamObj >= 0) {
                UObject* tm = static_cast<UObject*>(ReadPtr(pri, pco.offTeamObj));
                if (IsValidPtr(tm)) {
                    std::string tmTeam, tmSquad;
                    bool tmAuth = false;
                    int32_t tmNum = -1;
                    if (ResolveTeamFromTeamInfo(tm, isCoopSession && co.isCoopPlayer, tmTeam, tmSquad, tmAuth, tmNum)) {
                        res.team = tmTeam;
                        res.squad = tmSquad;
                        res.hasTeam = true;
                        res.squadAuthoritative = true;
                        if (tmAuth) res.teamAuthoritative = true;
                        if (tmTeam == "sus") explicitSuspect = true;
                        else if (tmTeam == "swat") explicitSwat = true;
                        if (tmNum >= 0) rawTeamNum = tmNum;
                    } else if (tmNum >= 0) {
                        rawTeamNum = tmNum;
                    }
                }
            }
        }
    }

    if (!res.hasTeam) {
        if (explicitSuspect) {
            res.team = "sus";
            res.squad.clear();
            res.hasTeam = true;
            res.teamAuthoritative = true;
            res.squadAuthoritative = true;
        } else if (explicitSwat) {
            res.team = "swat";
            res.squad.clear();
            res.hasTeam = true;
            res.teamAuthoritative = true;
            res.squadAuthoritative = true;
        } else {
            if (rawTeamNum < 0) {
                int32_t fnTeam = -1;
                // NetPlayerCoop::GetTeamNumber() returns hardcoded 0 (Blue) whenever Pawn.PRI == None
                // (cleared by UE2 on every dead/unpossessed corpse!). Never call it on a PRI-less CO-OP Pawn;
                // fall back to Pawn.TeamNumber (preserved by OnTeamChanging) as non-authoritative only.
                if (!(co.isCoopPlayer && !res.hasPri) &&
                    co.fnGetTeamNumber && CallIntUFunc(reinterpret_cast<UObject*>(a), co.fnGetTeamNumber, fnTeam) && fnTeam >= 0) {
                    rawTeamNum = fnTeam;
                } else if (co.offTeamNum >= 0) {
                    const int32_t rawT = ReadInt32(a, co.offTeamNum);
                    if (rawT >= 0) rawTeamNum = rawT;
                }
            }
            if (rawTeamNum == 2) {
                res.team = "swat";
                res.squad = "red";
                res.hasTeam = true;
            } else if (rawTeamNum == 1) {
                // In pure CO-OP on a NetPlayerCoop Pawn without Suspect team class, some custom mods map Red Team to 1
                if (isCoopSession && co.isCoopPlayer && !explicitSuspect) {
                    res.team = "swat";
                    res.squad = "red";
                } else {
                    res.team = "sus";
                    res.squad.clear();
                }
                res.hasTeam = true;
            } else if (rawTeamNum == 0) {
                res.team = "swat";
                if (co.isCoopPlayer) res.squad = "blue";
                res.hasTeam = true;
            } else if (co.isCoopPlayer) {
                res.team = "swat";
                res.squad = "blue";
            }
        }
    }
    return res;
}

static bool IsGenericPlayerPlaceholder(const std::string& nm) noexcept {
    return nm.empty() || nm.rfind("Player#", 0) == 0;
}

// Match MarkMod / AMMod spectator rename suffixes: trailing "(SPEC)", "[SPEC]", "(VIEW)", "[VIEW]", "(OBS)", "[OBS]"
static bool HasSpecNameSuffix(const std::string& raw, size_t* outTrimEnd = nullptr) noexcept {
    size_t end = raw.size();
    while (end > 0 && (raw[end - 1] == ' ' || raw[end - 1] == '\t')) --end;
    if (end < 5) return false;
    const char closeCh = raw[end - 1];
    const char openCh = (closeCh == ')') ? '(' : ((closeCh == ']') ? '[' : '\0');
    if (openCh == '\0') return false;
    auto checkTag = [&](const char* tag, size_t tagLen) -> bool {
        if (end < tagLen + 2) return false;
        const size_t openPos = end - tagLen - 2;
        if (raw[openPos] != openCh) return false;
        for (size_t i = 0; i < tagLen; ++i) {
            char c = raw[openPos + 1 + i];
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
            if (c != tag[i]) return false;
        }
        size_t trim = openPos;
        while (trim > 0 && (raw[trim - 1] == ' ' || raw[trim - 1] == '\t')) --trim;
        if (outTrimEnd) *outTrimEnd = trim;
        return true;
    };
    return checkTag("SPEC", 4) || checkTag("VIEW", 4) || checkTag("OBS", 3);
}

static std::string StripSpecNameSuffix(const std::string& raw) {
    size_t trimEnd = raw.size();
    if (HasSpecNameSuffix(raw, &trimEnd) && trimEnd > 0) {
        return raw.substr(0, trimEnd);
    }
    return raw;
}

// Authoritative human-player equality check:
// SWAT4 allows multiple clients to share the EXACT same PlayerName (GameInfo::ChangeName has no dedup!),
// whereas SwatPlayerID (SwatRepo::SwatPlayerIDCounter++) and PRI.PlayerID (GameInfo::CurrentID++) are
// strictly unique per connected client. NEVER match by name when numeric IDs disagree!
static bool SameHumanPlayer(int32_t spidA, int32_t pidA, const std::string& nameA,
                            int32_t spidB, int32_t pidB, const std::string& nameB) noexcept {
    if (spidA > 0 && spidB > 0) return spidA == spidB;
    if (pidA >= 0 && pidB >= 0) return pidA == pidB;
    if (!IsGenericPlayerPlaceholder(nameA) && !IsGenericPlayerPlaceholder(nameB)) {
        return nameA == nameB;
    }
    return false;
}

static void TrackPlayerTeamSwitchOnSpawn(size_t curIdx, AActor* a, const ClassOffsets& co, bool isNewUnit = false) {
    if (!g_sess.arch || curIdx >= g_sess.arch->units.size()) return;
    UnitMeta& um = g_sess.arch->units[curIdx];
    if (um.role != "player" || um.team.empty() || um.team == "hostage") return;
    const int32_t hp = (co.offHealth >= 0) ? ReadInt32(a, co.offHealth) : 100;
    if (hp <= 0) return;
    // Clear stale spectator/disconnect flags on live spawn so SampleWorldTick never emits duplicate spectator_exit!
    um.isSpectating = false;
    um.specSinceMs = -1;
    um.hasLeftServer = false;
    um.pcMissingSinceMs = -1;

    auto findPrev = [&]() -> size_t {
        auto tryKey = [&](const std::string& k) -> size_t {
            auto it = g_sess.playerLastUnitIdx.find(k);
            if (it != g_sess.playerLastUnitIdx.end() && it->second < g_sess.arch->units.size()) {
                const UnitMeta& cand = g_sess.arch->units[it->second];
                if (cand.role == "player" &&
                    SameHumanPlayer(um.swatPlayerId, um.priPlayerId, um.name,
                                    cand.swatPlayerId, cand.priPlayerId, cand.name)) {
                    return it->second;
                }
            }
            return static_cast<size_t>(-1);
        };
        if (um.swatPlayerId > 0) {
            size_t r = tryKey("spid:" + std::to_string(um.swatPlayerId));
            if (r != static_cast<size_t>(-1)) return r;
        }
        if (um.priPlayerId >= 0) {
            size_t r = tryKey("pid:" + std::to_string(um.priPlayerId));
            if (r != static_cast<size_t>(-1)) return r;
        }
        // Only fall back to name lookup when numeric IDs are unavailable on this Pawn
        if (um.swatPlayerId <= 0 && um.priPlayerId < 0 && !IsGenericPlayerPlaceholder(um.name)) {
            size_t r = tryKey("name:" + um.name);
            if (r != static_cast<size_t>(-1)) return r;
        }
        return static_cast<size_t>(-1);
    };

    const size_t prevIdx = findPrev();
    // If this player was previously a pure spectator (O1/O2...) and just spawned into combat, emit spectator_exit!
    bool exitedPureSpec = false;
    if (g_sess.clockAnchored && g_sess.lastNetMode != 0) {
        const std::string cleanUmName = StripSpecNameSuffix(um.name);
        for (auto& sp : g_sess.pureSpectators) {
            if (!sp.active) continue;
            if (SameHumanPlayer(um.swatPlayerId, um.priPlayerId, cleanUmName,
                                sp.swatPlayerId, sp.priPlayerId, sp.name)) {
                sp.active = false;
                sp.missingSinceMs = -1;
                exitedPureSpec = true;
                const FVector loc = ReadVec(a, co.offLoc);
                ReplayEvent xev{};
                xev.tMs = CurRoundMs();
                xev.type = "spectator_exit";
                xev.actorId = sp.id;
                xev.targetId = um.id;
                xev.gadget = um.team;
                xev.text = !cleanUmName.empty() ? cleanUmName : sp.name;
                if (std::isfinite(loc.X) && std::isfinite(loc.Y) && std::isfinite(loc.Z)) {
                    xev.x = loc.X; xev.y = loc.Y; xev.z = loc.Z;
                }
                g_sess.arch->events.push_back(std::move(xev));
                break;
            }
        }
    }
    if (g_sess.clockAnchored && prevIdx != static_cast<size_t>(-1) && prevIdx != curIdx) {
        UnitMeta& prevUm = g_sess.arch->units[prevIdx];
        if (prevUm.isSpectating) {
            // Player exited spectator mode onto the opposing team -> emit spectator_exit linking prevUm -> um!
            prevUm.isSpectating = false;
            prevUm.specSinceMs = -1;
            const FVector loc = ReadVec(a, co.offLoc);
            ReplayEvent xev{};
            xev.tMs = CurRoundMs();
            xev.type = "spectator_exit";
            xev.actorId = prevUm.id;
            xev.targetId = um.id;
            xev.gadget = um.team;
            xev.text = StripSpecNameSuffix(um.name);
            if (std::isfinite(loc.X) && std::isfinite(loc.Y) && std::isfinite(loc.Z)) {
                xev.x = loc.X; xev.y = loc.Y; xev.z = loc.Z;
            }
            g_sess.arch->events.push_back(std::move(xev));
        }
        if (!prevUm.team.empty() && prevUm.team != "hostage" && prevUm.team != um.team) {
            const FVector loc = ReadVec(a, co.offLoc);
            const bool havePending = (prevUm.pendingTeamSwitchTo == um.team &&
                                      prevUm.pendingTeamSwitchEventIdx < g_sess.arch->events.size() &&
                                      g_sess.arch->events[prevUm.pendingTeamSwitchEventIdx].type == "team_switch" &&
                                      g_sess.arch->events[prevUm.pendingTeamSwitchEventIdx].actorId == prevUm.id);
            if (havePending) {
                ReplayEvent& sev = g_sess.arch->events[prevUm.pendingTeamSwitchEventIdx];
                sev.targetId = um.id;
                if (std::isfinite(loc.X) && std::isfinite(loc.Y) && std::isfinite(loc.Z)) {
                    sev.tx = loc.X; sev.ty = loc.Y; sev.tz = loc.Z;
                    sev.hasEnd = true;
                }
                prevUm.pendingTeamSwitchTo.clear();
                prevUm.pendingTeamSwitchEventIdx = static_cast<size_t>(-1);
            } else {
                auto prevUlsIt = g_sess.unitLast.find(prevUm.id);
                if (prevUlsIt != g_sess.unitLast.end() && prevUlsIt->second.hasSample) {
                    ReplayEvent sev{};
                    sev.tMs = CurRoundMs();
                    sev.type = "team_switch";
                    sev.actorId = prevUm.id;  // Old-team unit (weakened & tagged "Switched" in sidebar)
                    sev.targetId = um.id;     // Newly active team unit (gets map floating callout)
                    sev.gadget = um.team;     // Destination team: "swat" | "sus"
                    sev.text = prevUm.team;   // Source team: "sus" | "swat"
                    if (std::isfinite(loc.X) && std::isfinite(loc.Y) && std::isfinite(loc.Z)) {
                        sev.x = loc.X; sev.y = loc.Y; sev.z = loc.Z;
                    }
                    sev.tx = prevUlsIt->second.x;
                    sev.ty = prevUlsIt->second.y;
                    sev.tz = prevUlsIt->second.z;
                    sev.hasEnd = true;
                    g_sess.arch->events.push_back(std::move(sev));
                    prevUm.lastTeamSwitchMs = CurRoundMs();
                }
            }
        }
    } else if (isNewUnit && !exitedPureSpec && prevIdx == static_cast<size_t>(-1) &&
               g_sess.clockAnchored && g_sess.lastNetMode != 0 && CurRoundMs() >= 1500) {
        // Genuine mid-round player joining the server (not initial spawn wave, not team_switch, not spectator_exit)
        const FVector loc = ReadVec(a, co.offLoc);
        ReplayEvent jev{};
        jev.tMs = CurRoundMs();
        jev.type = "player_join";
        jev.actorId = um.id;
        jev.gadget = um.team;
        jev.text = StripSpecNameSuffix(um.name);
        if (std::isfinite(loc.X) && std::isfinite(loc.Y) && std::isfinite(loc.Z)) {
            jev.x = loc.X; jev.y = loc.Y; jev.z = loc.Z;
        }
        g_sess.arch->events.push_back(std::move(jev));
    }

    if (um.swatPlayerId > 0) g_sess.playerLastUnitIdx["spid:" + std::to_string(um.swatPlayerId)] = curIdx;
    if (um.priPlayerId >= 0) g_sess.playerLastUnitIdx["pid:" + std::to_string(um.priPlayerId)] = curIdx;
    if (um.swatPlayerId <= 0 && um.priPlayerId < 0 && !IsGenericPlayerPlaceholder(um.name)) {
        g_sess.playerLastUnitIdx["name:" + um.name] = curIdx;
    }
}

static size_t FindExistingPlayerUnit(const ResolvedPlayerId& rid, const std::string& resolvedName) {
    if (!g_sess.arch) return static_cast<size_t>(-1);
    // Direct scan over human units (max 16 in SWAT4 -> <0.1us) with strict numeric-ID priority:
    // completely immune to hash-key collisions even when 16 players all share the exact same nickname!
    for (size_t i = 0; i < g_sess.arch->units.size(); ++i) {
        const UnitMeta& ex = g_sess.arch->units[i];
        if (ex.role != "player" || ex.team != rid.team) continue;
        if (SameHumanPlayer(rid.swatPlayerId, rid.priPlayerId, resolvedName,
                            ex.swatPlayerId, ex.priPlayerId, ex.name)) {
            return i;
        }
    }
    return static_cast<size_t>(-1);
}

static bool IsPawnBindingStale(AActor* a, UClass* cls, const ClassOffsets& co,
                               const UnitMeta& um, const ResolvedPlayerId* optRid) noexcept {
    if (!IsValidPtr(a)) return true;
    if (um.actorPtr != nullptr && um.actorPtr != a) return true;
    if (um.actorClass != nullptr && cls != nullptr && cls != um.actorClass) return true;
    const int32_t curNameIdx = ReadInt32(a, 0x20);
    if (um.actorNameIdx >= 0 && curNameIdx >= 0 && curNameIdx != um.actorNameIdx) return true;
    if (co.isSwatPlayer && optRid) {
        const bool spidKnownBoth = (um.swatPlayerId > 0 && optRid->swatPlayerId > 0);
        const bool pidKnownBoth = (um.priPlayerId >= 0 && optRid->priPlayerId >= 0);
        if (spidKnownBoth && optRid->swatPlayerId != um.swatPlayerId) return true;
        if (pidKnownBoth && optRid->priPlayerId != um.priPlayerId) return true;
        // Only treat name mismatch as stale when numeric IDs didn't already prove same player (allows mid-round /name!)
        if (!spidKnownBoth && !pidKnownBoth &&
            !optRid->name.empty() && !IsGenericPlayerPlaceholder(um.name) && um.name != "Lead" &&
            optRid->name != um.name) return true;
        if ((optRid->teamAuthoritative || optRid->hasPri) && optRid->hasTeam && um.teamLocked && optRid->team != um.team) return true;
    }
    return false;
}

static size_t EnsureUnitRegistered(AActor* a, const ClassOffsets& co) {
    UClass* cls = g_fnGetClass ? g_fnGetClass(reinterpret_cast<const UObject*>(a)) : nullptr;
    const int32_t curNameIdx = ReadInt32(a, 0x20);

    auto it = g_sess.unitByPtr.find(a);
    if (it != g_sess.unitByPtr.end()) {
        if (it->second >= g_sess.arch->units.size()) {
            g_sess.unitByPtr.erase(it);
        } else {
            UnitMeta& um = g_sess.arch->units[it->second];
            if (co.isSwatPlayer) {
                const ResolvedPlayerId rid = ResolvePlayerIdentity(a, co, true);
                if (IsPawnBindingStale(a, cls, co, um, &rid)) {
                    // UE2 recycled a freed Pawn's heap address for a brand-new / different-team Pawn!
                    // NEVER mutate the previous UnitMeta; detach stale pointer and route to the true player below!
                    um.actorPtr = nullptr;
                    um.actorClass = nullptr;
                    um.actorNameIdx = -1;
                    g_sess.unitByPtr.erase(it);
                } else {
                    if (rid.isVip && !um.vip) um.vip = true;
                    if (rid.hasPri) {
                        um.leader = rid.isLeader;
                        if (rid.isLeader) um.initialLeader = true;
                    }
                    if (um.swatPlayerId <= 0 && rid.swatPlayerId > 0) um.swatPlayerId = rid.swatPlayerId;
                    if (um.priPlayerId < 0 && rid.priPlayerId >= 0) um.priPlayerId = rid.priPlayerId;
                    if (rid.hasTeam) {
                        if (!um.teamLocked && um.team != rid.team && (rid.team == "sus" || !co.isSuspectPlayer)) {
                            um.team = rid.team;
                        }
                        if (rid.teamAuthoritative) um.teamLocked = true;
                        if (rid.squadAuthoritative) {
                            if (um.team != "swat") {
                                um.squad.clear();
                                um.squadConfirmed = false;
                            } else if (!rid.squad.empty()) {
                                const std::string prevSquad = um.squad;
                                const int32_t curTMs = CurRoundMs();
                                const bool canEmitSwitch =
                                    g_sess.clockAnchored && um.squadConfirmed &&
                                    (prevSquad == "blue" || prevSquad == "red") &&
                                    (rid.squad == "blue" || rid.squad == "red") &&
                                    prevSquad != rid.squad && curTMs >= 400;
                                if (canEmitSwitch) {
                                    // Detect mid-round CO-OP Blue <-> Red squad switch on live NetPlayerCoop Pawn
                                    if ((curTMs - um.lastTeamSwitchMs) >= 120) {
                                        um.squad = rid.squad;
                                        um.squadConfirmed = true;
                                        auto ulsIt = g_sess.unitLast.find(um.id);
                                        if (ulsIt != g_sess.unitLast.end() && ulsIt->second.hasSample) {
                                            const FVector loc = ReadVec(a, co.offLoc);
                                            ReplayEvent sev{};
                                            sev.tMs = curTMs;
                                            sev.type = "team_switch";
                                            sev.actorId = um.id;
                                            sev.targetId = um.id; // Same unit (CO-OP squad switch, do NOT mark switched-out!)
                                            sev.gadget = rid.squad;
                                            sev.text = prevSquad;
                                            if (std::isfinite(loc.X) && std::isfinite(loc.Y) && std::isfinite(loc.Z)) {
                                                sev.x = loc.X; sev.y = loc.Y; sev.z = loc.Z;
                                            }
                                            g_sess.arch->events.push_back(std::move(sev));
                                            um.lastTeamSwitchMs = curTMs;
                                        }
                                    }
                                } else {
                                    um.squad = rid.squad;
                                    um.squadConfirmed = true;
                                }
                            } else {
                                um.squad.clear();
                                um.squadConfirmed = true;
                            }
                        } else if (!um.squadConfirmed && um.squad.empty() && !rid.squad.empty() && um.team == "swat") {
                            um.squad = rid.squad;
                        } else if (um.team != "swat") {
                            um.squad.clear();
                            um.squadConfirmed = false;
                        }
                    }
                    if (IsGenericPlayerPlaceholder(um.name) && !rid.name.empty()) {
                        um.name = rid.name;
                    }
                    if (um.swatPlayerId > 0 && g_sess.playerLastUnitIdx.find("spid:" + std::to_string(um.swatPlayerId)) == g_sess.playerLastUnitIdx.end()) {
                        g_sess.playerLastUnitIdx["spid:" + std::to_string(um.swatPlayerId)] = it->second;
                    }
                    if (um.priPlayerId >= 0 && g_sess.playerLastUnitIdx.find("pid:" + std::to_string(um.priPlayerId)) == g_sess.playerLastUnitIdx.end()) {
                        g_sess.playerLastUnitIdx["pid:" + std::to_string(um.priPlayerId)] = it->second;
                    }
                    if (um.swatPlayerId <= 0 && um.priPlayerId < 0 && !IsGenericPlayerPlaceholder(um.name) &&
                        g_sess.playerLastUnitIdx.find("name:" + um.name) == g_sess.playerLastUnitIdx.end()) {
                        g_sess.playerLastUnitIdx["name:" + um.name] = it->second;
                    }
                    if (!um.loadout.captured) CapturePlayerLoadout(a, co, um.loadout);
                    return it->second;
                }
            } else {
                if (IsPawnBindingStale(a, cls, co, um, nullptr)) {
                    um.actorPtr = nullptr;
                    um.actorClass = nullptr;
                    um.actorNameIdx = -1;
                    g_sess.unitByPtr.erase(it);
                } else {
                    if (co.isSwatOfficer) {
                        if (co.offOfficerFriendlyName >= 0 &&
                            (um.name == "Blue 1" || um.name == "Blue 2" || um.name == "Red 1" || um.name == "Red 2" || um.name.rfind("Officer #", 0) == 0)) {
                            std::string ofn = ReadFStringProp(a, co.offOfficerFriendlyName);
                            if (!ofn.empty()) um.name = std::move(ofn);
                        }
                        if (!um.loadout.captured) CapturePlayerLoadout(a, co, um.loadout);
                    } else if (co.isSniperPawn) {
                        if (co.offSniperName >= 0 && um.name.rfind("Sierra ", 0) == 0) {
                            std::string sn = ReadFStringProp(a, co.offSniperName);
                            if (!sn.empty() && sn != um.name) um.name = std::move(sn);
                        }
                        if (!um.loadout.captured && co.offSniperRifle >= 0) {
                            UObject* srObj = static_cast<UObject*>(ReadPtr(a, co.offSniperRifle));
                            if (IsValidPtr(srObj)) {
                                um.loadout.primary = FriendlyEquipmentName(srObj);
                                if (um.loadout.primary.empty()) um.loadout.primary = "Remington 700 Sniper rifle";
                                um.loadout.captured = true;
                            }
                        }
                    } else if (co.isSwatEnemy && !um.loadout.captured) {
                        CaptureEnemyLoadout(a, co, um);
                    }
                    return it->second;
                }
            }
        }
    }

    UnitMeta um{};
    um.actorPtr = a;
    um.actorClass = cls;
    um.actorNameIdx = curNameIdx;

    if (co.isSwatPlayer) {
        um.role = "player";
        const ResolvedPlayerId rid = ResolvePlayerIdentity(a, co, true);
        um.team = rid.team;
        um.squad = rid.squad;
        um.vip = rid.isVip;
        um.leader = rid.isLeader || (g_sess.lastNetMode == 0 && !co.isCoopPlayer);
        if (um.leader) um.initialLeader = true;
        um.swatPlayerId = rid.swatPlayerId;
        um.priPlayerId = rid.priPlayerId;
        um.teamLocked = rid.teamAuthoritative;
        um.squadConfirmed = rid.squadAuthoritative;
        if (!rid.name.empty()) {
            um.name = rid.name;
        } else if (g_sess.lastNetMode == 0 && !co.isCoopPlayer && g_sess.nextPlayerSeq == 1) {
            um.name = "Lead";
        } else {
            um.name = "Player#" + std::to_string(g_sess.nextPlayerSeq);
        }
        const size_t existingIdx = FindExistingPlayerUnit(rid, um.name);
        if (existingIdx != static_cast<size_t>(-1)) {
            // Player respawned with a new Pawn pointer -> retire superseded old corpse & rebind cleanly!
            UnitMeta& existing = g_sess.arch->units[existingIdx];
            if (existing.actorPtr != nullptr && existing.actorPtr != a) {
                auto oldIt = g_sess.unitByPtr.find(existing.actorPtr);
                if (oldIt != g_sess.unitByPtr.end() && oldIt->second == existingIdx) {
                    g_sess.unitByPtr.erase(oldIt);
                }
                g_sess.retiredPlayerPawns[existing.actorPtr] = {existing.actorClass, existing.actorNameIdx};
            }
            g_sess.unitByPtr[a] = existingIdx;
            existing.actorPtr = a;
            existing.actorClass = cls;
            existing.actorNameIdx = curNameIdx;
            if (existing.swatPlayerId <= 0 && rid.swatPlayerId > 0) existing.swatPlayerId = rid.swatPlayerId;
            if (existing.priPlayerId < 0 && rid.priPlayerId >= 0) existing.priPlayerId = rid.priPlayerId;
            if (rid.teamAuthoritative) existing.teamLocked = true;
            if (IsGenericPlayerPlaceholder(existing.name) && !rid.name.empty()) existing.name = rid.name;
            if (rid.isVip) existing.vip = true;
            if (rid.hasPri) {
                existing.leader = rid.isLeader;
                if (rid.isLeader) existing.initialLeader = true;
            }
            existing.isSpectating = false;
            existing.specSinceMs = -1;
            existing.hasLeftServer = false;
            existing.pcMissingSinceMs = -1;
            if (rid.squadAuthoritative) {
                if (existing.team != "swat") {
                    existing.squad.clear();
                    existing.squadConfirmed = false;
                } else if (!rid.squad.empty()) {
                    const std::string prevSquad = existing.squad;
                    const int32_t curTMs = CurRoundMs();
                    const bool switchedOnRespawn =
                        g_sess.clockAnchored && existing.squadConfirmed &&
                        (prevSquad == "blue" || prevSquad == "red") &&
                        (rid.squad == "blue" || rid.squad == "red") &&
                        prevSquad != rid.squad && curTMs >= 400 &&
                        (curTMs - existing.lastTeamSwitchMs) >= 120;
                    existing.squad = rid.squad;
                    existing.squadConfirmed = true;
                    if (switchedOnRespawn) {
                        const FVector loc = ReadVec(a, co.offLoc);
                        ReplayEvent sev{};
                        sev.tMs = curTMs;
                        sev.type = "team_switch";
                        sev.actorId = existing.id;
                        sev.targetId = existing.id;
                        sev.gadget = rid.squad;
                        sev.text = prevSquad;
                        if (std::isfinite(loc.X) && std::isfinite(loc.Y) && std::isfinite(loc.Z)) {
                            sev.x = loc.X; sev.y = loc.Y; sev.z = loc.Z;
                        }
                        g_sess.arch->events.push_back(std::move(sev));
                        existing.lastTeamSwitchMs = curTMs;
                    }
                } else {
                    existing.squad.clear();
                    existing.squadConfirmed = true;
                }
            } else if (!existing.squadConfirmed && existing.squad.empty() && !rid.squad.empty() && existing.team == "swat") {
                existing.squad = rid.squad;
            }
            // Reset respawn-transient trackers so fresh respawn ammo/wedges never trigger phantom item_reclaim/fire/action!
            auto ulsIt = g_sess.unitLast.find(existing.id);
            if (ulsIt != g_sess.unitLast.end()) {
                auto& uls = ulsIt->second;
                uls.tacticalCountsReady = false;
                uls.tacticalCounts.clear();
                uls.lastWeaponPtr = nullptr;
                uls.lastWeaponClass = nullptr;
                uls.lastWeaponNameIdx = -1;
                uls.lastNextFireTime = -1.0f;
                uls.lastAmmoRounds = -1;
                uls.lastMeleeStatus = 0;
                uls.sniperReloadingPrev = false;
                uls.qualifyActive = false;
                uls.qualifyEquipPtr = nullptr;
                uls.qualifyEquipClass = nullptr;
                uls.qualifyEquipNameIdx = -1;
                uls.qualifyLastSeenPtr = nullptr;
                uls.qualifyLastSeenClass = nullptr;
                uls.qualifyLastSeenNameIdx = -1;
                uls.qualifyLastSeenUbt = -1.0f;
                uls.qualifyStartEventIdx = static_cast<size_t>(-1);
                uls.throwWindupActive = false;
                uls.throwWindupReleased = false;
                uls.throwWindupGadget.clear();
                uls.lastInvScanMs = -999999;
            }
            LoadoutInfo freshLo{};
            CapturePlayerLoadout(a, co, freshLo);
            if (freshLo.captured) {
                existing.loadout = std::move(freshLo);
            }
            TrackPlayerTeamSwitchOnSpawn(existingIdx, a, co);
            return existingIdx;
        }
        um.id = "P" + std::to_string(g_sess.nextPlayerSeq++);
        CapturePlayerLoadout(a, co, um.loadout);
    } else if (co.isFriendlyEnemyNpc) {
        // FRTE2 friendly NPCs extending SwatEnemy (SwatPolice, SwatLabGuard, SwatLabMember) ignore SWAT/players & fight hostiles!
        um.role = "ai_ally";
        um.team = "swat";
        um.squad = "ally";
        const int32_t seq = g_sess.nextAllySeq++;
        um.id = "F" + std::to_string(seq);
        if (co.isSwatPolice) um.name = "Police #" + std::to_string(seq);
        else if (co.isSwatLabGuard) um.name = "Lab Guard #" + std::to_string(seq);
        else um.name = "Lab Staff #" + std::to_string(seq);
        if (co.fnIsNonReportable) {
            bool nr = false;
            if (CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsNonReportable, nr) && nr) {
                um.noReport = true;
            }
        }
        CaptureEnemyLoadout(a, co, um);
    } else if (co.isSwatEnemy) {
        um.role = "ai_suspect";
        um.team = "sus";
        um.id = "E" + std::to_string(g_sess.nextEnemySeq);
        um.name = "Suspect #" + std::to_string(g_sess.nextEnemySeq++);
        if (co.fnIsNonReportable) {
            bool nr = false;
            if (CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsNonReportable, nr) && nr) {
                um.noReport = true;
            }
        }
        CaptureEnemyLoadout(a, co, um);
    } else if (co.isSwatHostage) {
        um.role = "hostage";
        um.team = "hostage";
        um.id = "H" + std::to_string(g_sess.nextHostageSeq);
        um.name = "Hostage #" + std::to_string(g_sess.nextHostageSeq++);
    } else if (co.isSniperPawn) {
        um.role = "sniper";
        um.team = "swat";
        um.squad = "sniper";
        std::string sn = (co.offSniperName >= 0) ? ReadFStringProp(a, co.offSniperName) : std::string{};
        std::string wantId;
        if (!sn.empty()) {
            // Prefer Sierra number from SniperName (e.g., "Sierra 1" -> "S1", "Sierra 2" -> "S2")
            for (auto rit = sn.rbegin(); rit != sn.rend(); ++rit) {
                if (*rit >= '1' && *rit <= '9') {
                    wantId = std::string("S") + *rit;
                    break;
                }
            }
        }
        bool idTaken = false;
        if (!wantId.empty()) {
            for (const auto& ex : g_sess.arch->units) {
                if (ex.id == wantId) { idTaken = true; break; }
            }
        }
        if (wantId.empty() || idTaken) {
            wantId = "S" + std::to_string(g_sess.nextSniperSeq++);
        } else {
            g_sess.nextSniperSeq++;
        }
        um.id = wantId;
        um.name = !sn.empty() ? std::move(sn) : ("Sierra " + wantId.substr(1));
        if (co.offSniperRifle >= 0) {
            UObject* srObj = static_cast<UObject*>(ReadPtr(a, co.offSniperRifle));
            if (IsValidPtr(srObj)) {
                um.loadout.primary = FriendlyEquipmentName(srObj);
            }
        }
        if (um.loadout.primary.empty()) um.loadout.primary = "Remington 700 Sniper rifle";
        um.loadout.captured = true;
    } else {
        um.role = "ai_officer";
        um.team = "swat";
        std::string wantId;
        std::string fallbackName;
        if (co.isOfficerBlue1) { um.squad = "blue"; wantId = "B1"; fallbackName = "Blue 1"; }
        else if (co.isOfficerBlue2) { um.squad = "blue"; wantId = "B2"; fallbackName = "Blue 2"; }
        else if (co.isOfficerRed1) { um.squad = "red"; wantId = "R1"; fallbackName = "Red 1"; }
        else if (co.isOfficerRed2) { um.squad = "red"; wantId = "R2"; fallbackName = "Red 2"; }
        else {
            um.squad = ContainsAsciiI(co.className, "Red") ? "red" : "blue";
            wantId = "A" + std::to_string(g_sess.nextOfficerSeq);
            fallbackName = "Officer #" + std::to_string(g_sess.nextOfficerSeq++);
        }
        bool idTaken = false;
        for (const auto& ex : g_sess.arch->units) {
            if (ex.id == wantId) { idTaken = true; break; }
        }
        um.id = idTaken ? ("A" + std::to_string(g_sess.nextOfficerSeq++)) : wantId;
        std::string ofn = (co.offOfficerFriendlyName >= 0) ? ReadFStringProp(a, co.offOfficerFriendlyName) : std::string{};
        um.name = !ofn.empty() ? std::move(ofn) : fallbackName;
        CapturePlayerLoadout(a, co, um.loadout);
    }

    const size_t idx = g_sess.arch->units.size();
    const std::string newUid = um.id;
    g_sess.arch->units.push_back(std::move(um));
    g_sess.unitByPtr[a] = idx;
    if (!newUid.empty()) g_sess.unitIdxById[newUid] = idx;
    if (co.isSwatPlayer) {
        TrackPlayerTeamSwitchOnSpawn(idx, a, co, true);
    }
    return idx;
}

static std::string LookupActorUnitId(AActor* a) {
    if (!IsValidPtr(a) || !g_sess.arch) return {};
    auto it = g_sess.unitByPtr.find(a);
    if (it != g_sess.unitByPtr.end() && it->second < g_sess.arch->units.size()) {
        const UnitMeta& um = g_sess.arch->units[it->second];
        UClass* cls = g_fnGetClass ? g_fnGetClass(reinterpret_cast<const UObject*>(a)) : nullptr;
        const int32_t curNameIdx = ReadInt32(a, 0x20);
        if (um.actorPtr == a &&
            (um.actorClass == nullptr || cls == nullptr || cls == um.actorClass) &&
            (um.actorNameIdx < 0 || curNameIdx < 0 || curNameIdx == um.actorNameIdx)) {
            return um.id;
        }
        // Stale / recycled heap pointer detected before next tick -> detach immediately!
        g_sess.unitByPtr.erase(it);
    }
    return {};
}

static float SignedUe2AngleDeg(int32_t raw) noexcept {
    const int32_t s = ((raw + 32768) & 65535) - 32768;
    return static_cast<float>(s) * (360.0f / 65536.0f);
}

static void ReadShooterAim3D(AActor* shooter, const ClassOffsets& oco, float fallbackYawDeg,
                             float& outPitchDeg, float& outYawDeg, float& outEyeHeight) {
    outPitchDeg = 0.0f;
    outYawDeg = fallbackYawDeg;
    if (oco.isSniperPawn) {
        // SierraTeamWeapon::GetPerfectFireStart() fires straight from SniperPawn.Location (zero eye offset!)
        // along SniperPawn.Rotation (updated by ExternalViewportManager::SetRotationToViewport).
        outEyeHeight = 0.0f;
        if (oco.offRot >= 0) {
            const FRotator sr = ReadRot(shooter, oco.offRot);
            const float sp = SignedUe2AngleDeg(sr.Pitch);
            if (std::isfinite(sp) && std::fabs(sp) <= 95.0f) {
                outPitchDeg = std::max(-89.0f, std::min(89.0f, sp));
            }
            const float sy = static_cast<float>(sr.Yaw & 65535) * (360.0f / 65536.0f);
            if (std::isfinite(sy)) outYawDeg = sy;
        }
        return;
    }
    const bool crouched = (oco.offCrouched >= 0 && oco.maskCrouched && ReadBoolProp(shooter, oco.offCrouched, oco.maskCrouched));
    if (!oco.isSwatPlayer) {
        // SwatAI (Suspects / Officers / Friendly NPCs) fire from GripRHand bone (~+32 UU standing, +8 UU crouched),
        // NOT Pawn.EyeHeight (+56..+64 UU)! Using EyeHeight creates 24-32 UU vertical muzzle parallax on close shots.
        outEyeHeight = crouched ? 8.0f : 32.0f;

        // SwatAI combat aiming uses AimAtActor (CurrentWeaponTarget) / AimAtPoint; LastAimRotator & AnimAimRotator
        // are NOT updated during AimAtActor combat and can remain frozen at stale patrol angles!
        // 1. Primary authoritative live aim: vector from shooter GripRHand to CurrentWeaponTarget.
        bool gotAiPitch = false;
        if (oco.offCurrentWeaponTarget >= 0 && g_fnGetClass) {
            AActor* tgt = static_cast<AActor*>(ReadPtr(shooter, oco.offCurrentWeaponTarget));
            if (IsValidPtr(tgt)) {
                UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(tgt));
                if (IsValidPtr(tcls)) {
                    const auto& tco = GetClassOffsets(tcls);
                    if (IsActorLive(tgt, tco)) {
                        const FVector sloc = ReadVec(shooter, oco.offLoc);
                        const FVector tloc = ReadVec(tgt, tco.offLoc);
                        const float dx = tloc.X - sloc.X;
                        const float dy = tloc.Y - sloc.Y;
                        const float dz = (tloc.Z + 24.0f) - (sloc.Z + outEyeHeight);
                        const float dxy = std::hypot(dx, dy);
                        if (std::isfinite(dxy) && dxy >= 8.0f && dxy <= 8000.0f && std::isfinite(dz)) {
                            float tyaw = std::atan2(dy, dx) * (180.0f / 3.14159265358979323846f);
                            if (tyaw < 0.0f) tyaw += 360.0f;
                            const float tpitch = std::atan2(dz, dxy) * (180.0f / 3.14159265358979323846f);
                            if (std::isfinite(tyaw) && std::isfinite(tpitch)) {
                                outYawDeg = tyaw;
                                outPitchDeg = std::max(-89.0f, std::min(89.0f, tpitch));
                                gotAiPitch = true;
                            }
                        }
                    }
                }
            }
        }
        // 2. Fallback: Controller.Rotation Pitch (preserving live Pawn.Rotation.Yaw unless Controller Yaw is consistent)
        if (!gotAiPitch && oco.offController >= 0 && g_fnGetClass) {
            AActor* ctrl = static_cast<AActor*>(ReadPtr(shooter, oco.offController));
            if (IsValidPtr(ctrl)) {
                UClass* ccls = g_fnGetClass(reinterpret_cast<const UObject*>(ctrl));
                if (IsValidPtr(ccls)) {
                    const auto& cco = GetClassOffsets(ccls);
                    if (cco.offRot >= 0) {
                        const FRotator cr = ReadRot(ctrl, cco.offRot);
                        const float cp = SignedUe2AngleDeg(cr.Pitch);
                        if (std::isfinite(cp) && std::fabs(cp) <= 95.0f) {
                            outPitchDeg = std::max(-89.0f, std::min(89.0f, cp));
                            gotAiPitch = true;
                        }
                    }
                }
            }
        }
        // 3. Last-resort pitch-only fallback (NEVER overwrite live Pawn.Rotation.Yaw with stale AnimAimRotator/LastAimRotator!)
        if (!gotAiPitch && oco.offAnimAimRot >= 0) {
            const FRotator r = ReadRot(shooter, oco.offAnimAimRot);
            const float p = SignedUe2AngleDeg(r.Pitch);
            if ((r.Pitch != 0 || r.Yaw != 0) && std::isfinite(p) && std::fabs(p) <= 95.0f) {
                outPitchDeg = std::max(-89.0f, std::min(89.0f, p));
                gotAiPitch = true;
            }
        }
        if (!gotAiPitch && oco.offRot >= 0) {
            const FRotator pr = ReadRot(shooter, oco.offRot);
            const float pp = SignedUe2AngleDeg(pr.Pitch);
            if (std::isfinite(pp) && std::fabs(pp) <= 95.0f) outPitchDeg = std::max(-89.0f, std::min(89.0f, pp));
        }
        return;
    }

    float eyeH = crouched ? 24.0f : 56.0f;
    if (oco.offEyeHeight >= 0) {
        const float eh = ReadFloat(shooter, oco.offEyeHeight);
        if (eh >= 8.0f && eh <= 90.0f) eyeH = eh;
    } else if (oco.offBaseEyeHeight >= 0) {
        const float beh = ReadFloat(shooter, oco.offBaseEyeHeight);
        if (beh >= 8.0f && beh <= 90.0f) eyeH = crouched ? (beh * 0.55f) : beh;
    }
    outEyeHeight = eyeH;

    bool gotPitch = false;
    // 1. Primary authoritative source on server: Pawn.Controller->Rotation (holds true 3D Pitch+Yaw from PlayerController::ServerMove!)
    if (oco.offController >= 0 && g_fnGetClass) {
        AActor* ctrl = static_cast<AActor*>(ReadPtr(shooter, oco.offController));
        if (IsValidPtr(ctrl)) {
            UClass* ccls = g_fnGetClass(reinterpret_cast<const UObject*>(ctrl));
            if (IsValidPtr(ccls)) {
                const auto& cco = GetClassOffsets(ccls);
                if (cco.offRot >= 0) {
                    const FRotator cr = ReadRot(ctrl, cco.offRot);
                    const float cp = SignedUe2AngleDeg(cr.Pitch);
                    if (std::isfinite(cp) && std::fabs(cp) <= 95.0f) {
                        outPitchDeg = std::max(-89.0f, std::min(89.0f, cp));
                        gotPitch = (std::fabs(outPitchDeg) > 0.05f);
                    }
                    const float cy = static_cast<float>(cr.Yaw & 65535) * (360.0f / 65536.0f);
                    if (std::isfinite(cy)) outYawDeg = cy;
                }
            }
        }
    }
    // 2. Fallback: SwatPawn.LastAimRotator -> AnimAimRotator -> Pawn.Rotation
    auto tryRotOff = [&](int32_t off) {
        if (gotPitch || off < 0) return;
        const FRotator r = ReadRot(shooter, off);
        const float p = SignedUe2AngleDeg(r.Pitch);
        if (std::isfinite(p) && std::fabs(p) > 0.05f && std::fabs(p) <= 95.0f) {
            outPitchDeg = std::max(-89.0f, std::min(89.0f, p));
            gotPitch = true;
        }
    };
    tryRotOff(oco.offLastAimRot);
    tryRotOff(oco.offAnimAimRot);
    tryRotOff(oco.offRot);
}

static bool WeaponCanPenetrateDoors(void* wepPtr, const ClassOffsets& wco, const std::string& effGadget) {
    if (wco.isBeanbagWeapon ||
        effGadget == "pepper_spray" || effGadget == "pepper_ball" || effGadget == "taser" ||
        effGadget == "breach" || effGadget == "baton" || effGadget == "gl" || effGadget == "rpg") {
        return false;
    }
    if (ContainsAsciiI(wco.className, "Knife") || ContainsAsciiI(wco.className, "Melee")) {
        return false;
    }
    if (IsValidPtr(wepPtr)) {
        if (wco.offPenetratesDoors >= 0 && wco.maskPenetratesDoors) {
            if (!ReadBoolProp(wepPtr, wco.offPenetratesDoors, wco.maskPenetratesDoors)) return false;
        }
        if (wco.isShotgun && wco.offWepAmmo >= 0 && g_fnGetClass) {
            UObject* ammoObj = static_cast<UObject*>(ReadPtr(wepPtr, wco.offWepAmmo));
            if (IsValidPtr(ammoObj)) {
                UClass* acls = g_fnGetClass(ammoObj);
                if (IsValidPtr(acls)) {
                    const auto& aco = GetClassOffsets(acls);
                    if (aco.offShotgunPenDoor >= 0 && aco.maskShotgunPenDoor) {
                        return ReadBoolProp(ammoObj, aco.offShotgunPenDoor, aco.maskShotgunPenDoor);
                    }
                }
            }
        }
    }
    return true;
}

static bool IsHitActorADoor(AActor* hitActor) {
    if (!IsValidPtr(hitActor) || !g_fnGetClass) return false;
    UClass* hcls = g_fnGetClass(reinterpret_cast<const UObject*>(hitActor));
    if (!IsValidPtr(hcls)) return false;
    const auto& hco = GetClassOffsets(hcls);
    if (hco.isDoor || hco.isDoorModel) return true;
    if (hco.offOwner >= 0) {
        AActor* own = static_cast<AActor*>(ReadPtr(hitActor, hco.offOwner));
        if (IsValidPtr(own)) {
            UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(own));
            if (IsValidPtr(ocls) && GetClassOffsets(ocls).isDoor) return true;
        }
    }
    return false;
}

static bool WeaponCanShootThroughGlass(void* wepPtr, const ClassOffsets& wco, const std::string& effGadget) {
    if (effGadget == "taser" || effGadget == "pepper_spray" || effGadget == "pepper_ball") return false;
    if (IsValidPtr(wepPtr) && wco.offCanShootThroughGlass >= 0 && wco.maskCanShootThroughGlass) {
        return ReadBoolProp(wepPtr, wco.offCanShootThroughGlass, wco.maskCanShootThroughGlass);
    }
    return true;
}

static bool IsTaserTraceIgnoredActor(AActor* hitActor, AActor* shooter) {
    if (!IsValidPtr(hitActor) || !g_fnGetClass) return false;
    if (hitActor == shooter) return true;
    UClass* hcls = g_fnGetClass(reinterpret_cast<const UObject*>(hitActor));
    if (!IsValidPtr(hcls)) return false;
    const auto& hco = GetClassOffsets(hcls);
    // 1. Ignore skeletal SwatDoor animation wrapper (solid DoorModel StaticMesh still blocks!)
    if (hco.isDoor && !hco.isDoorModel) return true;
    // 2. Ignore hidden / DT_None non-LevelInfo actors (triggers, blocking volumes, projectors)
    const bool isLevelInfo = ClassInheritsNameI(hcls, L"LevelInfo");
    if (!isLevelInfo) {
        if (hco.offHidden >= 0 && hco.maskHidden && ReadBoolProp(hitActor, hco.offHidden, hco.maskHidden)) return true;
        if (hco.offDrawType >= 0 && ReadByte(hitActor, hco.offDrawType) == 0u) return true;
    }
    // 3. Ignore shooter's own ShieldEquip and Hands (enemy's ShieldEquip still blocks!)
    if (hco.isShieldEquip && hco.offOwner >= 0) {
        AActor* own = static_cast<AActor*>(ReadPtr(hitActor, hco.offOwner));
        if (own == shooter) return true;
    }
    if (hco.isHandsActor) return true;
    if (hco.offOwner >= 0) {
        AActor* own = static_cast<AActor*>(ReadPtr(hitActor, hco.offOwner));
        if (IsValidPtr(own)) {
            UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(own));
            if (IsValidPtr(ocls) && GetClassOffsets(ocls).isHandsActor) return true;
        }
    }
    return false;
}

static float FindNearestLivePawnHitOnRay(const std::string& shooterId, const FVector& start,
                                         float dx, float dy, float dz, float maxDist) {
    if (maxDist <= 8.0f) return maxDist;
    const float dxy2 = dx * dx + dy * dy;
    float bestPawnT = maxDist;
    for (const auto& kv : g_sess.unitLast) {
        if (!shooterId.empty() && kv.first == shooterId) continue;
        const auto& u = kv.second;
        if (!u.hasSample) continue;
        if ((u.flags & 1u) == 0u || (u.flags & 8u) != 0u || (u.flags & (1u << 28u)) != 0u) continue; // dead / incap / EMT-evac
        const float ocx = start.X - u.x;
        const float ocy = start.Y - u.y;
        const float rad = 20.0f;
        float tHit = -1.0f;
        if (dxy2 > 1e-6f) {
            const float b = ocx * dx + ocy * dy;
            const float c = ocx * ocx + ocy * ocy - rad * rad;
            const float disc = b * b - dxy2 * c;
            if (disc < 0.0f) continue;
            const float sq = std::sqrt(disc);
            const float t0 = (-b - sq) / dxy2;
            const float t1 = (-b + sq) / dxy2;
            tHit = (t0 >= 8.0f) ? t0 : ((t1 >= 8.0f) ? t1 : -1.0f);
        } else {
            if (ocx * ocx + ocy * ocy > rad * rad) continue;
            tHit = (dz != 0.0f) ? (((u.z + 24.0f) - start.Z) / dz) : -1.0f;
        }
        if (tHit < 8.0f || tHit >= bestPawnT) continue;
        const float hz = start.Z + dz * tHit;
        const bool isCrouched = ((u.flags & 2u) != 0u);
        const float zBot = isCrouched ? -48.0f : -66.0f;
        const float zTop = isCrouched ? 44.0f : 66.0f;
        if (hz >= u.z + zBot && hz <= u.z + zTop) {
            bestPawnT = tHit;
        }
    }
    return bestPawnT;
}

static void ComputeTracerPath3D(ULevel* level, AActor* shooter, const FVector& pos, float eyeH,
                                float pitchRad, float yawRad, float maxDist, bool allowDoorPen,
                                std::vector<BulletPathNode>& outPath,
                                float& outTx, float& outTy, float& outTz,
                                bool canShootThroughGlass = true,
                                const std::string& shooterIdForPawnStop = {}) {
    outPath.clear();
    const float cp = std::cos(pitchRad);
    const float dx = cp * std::cos(yawRad);
    const float dy = cp * std::sin(yawRad);
    const float dz = std::sin(pitchRad);
    const FVector start{pos.X, pos.Y, pos.Z + eyeH};
    const float fallbackDist = std::min(maxDist, 600.0f);
    outTx = start.X + dx * fallbackDist;
    outTy = start.Y + dy * fallbackDist;
    outTz = start.Z + dz * fallbackDist;
    if (!g_cfg.recordFireTracers || !g_fnSingleLineCheck || !IsValidPtr(level)) return;

    outPath.push_back({start.X, start.Y, start.Z, 0});
    FVector curStart = start;
    AActor* curIgnore = shooter;
    float remDist = maxDist;
    float traveled = 0.0f;
    const FVector zeroExt{0.0f, 0.0f, 0.0f};
    const uint32_t traceFlags = canShootThroughGlass ? kTraceFlagsStaticWorld : kTraceFlagsTaserWorld;
    int penHops = 0;

    for (int iter = 0; iter < 8 && remDist > 8.0f; ++iter) {
        const FVector end{curStart.X + dx * remDist, curStart.Y + dy * remDist, curStart.Z + dz * remDist};
        FCheckResult hit{};
        hit.Time = 1.0f;
        const int32_t clear = g_fnSingleLineCheck(level, &hit, curIgnore, &end, &curStart, traceFlags, zeroExt);
        if (clear == 0 && hit.Time < 1.0f &&
            std::isfinite(hit.Location.X) && std::isfinite(hit.Location.Y) && std::isfinite(hit.Location.Z)) {
            const float segDist = std::max(0.0f, hit.Time * remDist);
            if (!canShootThroughGlass && IsValidPtr(hit.Actor) && IsTaserTraceIgnoredActor(hit.Actor, shooter)) {
                const float stepPast = 4.0f;
                curStart = {hit.Location.X + dx * stepPast, hit.Location.Y + dy * stepPast, hit.Location.Z + dz * stepPast};
                curIgnore = hit.Actor;
                traveled += segDist + stepPast;
                remDist -= (segDist + stepPast);
                continue;
            }
            if (allowDoorPen && penHops < 2 && IsHitActorADoor(hit.Actor)) {
                outPath.push_back({hit.Location.X, hit.Location.Y, hit.Location.Z, 1});
                const float stepPast = 18.0f;
                curStart = {hit.Location.X + dx * stepPast, hit.Location.Y + dy * stepPast, hit.Location.Z + dz * stepPast};
                curIgnore = hit.Actor;
                traveled += segDist + stepPast;
                remDist -= (segDist + stepPast);
                ++penHops;
                continue;
            }
            traveled += segDist;
            outPath.push_back({hit.Location.X, hit.Location.Y, hit.Location.Z, 3});
            outTx = hit.Location.X;
            outTy = hit.Location.Y;
            outTz = hit.Location.Z;
            break;
        }
        traveled += remDist;
        outPath.push_back({end.X, end.Y, end.Z, 3});
        outTx = end.X;
        outTy = end.Y;
        outTz = end.Z;
        break;
    }
    if (outPath.size() >= 2) {
        outPath.back().tag = 3;
        outTx = outPath.back().x;
        outTy = outPath.back().y;
        outTz = outPath.back().z;
    }
    // For single-segment non-penetrating fallback shots (e.g. Beanbag / BreachingSG / non-pen firearms),
    // stop cleanly on the nearest live Pawn along the ray instead of passing through to the far wall!
    if (!allowDoorPen && !shooterIdForPawnStop.empty() && outPath.size() == 2 && traveled > 8.0f) {
        const float pawnT = FindNearestLivePawnHitOnRay(shooterIdForPawnStop, start, dx, dy, dz, traveled);
        if (pawnT < traveled) {
            outTx = start.X + dx * pawnT;
            outTy = start.Y + dy * pawnT;
            outTz = start.Z + dz * pawnT;
            outPath.back() = {outTx, outTy, outTz, 3};
        }
    }
}

struct TaserProbeSnap {
    bool valid = false;
    FVector targetLoc{};
    AActor* victim = nullptr;
};

static constexpr int kMaxTaserProbeSnaps = 4;

static int ReadTaserProbesSnapshot(void* wepPtr, const ClassOffsets& wco, TaserProbeSnap outSnaps[kMaxTaserProbeSnaps]) {
    for (int i = 0; i < kMaxTaserProbeSnaps; ++i) outSnaps[i] = {};
    if (!IsValidPtr(wepPtr) || wco.offTaserProbes < 0 || wco.taserProbeArrayDim <= 0 || wco.taserProbeElemSize < 16) {
        return 0;
    }
    const int n = std::min(wco.taserProbeArrayDim, kMaxTaserProbeSnaps);
    const size_t totalBytes = static_cast<size_t>(n) * static_cast<size_t>(wco.taserProbeElemSize);
    const auto* base = reinterpret_cast<const uint8_t*>(wepPtr) + wco.offTaserProbes;
    if (!IsReadableRange(base, totalBytes)) return 0;
    for (int i = 0; i < n; ++i) {
        const uint8_t* elem = base + static_cast<size_t>(i) * static_cast<size_t>(wco.taserProbeElemSize);
        FVector tl{};
        std::memcpy(&tl, elem, sizeof(FVector)); // TaserProbeShot.TargetLocation is +0x00 across Vanilla/TSS/SEF/FR/FRTE/FRTE2
        AActor* vic = nullptr;
        std::memcpy(&vic, elem + 12, sizeof(AActor*)); // TaserProbeShot.Victim is +0x0C across all versions
        if (std::isfinite(tl.X) && std::isfinite(tl.Y) && std::isfinite(tl.Z)) {
            outSnaps[i].valid = true;
            outSnaps[i].targetLoc = tl;
            outSnaps[i].victim = IsValidPtr(vic) ? vic : nullptr;
        }
    }
    return n;
}

// Engine-faithful non-penetrating 3D trace for Taser / Stingray / TaserShield / X12SG:
// - Respects live weapon Range (336 Vanilla/TSS, 457 BTLA, 560 FR, 1000/2000/4000 FRTE/FRTE2)
// - Zero penetration: stops at the nearest solid wall, cover, closed DoorModel, glass (bCanShootThroughGlass=false),
//   enemy shield, OR live Pawn cylinder — never shoots through victims or closed doors!
static void ComputeTaserPath3D(ULevel* level, AActor* shooter, const std::string& shooterId,
                               const FVector& pos, float eyeH,
                               float pitchRad, float yawRad, float maxRange,
                               const FVector* authoritativeHit, AActor* knownVictim,
                               float& outTx, float& outTy, float& outTz) {
    const FVector start{pos.X, pos.Y, pos.Z + eyeH};
    const float cp = std::cos(pitchRad);
    float dx = cp * std::cos(yawRad);
    float dy = cp * std::sin(yawRad);
    float dz = std::sin(pitchRad);

    // 1. Authoritative engine Taser.probes[i].TargetLocation (exact hit point + range + non-penetration!)
    if (authoritativeHit &&
        std::isfinite(authoritativeHit->X) && std::isfinite(authoritativeHit->Y) && std::isfinite(authoritativeHit->Z)) {
        outTx = authoritativeHit->X;
        outTy = authoritativeHit->Y;
        outTz = authoritativeHit->Z;
        return;
    }

    // 2. Synchronous ReactToBeingTased victim hit (e.g. FRTE X12SG rounds where cartridge >= 2):
    //    Aim directly at victim's chest surface and stop there (or at any closer solid wall/obstacle).
    float maxDist = maxRange;
    if (IsValidPtr(knownVictim) && g_fnGetClass) {
        UClass* vcls = g_fnGetClass(reinterpret_cast<const UObject*>(knownVictim));
        if (IsValidPtr(vcls)) {
            const auto& vco = GetClassOffsets(vcls);
            const FVector vloc = ReadVec(knownVictim, vco.offLoc);
            if (std::isfinite(vloc.X) && std::isfinite(vloc.Y) && std::isfinite(vloc.Z)) {
                const float tx = vloc.X - start.X;
                const float ty = vloc.Y - start.Y;
                const float tz = (vloc.Z + 28.0f) - start.Z;
                const float vd = std::sqrt(tx * tx + ty * ty + tz * tz);
                // Synchronous ReactToBeingTased already proved engine LOS & range — never clamp down to an underestimated fallback!
                const float victimCap = std::max(maxRange + 160.0f, 5000.0f);
                if (vd >= 2.0f && vd <= victimCap) {
                    dx = tx / vd;
                    dy = ty / vd;
                    dz = tz / vd;
                    const float surfDist = (vd > 24.0f) ? (vd - 14.0f) : vd;
                    maxDist = std::max(4.0f, surfDist);
                }
            }
        }
    }

    float bestDist = maxDist;
    outTx = start.X + dx * bestDist;
    outTy = start.Y + dy * bestDist;
    outTz = start.Z + dz * bestDist;

    // 3. Non-penetrating world/door/glass/shield trace (skipping skeletal SwatDoor, hidden volumes, own Hands/Shield)
    if (g_cfg.recordFireTracers && g_fnSingleLineCheck && IsValidPtr(level)) {
        FVector curStart = start;
        AActor* curIgnore = shooter;
        float traveled = 0.0f;
        const FVector zeroExt{0.0f, 0.0f, 0.0f};
        for (int hop = 0; hop < 6 && traveled < maxDist - 2.0f; ++hop) {
            const float rem = maxDist - traveled;
            const FVector end{curStart.X + dx * rem, curStart.Y + dy * rem, curStart.Z + dz * rem};
            FCheckResult hit{};
            hit.Time = 1.0f;
            const int32_t clear = g_fnSingleLineCheck(level, &hit, curIgnore, &end, &curStart, kTraceFlagsTaserWorld, zeroExt);
            if (clear == 0 && hit.Time < 1.0f &&
                std::isfinite(hit.Location.X) && std::isfinite(hit.Location.Y) && std::isfinite(hit.Location.Z)) {
                const float segDist = std::max(0.0f, hit.Time * rem);
                if (IsValidPtr(hit.Actor) && IsTaserTraceIgnoredActor(hit.Actor, shooter)) {
                    const float stepPast = 4.0f;
                    traveled += segDist + stepPast;
                    curStart = {hit.Location.X + dx * stepPast, hit.Location.Y + dy * stepPast, hit.Location.Z + dz * stepPast};
                    curIgnore = hit.Actor;
                    continue;
                }
                bestDist = traveled + segDist;
                outTx = hit.Location.X;
                outTy = hit.Location.Y;
                outTz = hit.Location.Z;
                break;
            }
            break;
        }
    }

    // 4. Stop at the nearest live Pawn hit along the non-penetrating ray (if no explicit knownVictim already capped it)
    if (!IsValidPtr(knownVictim) && bestDist > 8.0f) {
        const float bestPawnT = FindNearestLivePawnHitOnRay(shooterId, start, dx, dy, dz, bestDist);
        if (bestPawnT < bestDist) {
            bestDist = bestPawnT;
            outTx = start.X + dx * bestDist;
            outTy = start.Y + dy * bestDist;
            outTz = start.Z + dz * bestDist;
        }
    }
}

// Engine-faithful 3D ballistic gravity-arc first-impact solver for Grenade Launchers (HK69 / Arwen37 / M203 / M320):
// Engine.u DefaultGravity = -1500.0 UU/s^2; steps parabolic flight with SingleLineCheck(kTraceFlagsStaticWorld)
// to find the true 3D landing/wall-impact point instead of casting a flat straight laser!
static void ComputeBallisticArc3D(ULevel* level, AActor* shooter, const FVector& start,
                                  float dirX, float dirY, float dirZ,
                                  float muzzleSpeed, float maxRange,
                                  float& outTx, float& outTy, float& outTz) {
    constexpr float kGravityZ = -1500.0f;
    constexpr float kDt = 0.05f;
    constexpr int kMaxSteps = 70; // up to 3.5s flight (2x fewer SingleLineCheck calls)
    const float spd = (muzzleSpeed >= 200.0f && muzzleSpeed <= 100000.0f) ? muzzleSpeed : 3000.0f;
    FVector cur = start;
    FVector vel{dirX * spd, dirY * spd, dirZ * spd};
    outTx = start.X + dirX * std::min(maxRange, 450.0f);
    outTy = start.Y + dirY * std::min(maxRange, 450.0f);
    outTz = start.Z + dirZ * std::min(maxRange, 450.0f);
    if (!g_cfg.recordFireTracers || !g_fnSingleLineCheck || !IsValidPtr(level)) return;

    const FVector zeroExt{0.0f, 0.0f, 0.0f};
    float travel = 0.0f;
    for (int step = 0; step < kMaxSteps && travel < maxRange; ++step) {
        FVector next{
            cur.X + vel.X * kDt,
            cur.Y + vel.Y * kDt,
            cur.Z + vel.Z * kDt + 0.5f * kGravityZ * kDt * kDt
        };
        FCheckResult hit{};
        hit.Time = 1.0f;
        const int32_t clear = g_fnSingleLineCheck(level, &hit, shooter, &next, &cur, kTraceFlagsStaticWorld, zeroExt);
        if (clear == 0 && hit.Time < 1.0f &&
            std::isfinite(hit.Location.X) && std::isfinite(hit.Location.Y) && std::isfinite(hit.Location.Z)) {
            outTx = hit.Location.X;
            outTy = hit.Location.Y;
            outTz = hit.Location.Z;
            return;
        }
        travel += std::sqrt((next.X - cur.X) * (next.X - cur.X) +
                            (next.Y - cur.Y) * (next.Y - cur.Y) +
                            (next.Z - cur.Z) * (next.Z - cur.Z));
        cur = next;
        vel.Z += kGravityZ * kDt;
    }
    outTx = cur.X;
    outTy = cur.Y;
    outTz = cur.Z;
}

static bool TryBuildBulletPathFromAmmoImpacts(ULevel* level, const std::string& actorId, void* wepPtr,
                                              bool isShotgun, bool allowDoorPen,
                                              const FVector& muzzle, float pitchRad, float yawRad,
                                              std::vector<BulletPathNode>& outPath,
                                              float& outTx, float& outTy, float& outTz,
                                              bool isSniper = false,
                                              std::vector<FVector>* outRawImpacts = nullptr,
                                              int32_t shotsPerRound = 0,
                                              bool isAiShooter = false) {
    if (outRawImpacts) outRawImpacts->clear();
    auto it = g_sess.ammoImpacts.find(actorId);
    if (it == g_sess.ammoImpacts.end() || it->second.empty()) return false;
    auto& buf = it->second;
    const int64_t nowQpc = QpcNow();
    // Pick the newest impact cluster belonging to this weapon within the last 90 ms (160 ms for SniperViewport)
    const int64_t maxAgeUs = isSniper ? 160000 : 90000;
    const int32_t curWepNameIdx = IsValidPtr(wepPtr) ? ReadInt32(wepPtr, 0x20) : -1;
    int64_t latestQpc = -1;
    uint64_t latestTickSeq = 0;
    for (auto rit = buf.rbegin(); rit != buf.rend(); ++rit) {
        if (wepPtr && rit->wepPtr &&
            (rit->wepPtr != wepPtr || (curWepNameIdx >= 0 && rit->wepNameIdx >= 0 && rit->wepNameIdx != curWepNameIdx))) continue;
        if (QpcUs(nowQpc - rit->qpc) > maxAgeUs) break;
        latestQpc = rit->qpc;
        latestTickSeq = rit->tickSeq;
        break;
    }
    if (latestQpc < 0) {
        buf.clear();
        return false;
    }

    // Collect all Ammo.SetLocation points from the exact same ULevel::Tick sequence (immune to GC/hitch > 3.5 ms!),
    // rejecting uninitialized (0,0,0) ExitLocation sentinels (e.g. HandleDoorImpact when ExitLocation=(0,0,0)).
    std::vector<FVector> pts;
    pts.reserve(16);
    for (const auto& s : buf) {
        if (wepPtr && s.wepPtr &&
            (s.wepPtr != wepPtr || (curWepNameIdx >= 0 && s.wepNameIdx >= 0 && s.wepNameIdx != curWepNameIdx))) continue;
        if (latestTickSeq > 0) {
            if (s.tickSeq != latestTickSeq) continue;
        } else {
            const int64_t dt = latestQpc - s.qpc;
            if (dt < 0 || QpcUs(dt) > 8000) continue;
        }
        if (!std::isfinite(s.x) || !std::isfinite(s.y) || !std::isfinite(s.z)) continue;
        if (std::fabs(s.x) < 0.05f && std::fabs(s.y) < 0.05f && std::fabs(s.z) < 0.05f) continue;
        if (!pts.empty()) {
            const float d3 = std::sqrt(
                (s.x - pts.back().X) * (s.x - pts.back().X) +
                (s.y - pts.back().Y) * (s.y - pts.back().Y) +
                (s.z - pts.back().Z) * (s.z - pts.back().Z));
            if (d3 < 1.5f) continue;
        }
        pts.push_back({s.x, s.y, s.z});
    }
    buf.clear();
    if (pts.empty()) return false;
    if (outRawImpacts) *outRawImpacts = pts;

    const float cp = std::cos(pitchRad);
    const float ax = cp * std::cos(yawRad);
    const float ay = cp * std::sin(yawRad);
    const float az = std::sin(pitchRad);

    auto vecLen = [](float x, float y, float z) -> float {
        return std::sqrt(x * x + y * y + z * z);
    };

    // Guard: first hit must lie broadly forward from muzzle (allows recoil/spread up to ~48 deg;
    // SniperViewport allows wider margin in case player closes viewport right after firing)
    const float f0x = pts[0].X - muzzle.X, f0y = pts[0].Y - muzzle.Y, f0z = pts[0].Z - muzzle.Z;
    const float d0 = vecLen(f0x, f0y, f0z);
    if (d0 < 4.0f || d0 > 100000.0f) return false;
    const float dot0 = (f0x * ax + f0y * ay + f0z * az) / d0;
    if (dot0 < (isSniper ? 0.35f : 0.65f)) return false;

    // Authoritative multi-pellet classification via Ammunition.ShotsPerRound:
    // - ShotsPerRound > 1 (buckshot / birdshot / flechette): multi-pellet spread!
    // - ShotsPerRound == 1 (all rifles, SMGs, pistols, shotgun slugs): ALWAYS single-projectile (NEVER misclassify
    //   a multi-bounce ricochet whose distance reverses back toward the shooter as multi-pellet!).
    // - ShotsPerRound <= 0 (offset unavailable): conservative fallback ONLY on confirmed isShotgun classes.
    bool multiPellet = false;
    if (shotsPerRound > 1) {
        multiPellet = (pts.size() >= 2);
    } else if (shotsPerRound <= 0 && isShotgun && pts.size() >= 3) {
        int forwardConePts = 0;
        for (const auto& p : pts) {
            const float vx = p.X - muzzle.X, vy = p.Y - muzzle.Y, vz = p.Z - muzzle.Z;
            const float vl = vecLen(vx, vy, vz);
            if (vl > 10.0f && ((vx * ax + vy * ay + vz * az) / vl) > 0.90f) {
                ++forwardConePts;
            }
        }
        if (forwardConePts >= 3) multiPellet = true;
    }

    outPath.clear();
    outPath.push_back({muzzle.X, muzzle.Y, muzzle.Z, 0});

    if (multiPellet) {
        // Choose representative center pellet (most aligned with aim)
        size_t bestIdx = 0;
        float bestScore = -2.0f;
        for (size_t i = 0; i < pts.size(); ++i) {
            const float vx = pts[i].X - muzzle.X, vy = pts[i].Y - muzzle.Y, vz = pts[i].Z - muzzle.Z;
            const float vl = vecLen(vx, vy, vz);
            if (vl < 6.0f) continue;
            const float al = (vx * ax + vy * ay + vz * az) / vl;
            if (al > bestScore) { bestScore = al; bestIdx = i; }
        }
        const FVector& bp = pts[bestIdx];
        const float bvx = bp.X - muzzle.X, bvy = bp.Y - muzzle.Y, bvz = bp.Z - muzzle.Z;
        const float bvl = vecLen(bvx, bvy, bvz);
        // Emit penetration (tag=1) when another pellet impact lies collinearly behind bp within bounded muzzle parallax
        // (~2.6 deg far, up to ~8 deg at close range to account for AI GripRHand / lean parallax without catching ricochets).
        int farIdx = -1;
        float farD = bvl;
        if (bvl > 6.0f) {
            const float mpUncertUU = isAiShooter ? 20.0f : 12.0f;
            const float mpColCos = std::cos(std::min(0.14f, std::atan2(mpUncertUU, std::max(bvl, 40.0f)) + 0.045f));
            const float ux = bvx / bvl, uy = bvy / bvl, uz = bvz / bvl;
            for (size_t i = 0; i < pts.size(); ++i) {
                if (i == bestIdx) continue;
                const float ex = pts[i].X - bp.X, ey = pts[i].Y - bp.Y, ez = pts[i].Z - bp.Z;
                const float el = vecLen(ex, ey, ez);
                if (el > 40.0f && ((ex * ux + ey * uy + ez * uz) / el) > mpColCos && (bvl + el) > farD) {
                    farD = bvl + el;
                    farIdx = static_cast<int>(i);
                }
            }
        }
        if (farIdx >= 0) {
            outPath.push_back({bp.X, bp.Y, bp.Z, 1});
            outPath.push_back({pts[farIdx].X, pts[farIdx].Y, pts[farIdx].Z, 3});
        } else {
            outPath.push_back({bp.X, bp.Y, bp.Z, 3});
        }
    } else {
        // Single-projectile weapon: reconstruct exact penetration (tag=1) and real engine ricochet bounces (tag=2)!
        float curDirX = f0x / d0, curDirY = f0y / d0, curDirZ = f0z / d0;
        outPath.push_back({pts[0].X, pts[0].Y, pts[0].Z, 3});

        const float muzzleUncertUU = isAiShooter ? 22.0f : (isSniper ? 8.0f : 14.0f);
        const float node1MaxPenRad = std::min(0.244346f, std::atan2(muzzleUncertUU, std::max(d0, 40.0f)) + 0.06f);
        const float node1ColCos = std::cos(node1MaxPenRad);

        for (size_t i = 1; i < pts.size() && outPath.size() < 7; ++i) {
            const auto& prev = outPath.back();
            const float vx = pts[i].X - prev.x, vy = pts[i].Y - prev.y, vz = pts[i].Z - prev.z;
            const float d = vecLen(vx, vy, vz);
            if (d < 2.0f) continue;
            const float nx = vx / d, ny = vy / d, nz = vz / d;
            const float cosAng = curDirX * nx + curDirY * ny + curDirZ * nz;

            // Node 1 allows exact bounded muzzle-parallax angle (<= 14 deg); Node 2+ uses exact engine HitLocations (6.0 deg)!
            const float colCos = (outPath.size() >= 3) ? 0.994522f : node1ColCos;
            // Downward-to-upward floor bounce guard: a bullet traveling downward cannot penetrate straight through
            // a floor and emerge upward — any >= 10 deg upward rebound is strictly a ricochet (tag=2)!
            const bool isFloorRebound = (curDirZ < -0.08f && nz > 0.08f && cosAng < 0.984808f);
            const bool isCollinear = (cosAng > colCos) && !isFloorRebound;

            // Check if pts[i] is an ExitLocation closely paired with a subsequent collinear point (look ahead past SpawnBloodEffects!)
            bool hasCollinearNext = false;
            for (size_t j = i + 1; j < pts.size() && j <= i + 3; ++j) {
                const float wx = pts[j].X - prev.x, wy = pts[j].Y - prev.y, wz = pts[j].Z - prev.z;
                const float wl = vecLen(wx, wy, wz);
                if (wl > d + 20.0f) {
                    const float wCos = (wx * curDirX + wy * curDirY + wz * curDirZ) / wl;
                    const float wNz = wz / wl;
                    const bool wFloorRebound = (curDirZ < -0.08f && wNz > 0.08f && wCos < 0.984808f);
                    if (wCos > colCos && !wFloorRebound) {
                        hasCollinearNext = true;
                        break;
                    }
                }
            }

            if (isCollinear) {
                // Collinear forward continuation
                if (d <= 42.0f) {
                    if (hasCollinearNext) {
                        // ExitLocation of a penetrated door/wall/pawn -> mark prev as penetration and skip tight exit duplicate
                        outPath.back().tag = 1;
                        continue;
                    }
                    // Last point is only a close ExitLocation (e.g. HandleDoorImpact always calls SetLocation(ExitLocation)
                    // even when bPenetratesDoors=false, or bullet penetrated out into open sky!)
                    if (allowDoorPen && i + 1 == pts.size() && g_fnSingleLineCheck && IsValidPtr(level)) {
                        const FVector probeStart{pts[i].X + curDirX * 6.0f, pts[i].Y + curDirY * 6.0f, pts[i].Z + curDirZ * 6.0f};
                        const FVector probeEnd{probeStart.X + curDirX * 500.0f, probeStart.Y + curDirY * 500.0f, probeStart.Z + curDirZ * 500.0f};
                        FCheckResult ph{};
                        ph.Time = 1.0f;
                        const FVector zeroExt{0.0f, 0.0f, 0.0f};
                        if (g_fnSingleLineCheck(level, &ph, nullptr, &probeEnd, &probeStart, kTraceFlagsStaticWorld, zeroExt) != 0) {
                            // Penetrated through door into open sky -> show penetration + exit continuation
                            outPath.back().tag = 1;
                            outPath.push_back({probeEnd.X, probeEnd.Y, probeEnd.Z, 3});
                        }
                    }
                    continue;
                }
                // Bullet flew > 42 UU collinearly behind the first surface -> real penetration!
                outPath.back().tag = 1;
                outPath.push_back({pts[i].X, pts[i].Y, pts[i].Z, 3});
                curDirX = nx; curDirY = ny; curDirZ = nz;
            } else {
                // Non-collinear deflection!
                if (d <= 35.0f && hasCollinearNext) {
                    // Angled ExitLocation on a tilted door/mesh/pawn followed by straight continuation -> not a ricochet
                    outPath.back().tag = 1;
                    continue;
                }
                // Collapse SpawnBloodEffects jitter (< 18 UU) and terminal skeletal ExitLocation 180-deg reversals (<= 32 UU)
                if (d < 18.0f) continue;
                if (d <= 32.0f && cosAng < -0.75f && (i + 1 == pts.size())) continue;
                // Guard against uninitialized / cross-map bogus non-collinear teleports
                if (d > 6000.0f) continue;
                // Genuine SEF/FR/FRTE engine ricochet bounce!
                outPath.back().tag = 2;
                outPath.push_back({pts[i].X, pts[i].Y, pts[i].Z, 3});
                curDirX = nx; curDirY = ny; curDirZ = nz;
            }
        }
    }

    if (outPath.size() >= 2) {
        outTx = outPath.back().x;
        outTy = outPath.back().y;
        outTz = outPath.back().z;
        return true;
    }
    return false;
}

static void ResolveBlastZEndpoints(ULevel* level, AActor* ignoreActor, const FVector& pos,
                                   float fallbackStartOff, float fallbackEndOff,
                                   uint32_t ceilTraceFlags, bool anchorToFloorPawnZ,
                                   float& outStartZ, float& outEndZ,
                                   float maxRad = 0.0f, float* outFloorZ = nullptr,
                                   bool* outHasFloorZ = nullptr, float* outEffHorizRad = nullptr,
                                   float* outCeilCap = nullptr) {
    const FVector zeroExt{0.0f, 0.0f, 0.0f};
    float wantStartZ = pos.Z + fallbackStartOff;
    float wantEndZ = pos.Z + fallbackEndOff;
    if (outFloorZ) *outFloorZ = pos.Z - 6.0f;
    if (outHasFloorZ) *outHasFloorZ = false;
    if (outEffHorizRad) *outEffHorizRad = maxRad;
    if (outCeilCap) *outCeilCap = std::max(wantStartZ, wantEndZ) + 64.0f;

    if (anchorToFloorPawnZ && g_fnSingleLineCheck && IsValidPtr(level)) {
        // Resolve the first room/ground BSP floor directly below the blast origin (ignoring tabletops/counters/shelves!).
        // UE2 SwatPawn standing Location.Z sits at roomFloorZ + 66..71 UU (crouching ~+54 UU).
        // Reaching up to 420 UU downward also accurately resolves mid-air outdoor bursts (e.g. MP-Foodwall street airburst
        // at Z=+93.5 over street floorZ=-140) to the true impacted ground plane while indoor 2F bursts stop at the 2F floor!
        const FVector dnStart{pos.X, pos.Y, pos.Z + 4.0f};
        const FVector dnEnd{pos.X, pos.Y, pos.Z - 420.0f};
        FCheckResult flHit{};
        flHit.Time = 1.0f;
        if (g_fnSingleLineCheck(level, &flHit, ignoreActor, &dnEnd, &dnStart, kTraceFlagsBspOnly, zeroExt) == 0 &&
            flHit.Time < 1.0f && std::isfinite(flHit.Location.Z)) {
            const float floorZ = flHit.Location.Z;
            const float heightAboveFloor = pos.Z - floorZ;
            const float targetPawnZ = floorZ + 66.0f;
            const bool withinSphere = (maxRad <= 0.0f) || (std::fabs(pos.Z - targetPawnZ) < maxRad * 0.96f);
            if (heightAboveFloor >= -8.0f && heightAboveFloor <= 380.0f && withinSphere) {
                wantStartZ = (pos.Z < floorZ + 4.0f) ? (floorZ + 4.0f) : pos.Z;
                wantEndZ = targetPawnZ;
                if (outFloorZ) *outFloorZ = floorZ;
                if (outHasFloorZ) *outHasFloorZ = true;
                if (outEffHorizRad && maxRad > 0.0f) {
                    const float dz = wantStartZ - wantEndZ;
                    if (std::fabs(dz) > 24.0f) {
                        *outEffHorizRad = std::sqrt(std::max(0.0f, maxRad * maxRad - dz * dz));
                    }
                }
            }
        }
    }

    // 3D Ceiling-clamp guard: prevent mid-air / high-shelf detonations from poking into the upper floor!
    const float topReqZ = std::max(wantStartZ, wantEndZ);
    float ceilZ = topReqZ + 64.0f;
    if (topReqZ > pos.Z + 6.0f && g_fnSingleLineCheck && IsValidPtr(level)) {
        const FVector upStart{pos.X, pos.Y, pos.Z + 4.0f};
        const FVector upEnd{pos.X, pos.Y, topReqZ + 14.0f};
        FCheckResult ceilHit{};
        ceilHit.Time = 1.0f;
        if (g_fnSingleLineCheck(level, &ceilHit, ignoreActor, &upEnd, &upStart, ceilTraceFlags, zeroExt) == 0 &&
            ceilHit.Time < 1.0f && std::isfinite(ceilHit.Location.Z)) {
            ceilZ = ceilHit.Location.Z - 10.0f;
        }
    }
    const float ceilCap = std::max(pos.Z, ceilZ);
    outStartZ = std::min(wantStartZ, ceilCap);
    outEndZ = std::min(wantEndZ, ceilCap);
    if (outCeilCap) *outCeilCap = ceilCap;
}

// Exact 3D floor-plane LOS refinement for instant blasts (Flashbang, Stinger, Frag, GL_Frag, C2, RWO GasCan/Traps).
// Handles BOTH failure modes of a single straight 800-UU sloped ray:
//   1. Inward shadow check [0, baseDist]: catches elevated furniture legs (nightstands) & elevated props (GasCan on box)
//      whose flat long ray passes under/over cover that actually blocks Pawns closer along the floor plane.
//   2. Outward low-cover & raised-step recovery (baseDist, maxRad]: when the flat 800-UU ray clips a low table/counter
//      (e.g. MP-Getts low desk at d=234 UU) or a raised doorway floor step (e.g. MP-Getts D11 -144 -> -112 step),
//      closer/standing Pawns BEYOND that hit have a STEEPER clear FastTrace(0x0286) to localFloorZ + 66!
//      Full-height walls, tall cover, and closed doors fail the first probe immediately (1-2 traces) and stay blocked.
static float RefineFloorPlaneBlastRay(ULevel* level, AActor* ignoreActor,
                                      const FVector& start, float dirX, float dirY, float targetZ,
                                      float baseDist, float maxRad, float sphereRad, float refFloorZ,
                                      float ceilCap, bool checkReverse, bool allowOutwardRecovery) {
    if (!g_fnSingleLineCheck || !IsValidPtr(level) || maxRad <= 10.0f) return baseDist;
    const FVector zeroExt{0.0f, 0.0f, 0.0f};

    auto segmentClear = [&](const FVector& from, const FVector& to) -> bool {
        FCheckResult h{};
        h.Time = 1.0f;
        // Pure boolean LOS check: TRACE_StopAtFirstHit (0x0286) is exact and fast when hit.Time is not used.
        return g_fnSingleLineCheck(level, &h, ignoreActor, &to, &from, kTraceFlagsFastTrace, zeroExt) != 0;
    };

    auto canReachAtZ = [&](float d, float zVal) -> bool {
        if (sphereRad > 0.0f) {
            const float dz = zVal - start.Z;
            if ((d * d + dz * dz) > (sphereRad * sphereRad)) return false;
        }
        const FVector target{start.X + dirX * d, start.Y + dirY * d, zVal};
        if (!segmentClear(start, target)) return false;
        if (checkReverse && !segmentClear(target, start)) return false;
        return true;
    };

    auto canReach = [&](float d) -> bool {
        return canReachAtZ(d, targetZ);
    };

    float refined = baseDist;
    if (baseDist > 10.0f && (std::fabs(targetZ - start.Z) > 6.0f || checkReverse)) {
        const float maxProbe = std::max(4.0f, baseDist - 3.0f);
        const float step = std::clamp(maxProbe / 10.0f, 20.0f, 52.0f);
        float ds[20];
        bool vis[20];
        int n = 0;
        for (float d = std::min(maxProbe, step); d < maxProbe - 4.0f && n < 19; d += step) {
            ds[n++] = d;
        }
        ds[n++] = maxProbe;

        int firstVis = -1;
        int shadowBreakK = -1;
        for (int k = 0; k < n; ++k) {
            vis[k] = canReach(ds[k]);
            if (vis[k]) {
                if (firstVis < 0) firstVis = k;
            } else if (firstVis >= 0 && k > firstVis && !vis[k - 1]) {
                // Two consecutive blocked samples after firstVis -> shadow boundary found, short-circuit remaining probes!
                shadowBreakK = k - 1;
                break;
            }
        }

        if (firstVis < 0 || (firstVis > 0 && ds[firstVis] > 90.0f)) {
            float lo = 0.0f, hi = ds[0];
            for (int bi = 0; bi < 4; ++bi) {
                const float mid = (lo + hi) * 0.5f;
                if (canReach(mid)) lo = mid;
                else hi = mid;
            }
            refined = std::min(baseDist, lo);
        } else {
            if (shadowBreakK < 0 && n >= 2 && !vis[n - 1] && (n - 1) > firstVis) {
                shadowBreakK = n - 1;
            }
            if (shadowBreakK > 0) {
                float lo = ds[shadowBreakK - 1];
                float hi = ds[shadowBreakK];
                for (int bi = 0; bi < 4; ++bi) {
                    const float mid = (lo + hi) * 0.5f;
                    if (canReach(mid)) lo = mid;
                    else hi = mid;
                }
                refined = std::min(baseDist, lo);
            }
        }
    }

    // Outward recovery beyond initial flat-ray hit: catches low tables/desks/crates & raised doorway steps
    // while rejecting full-height walls, tall shelves, and closed doors in 1-2 FastTraces!
    if (allowOutwardRecovery && baseDist >= 10.0f && baseDist < maxRad - 18.0f && refined >= baseDist - 6.0f) {
        auto resolveLocalPawnZ = [&](float d) -> float {
            const float wx = start.X + dirX * d;
            const float wy = start.Y + dirY * d;
            const float probeTopZ = std::min(ceilCap + 24.0f, std::max(start.Z, targetZ) + 56.0f);
            const FVector dnS{wx, wy, probeTopZ};
            const FVector dnE{wx, wy, refFloorZ - 120.0f};
            FCheckResult fh{};
            fh.Time = 1.0f;
            if (g_fnSingleLineCheck(level, &fh, ignoreActor, &dnE, &dnS, kTraceFlagsBspOnly, zeroExt) == 0 &&
                fh.Time > 0.001f && fh.Time < 1.0f && std::isfinite(fh.Location.Z)) {
                const float lf = fh.Location.Z;
                if (lf >= refFloorZ - 96.0f && lf <= refFloorZ + 96.0f) {
                    return std::min(ceilCap + 36.0f, lf + 66.0f);
                }
            }
            return targetZ;
        };

        auto canReachLocal = [&](float d) -> bool {
            // Fast flat-floor check FIRST (skips vertical BSP floor probe on ~95% of flat rooms!)
            if (canReachAtZ(d, targetZ)) return true;
            const float lz = resolveLocalPawnZ(d);
            if (std::fabs(lz - targetZ) > 4.0f && canReachAtZ(d, lz)) return true;
            return false;
        };

        const float p1 = std::min(maxRad, baseDist + 32.0f);
        const float p2 = std::min(maxRad, baseDist + 66.0f);
        float startMarch = -1.0f;
        if (canReachLocal(p1)) startMarch = p1;
        else if (p2 > p1 + 6.0f && canReachLocal(p2)) startMarch = p2;

        if (startMarch > 0.0f) {
            float lastGood = startMarch;
            const float mStep = 36.0f;
            float d = startMarch + mStep;
            while (d <= maxRad) {
                if (canReachLocal(d)) {
                    lastGood = d;
                    d += mStep;
                } else {
                    // Check one hop ahead in case a thin table leg/railing caused a single-sample dip
                    const float nextD = std::min(maxRad, d + mStep);
                    if (nextD > d + 6.0f && canReachLocal(nextD)) {
                        lastGood = nextD;
                        d = nextD + mStep;
                        continue;
                    }
                    // Binary-refine the true blocking wall or shadow boundary between lastGood and d
                    float lo = lastGood, hi = d;
                    for (int bi = 0; bi < 4; ++bi) {
                        const float mid = (lo + hi) * 0.5f;
                        if (canReachLocal(mid)) lo = mid;
                        else hi = mid;
                    }
                    lastGood = lo;
                    break;
                }
            }
            if (d > maxRad && lastGood < maxRad - 4.0f) {
                if (canReachLocal(maxRad)) lastGood = maxRad;
                else {
                    float lo = lastGood, hi = maxRad;
                    for (int bi = 0; bi < 4; ++bi) {
                        const float mid = (lo + hi) * 0.5f;
                        if (canReachLocal(mid)) lo = mid;
                        else hi = mid;
                    }
                    lastGood = lo;
                }
            }
            if (lastGood > refined) refined = std::min(maxRad, lastGood);
        }
    }
    return refined;
}

static std::vector<int32_t> ComputeBlastOcclusionPoly(ULevel* level, AActor* ignoreActor, const FVector& pos,
                                                      float maxRad, float startZOff, float endZOff,
                                                      bool ignoreDoors = false, bool bspOnly = false,
                                                      bool anchorToFloorPawnZ = false,
                                                      float* outEffZ = nullptr, bool* outHasEffZ = nullptr,
                                                      bool hasConeWindow = false, float coneYawRad = 0.0f, float coneHalfRad = 0.0f) {
    std::vector<int32_t> poly;
    if (outHasEffZ) *outHasEffZ = false;
    if (!g_fnSingleLineCheck || !IsValidPtr(level) || maxRad < 8.0f) return poly;
    constexpr int kRays = 72; // 5-degree angular resolution for crisp wall-corner & furniture occlusion
    poly.resize(kRays, 0);
    const FVector zeroExt{0.0f, 0.0f, 0.0f};
    // VisibleCollidingActors in Engine.dll uses 0x0086 (TRACE_Movers|TRACE_Level|TRACE_LevelGeometry) WITHOUT
    // TRACE_StopAtFirstHit (0x0200)! Passing 0x0200 causes MultiLineCheck to abort on a far BSP wall before
    // checking closer StaticMeshes (tables/nightstands/boxes) in the CollisionHash!
    const uint32_t traceFlags = bspOnly ? kTraceFlagsBspOnly
        : (ignoreDoors ? kTraceFlagsStaticWorld : kTraceFlagsVisibleWorld);

    float safeStartZ = pos.Z + startZOff;
    float safeEndZ = pos.Z + endZOff;
    float resolvedFloorZ = pos.Z - 6.0f;
    bool hasResolvedFloor = false;
    float traceRad = maxRad;
    float ceilZ = std::max(safeStartZ, safeEndZ) + 24.0f;
    ResolveBlastZEndpoints(level, ignoreActor, pos, startZOff, endZOff, traceFlags, anchorToFloorPawnZ,
                           safeStartZ, safeEndZ, maxRad, &resolvedFloorZ, &hasResolvedFloor, &traceRad, &ceilZ);
    if (anchorToFloorPawnZ && hasResolvedFloor && (pos.Z - resolvedFloorZ) > 95.0f) {
        if (outEffZ) *outEffZ = safeEndZ;
        if (outHasEffZ) *outHasEffZ = true;
    }

    auto rayInCone = [&](float ang) -> bool {
        if (!hasConeWindow) return true;
        float d = std::fmod(ang - coneYawRad + 9.42477796f, 6.28318531f) - 3.14159265f;
        return std::fabs(d) <= (coneHalfRad + 0.14f);
    };

    auto castSloped = [&](float sZ, float eZ) -> float {
        const FVector start{pos.X, pos.Y, sZ};
        float maxHit = 0.0f;
        for (int i = 0; i < kRays; ++i) {
            const float ang = static_cast<float>(i) * (6.28318530717958647692f / static_cast<float>(kRays));
            if (!rayInCone(ang)) {
                poly[i] = 0;
                continue;
            }
            const float dirX = std::cos(ang), dirY = std::sin(ang);
            const FVector finalEnd{start.X + dirX * traceRad, start.Y + dirY * traceRad, eZ};
            float dist = traceRad;
            if (!ignoreDoors || bspOnly) {
                FCheckResult hit{};
                hit.Time = 1.0f;
                const int32_t clear = g_fnSingleLineCheck(level, &hit, ignoreActor, &finalEnd, &start, traceFlags, zeroExt);
                if (clear == 0 && hit.Time >= 0.0f && hit.Time < 1.0f) {
                    dist = hit.Time * traceRad;
                }
                if (anchorToFloorPawnZ && !ignoreDoors && !bspOnly) {
                    dist = RefineFloorPlaneBlastRay(level, ignoreActor, start, dirX, dirY, eZ,
                                                    dist, traceRad, maxRad, resolvedFloorZ, ceilZ, false, true);
                }
            } else {
                // Persistent clouds (CS Gas / Smoke): cast through dynamic DoorModels to find the true static walls
                // behind doorways so the Web Player can dynamically clip/expand gas in real time as doors open/close!
                FVector curStart = start;
                AActor* curIgnore = ignoreActor;
                float accum = 0.0f;
                for (int hop = 0; hop < 4 && accum < traceRad - 4.0f; ++hop) {
                    const float rem = traceRad - accum;
                    FCheckResult hit{};
                    hit.Time = 1.0f;
                    const int32_t clear = g_fnSingleLineCheck(level, &hit, curIgnore, &finalEnd, &curStart, traceFlags, zeroExt);
                    if (clear != 0 || hit.Time >= 1.0f) {
                        dist = traceRad;
                        break;
                    }
                    const float seg = std::max(0.0f, hit.Time * rem);
                    if (hop < 3 && IsHitActorADoor(hit.Actor)) {
                        const float step = 18.0f;
                        accum += seg + step;
                        if (accum >= traceRad) { dist = traceRad; break; }
                        const float frac = accum / traceRad;
                        curStart = {start.X + dirX * accum, start.Y + dirY * accum, sZ + (eZ - sZ) * frac};
                        curIgnore = hit.Actor;
                        continue;
                    }
                    dist = std::min(traceRad, accum + seg);
                    break;
                }
            }
            if (dist > maxHit) maxHit = dist;
            poly[i] = static_cast<int32_t>(std::lround(dist));
        }
        return maxHit;
    };
    // If grenade/trap sits embedded inside/under a very low prop (all rays clipped < 14 UU), retry higher (clamped under ceiling)
    if (castSloped(safeStartZ, safeEndZ) < 14.0f) {
        const float retryStartZ = std::min(safeStartZ + 22.0f, std::max(safeStartZ, ceilZ));
        const float retryEndZ = std::min(safeEndZ + 22.0f, std::max(safeEndZ, ceilZ));
        if (retryStartZ > safeStartZ + 2.0f) castSloped(retryStartZ, retryEndZ);
    }

    // Clip instant-blast rays against currently CLOSED solid doors on the impacted floor.
    // Persistent clouds (ignoreDoors=true: gas/smoke) defer door clipping to live playback so opening doors spills gas!
    if (!ignoreDoors && !g_sess.liveDoors.empty()) {
        struct ClosedSeg { float ax, ay, bx, by; };
        std::vector<ClosedSeg> closedDoors;
        const float doorZMin = std::min(pos.Z, safeEndZ) - 115.0f;
        const float doorZMax = std::max(pos.Z, safeEndZ) + 115.0f;
        for (const auto& dkv : g_sess.liveDoors) {
            const DoorSnapshot& dr = dkv.second;
            if (dr.open || dr.detached || !dr.interactive) continue;
            if (dr.actorPtr == ignoreActor) continue;
            if (dr.z < doorZMin || dr.z > doorZMax) continue;
            const float hw = ((dr.w >= 40.0f && dr.w <= 180.0f) ? dr.w : (dr.dbl ? 120.0f : 78.0f)) * 0.5f;
            if (std::hypot(dr.x - pos.X, dr.y - pos.Y) > traceRad + hw + 16.0f) continue;
            const float rad = static_cast<float>(dr.yaw) * (6.28318530717958647692f / 65536.0f);
            const float ux = std::cos(rad) * hw;
            const float uy = std::sin(rad) * hw;
            closedDoors.push_back({dr.x - ux, dr.y - uy, dr.x + ux, dr.y + uy});
        }
        if (!closedDoors.empty()) {
            for (int i = 0; i < kRays; ++i) {
                const float ang = static_cast<float>(i) * (6.28318530717958647692f / static_cast<float>(kRays));
                const float dx = std::cos(ang), dy = std::sin(ang);
                float bestD = static_cast<float>(poly[i]);
                for (const auto& seg : closedDoors) {
                    const float sx = seg.bx - seg.ax, sy = seg.by - seg.ay;
                    const float denom = dx * sy - dy * sx;
                    if (std::fabs(denom) < 1e-5f) continue;
                    const float qpx = seg.ax - pos.X, qpy = seg.ay - pos.Y;
                    const float t = (qpx * sy - qpy * sx) / denom;
                    const float u = (qpx * dy - qpy * dx) / denom;
                    if (t > 0.1f && t < bestD && u >= -0.05f && u <= 1.05f) {
                        bestD = t;
                    }
                }
                poly[i] = static_cast<int32_t>(std::lround(bestD));
            }
        }
    }
    return poly;
}

static std::vector<int32_t> ComputePepperCloudOcclusionPoly(ULevel* level, AActor* ignoreActor,
                                                            FVector& inOutCenter, const FVector* fromOrigin,
                                                            float cloudRad) {
    // CSBallBase::Hit::Timer() checks VSize(Pawn.ViewPoint - Location) <= CloudRadius and blocks ONLY on
    // LevelInfo (BSP) and DoorModel (closed door). Using bspOnly=true + ignoreDoors=true computes exact BSP
    // walls while letting the Web Player dynamically clip closed doors & spill pepper cloud when a door opens!
    FVector center = inOutCenter;
    if (fromOrigin && g_fnSingleLineCheck && IsValidPtr(level)) {
        const float dx = center.X - fromOrigin->X;
        const float dy = center.Y - fromOrigin->Y;
        const float dz = center.Z - fromOrigin->Z;
        const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len >= 8.0f) {
            const float ux = dx / len, uy = dy / len, uz = dz / len;
            // If impact lies flush on a wall/door surface, nudge 3.5 UU back toward shooter so neither BSP
            // raycasts nor liveGasDoors segment checks collapse on the impact plane.
            const FVector fwdProbe{center.X + ux * 4.0f, center.Y + uy * 4.0f, center.Z + uz * 4.0f};
            const FVector backPt{center.X - ux * 3.5f, center.Y - uy * 3.5f, center.Z - uz * 3.5f};
            const FVector zeroExt{0.0f, 0.0f, 0.0f};
            FCheckResult fh{}, bh{};
            fh.Time = 1.0f; bh.Time = 1.0f;
            const bool nearSurface = (g_fnSingleLineCheck(level, &fh, ignoreActor, &fwdProbe, &center, kTraceFlagsStaticWorld, zeroExt) == 0);
            if (nearSurface) {
                const bool backClear = (g_fnSingleLineCheck(level, &bh, ignoreActor, &backPt, &center, kTraceFlagsBspOnly, zeroExt) != 0);
                if (backClear) center = backPt;
            }
        }
    }

    auto scorePoly = [](const std::vector<int32_t>& p) -> int32_t {
        int32_t mx = 0;
        for (int32_t v : p) if (v > mx) mx = v;
        return mx;
    };

    std::vector<int32_t> best = ComputeBlastOcclusionPoly(level, ignoreActor, center, cloudRad, 6.0f, 6.0f, true, true);
    int32_t bestMax = scorePoly(best);
    if (bestMax < static_cast<int32_t>(std::min(12.0f, cloudRad * 0.45f)) && g_fnSingleLineCheck && IsValidPtr(level)) {
        // Fast 8-ray cardinal pre-score across 5 nudge probes (40 traces total instead of 360!), then 1 full 72-ray pass.
        const FVector probes[5] = {
            {center.X + 4.0f, center.Y, center.Z},
            {center.X - 4.0f, center.Y, center.Z},
            {center.X, center.Y + 4.0f, center.Z},
            {center.X, center.Y - 4.0f, center.Z},
            {center.X, center.Y, center.Z + 8.0f}
        };
        const FVector zeroExt{0.0f, 0.0f, 0.0f};
        int bestProbeIdx = -1;
        float bestProbeMax = static_cast<float>(bestMax);
        for (int pi = 0; pi < 5; ++pi) {
            const FVector ps{probes[pi].X, probes[pi].Y, probes[pi].Z + 6.0f};
            float pMax = 0.0f;
            for (int r = 0; r < 8; ++r) {
                const float ang = static_cast<float>(r) * (6.28318530717958647692f / 8.0f);
                const FVector pe{ps.X + std::cos(ang) * cloudRad, ps.Y + std::sin(ang) * cloudRad, ps.Z};
                FCheckResult h{};
                h.Time = 1.0f;
                const int32_t clr = g_fnSingleLineCheck(level, &h, ignoreActor, &pe, &ps, kTraceFlagsBspOnly, zeroExt);
                const float d = (clr == 0 && h.Time >= 0.0f && h.Time < 1.0f) ? (h.Time * cloudRad) : cloudRad;
                if (d > pMax) pMax = d;
            }
            if (pMax > bestProbeMax + 1.0f) {
                bestProbeMax = pMax;
                bestProbeIdx = pi;
            }
        }
        if (bestProbeIdx >= 0) {
            auto cand = ComputeBlastOcclusionPoly(level, ignoreActor, probes[bestProbeIdx], cloudRad, 6.0f, 6.0f, true, true);
            if (scorePoly(cand) > bestMax) {
                best = std::move(cand);
                center = probes[bestProbeIdx];
            }
        }
    }
    inOutCenter = center;
    return best;
}

static bool QueryPointRegion(ULevel* level, AActor* levelInfo, const FVector& pt, FPointRegion& out) {
    out = {};
    out.iLeaf = -1;
    if (!g_fnPointRegion || !IsValidPtr(level) || !IsValidPtr(levelInfo)) return false;
    void* model = ReadPtr(level, kOff_ULevel_Model);
    if (!IsValidPtr(model)) return false;
    g_fnPointRegion(model, &out, levelInfo, pt);
    return true;
}

static inline bool ReadActorRegion(AActor* a, const ClassOffsets& co, int32_t& outLeaf, uint8_t& outZone) noexcept {
    if (!IsValidPtr(a) || co.offRegion < 0) return false;
    outLeaf = ReadInt32(a, co.offRegion + 4);
    outZone = ReadByte(a, co.offRegion + 8);
    return true;
}

// Engine-faithful RWOSupport.u::Reaction_DamageRadius::DealDamage() blast polygon!
// - Vanilla / TSS / FR&BFHLR / SEF_FR / SAS Mod:
//     VisibleCollidingActors + FastTrace(0x0286) -> solid walls AND closed doors (DoorModel.bWorldGeometry=true) block blasts!
// - SEF-FRTE / FRTE2 (g_rwoUsesSameZone == true):
//     RadiusActors + (Current.Region.ZoneNumber == DamageSource.Region.ZoneNumber || FastTrace(0x0286)) ->
//     * Closed doors separating DIFFERENT BSP Zones (ZonePortal) strictly block the blast — INCLUDING frame-0
//       OnTriggeredByDoor instant detonations (e.g. BoobyTrap_Door_Frag), where DoorModel is still at 0 deg closed
//       when Reaction_DamageRadius::DealDamage() executes synchronously!
//     * Already-open doors let FastTrace(0x0286) pass naturally into the adjacent room until hitting far walls/obstacles!
//     * Same-Zone furniture or doorways without a ZonePortal are bypassed via the engine's SameZone rule!
// - Embedded-in-solid-BSP props (e.g. Hosp_OxygenTank placed below BSP floor with Region={iLeaf=-1, ZoneNumber=0}):
//     In BOTH Vanilla/TSS and SEF-FRTE, FastTrace from unlifted Location.Z hits solid BSP immediately and SameZone fails
//     (0 != roomZone), so the real engine deals 0 damage to Pawns. Guard against ResolveBlastZEndpoints lifting safeStartZ
//     out of solid BSP and fabricating a phantom room-wide blast; emit 72 zeros so web player draws a zero-area origin flash.
static std::vector<int32_t> ComputeRwoBlastOcclusionPoly(ULevel* level, AActor* originActor,
                                                         const FVector& pos, float maxRad,
                                                         float startZOff, float endZOff,
                                                         bool forceSameZone = false,
                                                         float* outEffZ = nullptr, bool* outHasEffZ = nullptr,
                                                         uint8_t cachedOriginZone = 0,
                                                         int32_t cachedOriginLeaf = -2) {
    std::vector<int32_t> poly;
    if (outHasEffZ) *outHasEffZ = false;
    if (!g_fnSingleLineCheck || !IsValidPtr(level) || maxRad < 20.0f) return poly;
    constexpr int kRays = 72;
    poly.resize(kRays);
    const FVector zeroExt{0.0f, 0.0f, 0.0f};

    AActor* levelInfo = nullptr;
    if (g_sess.actorsArrayOff >= 0) {
        ActorArrayView av = DiscoverLevelActors(level, g_sess.actorsArrayOff);
        if (av.data && av.count > 0 && IsValidPtr(av.data[0])) levelInfo = av.data[0];
    }

    // Exact engine Z endpoints: start at exact DamageSource/Grenade Location.Z, end at roomFloorZ + 66.0 (standing Pawn.Location.Z)
    float safeStartZ = pos.Z + startZOff;
    float safeEndZ = pos.Z + endZOff;
    float resolvedFloorZ = pos.Z - 6.0f;
    bool hasResolvedFloor = false;
    float traceRad = maxRad;
    float ceilZ = std::max(safeStartZ, safeEndZ) + 24.0f;
    ResolveBlastZEndpoints(level, originActor, pos, startZOff, endZOff, kTraceFlagsVisibleWorld, true,
                           safeStartZ, safeEndZ, maxRad, &resolvedFloorZ, &hasResolvedFloor, &traceRad, &ceilZ);
    if (hasResolvedFloor && (pos.Z - resolvedFloorZ) > 95.0f) {
        if (outEffZ) *outEffZ = safeEndZ;
        if (outHasEffZ) *outHasEffZ = true;
    }

    // Resolve DamageSource/Grenade Region (iLeaf + ZoneNumber) UNCONDITIONALLY (both Vanilla/TSS & SEF-FRTE)
    // using the exact unlifted Actor.Region / cached pre-destroy Region / PointRegion(rawPos) so solid-BSP burial
    // (iLeaf < 0, ZoneNumber == 0) is NEVER masked by ResolveBlastZEndpoints lifting safeStartZ into open air!
    int32_t originLeaf = -2;
    uint8_t originZone = 0;
    const bool useSameZone = (forceSameZone || g_rwoUsesSameZone) && g_fnPointRegion && IsValidPtr(levelInfo);
    {
        bool liveHasRegion = false;
        int32_t liveLeaf = -2;
        uint8_t liveZn = 0;
        if (IsValidPtr(originActor) && g_fnGetClass) {
            UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(originActor));
            if (IsValidPtr(ocls)) {
                liveHasRegion = ReadActorRegion(originActor, GetClassOffsets(ocls), liveLeaf, liveZn);
            }
        }
        if (liveHasRegion && liveLeaf >= 0) {
            originLeaf = liveLeaf;
            originZone = liveZn;
        } else if (cachedOriginZone > 0) {
            // Post-Reaction_Destroy door-mounted FragTrap fallback: cached pre-detonation open zone wins over destroyed Region!
            originZone = cachedOriginZone;
            originLeaf = (cachedOriginLeaf >= 0) ? cachedOriginLeaf : 0;
        } else if (liveHasRegion) {
            // Live actor genuinely sits in solid BSP (iLeaf == -1, ZoneNumber == 0)
            originLeaf = liveLeaf;
            originZone = 0;
        } else if (cachedOriginLeaf != -2) {
            // Destroyed prop with cached pre-destroy iLeaf (preserves iLeaf == -1 on X6..X11 after Reaction_Destroy!)
            originLeaf = cachedOriginLeaf;
            originZone = (cachedOriginLeaf >= 0) ? cachedOriginZone : 0u;
        } else if (g_fnPointRegion && IsValidPtr(levelInfo)) {
            FPointRegion rawPr{};
            if (QueryPointRegion(level, levelInfo, pos, rawPr)) {
                originLeaf = rawPr.iLeaf;
                originZone = (rawPr.iLeaf >= 0 && rawPr.ZoneNumber > 0) ? rawPr.ZoneNumber : 0u;
            }
        }
        // Only indoor thrown Flashbang/Ninebang grenades (forceSameZone == true) may fall back to lifted safeStartZ
        if (forceSameZone && originZone == 0 && safeStartZ > pos.Z + 0.05f && g_fnPointRegion && IsValidPtr(levelInfo)) {
            FPointRegion liftPr{};
            if (QueryPointRegion(level, levelInfo, {pos.X, pos.Y, safeStartZ}, liftPr) &&
                liftPr.iLeaf >= 0 && liftPr.ZoneNumber > 0) {
                originLeaf = liftPr.iLeaf;
                originZone = liftPr.ZoneNumber;
            }
        }
    }

    // Lift barrier guard for RWO props/traps (!forceSameZone):
    // Refuse to lift safeStartZ across a solid BSP floor or blocking StaticMesh grate between raw pos.Z and lifted safeStartZ!
    bool liftBlocked = false;
    if (!forceSameZone && safeStartZ > pos.Z + 0.05f) {
        const FVector liftedStart{pos.X, pos.Y, safeStartZ};
        FCheckResult hUp{}, hDn{};
        hUp.Time = 1.0f; hDn.Time = 1.0f;
        const int32_t clrUp = g_fnSingleLineCheck(level, &hUp, originActor, &liftedStart, &pos, kTraceFlagsFastTrace, zeroExt);
        const int32_t clrDn = g_fnSingleLineCheck(level, &hDn, originActor, &pos, &liftedStart, kTraceFlagsFastTrace, zeroExt);
        if (clrUp == 0 || clrDn == 0) {
            liftBlocked = true;
            safeStartZ = pos.Z;
            traceRad = maxRad;
            const float dz = safeStartZ - safeEndZ;
            if (std::fabs(dz) > 24.0f) {
                traceRad = std::sqrt(std::max(0.0f, maxRad * maxRad - dz * dz));
            }
        }
    }

    // Solid-BSP burial short-circuit (!forceSameZone):
    // When DamageSource sits inside solid BSP (originLeaf < 0 && originZone == 0, e.g. Hosp_OxygenTank sunk below BSP floor),
    // verify whether raw FastTrace from unlifted `pos` can escape at all. If all 5 raw probes fail, the UE2 engine deals
    // strictly 0 damage to every Pawn in BOTH Vanilla/TSS and SEF-FRTE -> return 72 ZEROS (NEVER empty {}, which would fall
    // back to an unoccluded full circle in replay-player.js!).
    if (!forceSameZone && ((originLeaf < 0 && originZone == 0) || (!g_fnPointRegion && liftBlocked))) {
        const uint32_t probeFlags = g_fnPointRegion ? kTraceFlagsFastTrace : kTraceFlagsBspOnly;
        const FVector probeTargets[5] = {
            {pos.X,        pos.Y,        safeEndZ},
            {pos.X + 32.0f, pos.Y,       safeEndZ},
            {pos.X - 32.0f, pos.Y,       safeEndZ},
            {pos.X,        pos.Y + 32.0f, safeEndZ},
            {pos.X,        pos.Y - 32.0f, safeEndZ},
        };
        bool anyEscaped = false;
        for (int pi = 0; pi < 5; ++pi) {
            FCheckResult ph{};
            ph.Time = 1.0f;
            if (g_fnSingleLineCheck(level, &ph, originActor, &probeTargets[pi], &pos, probeFlags, zeroExt) != 0) {
                anyEscaped = true;
                break;
            }
        }
        if (!anyEscaped) {
            if (outHasEffZ) *outHasEffZ = false;
            std::fill(poly.begin(), poly.end(), 0);
            return poly;
        }
    }

    // True ceiling cap already populated by ResolveBlastZEndpoints above (outCeilCap)

    auto pointInOriginZone = [&](float wx, float wy, float wz) -> bool {
        if (!useSameZone || originZone == 0) return false;
        FPointRegion pr{};
        return QueryPointRegion(level, levelInfo, {wx, wy, wz}, pr) && pr.iLeaf >= 0 && pr.ZoneNumber == originZone;
    };

    const FVector start{pos.X, pos.Y, safeStartZ};
    for (int i = 0; i < kRays; ++i) {
        const float ang = static_cast<float>(i) * (6.28318530717958647692f / static_cast<float>(kRays));
        const float dirX = std::cos(ang), dirY = std::sin(ang);
        const FVector finalEnd{start.X + dirX * traceRad, start.Y + dirY * traceRad, safeEndZ};

        // 1. Exact Engine.dll VisibleCollidingActors (0x0086, nearest hit across BOTH BSP and StaticMeshes/Movers)
        //    followed by 3D floor-plane LOS + low-cover/raised-step recovery!
        float fastDist = traceRad;
        {
            FCheckResult hit{};
            hit.Time = 1.0f;
            const int32_t clear = g_fnSingleLineCheck(level, &hit, originActor, &finalEnd, &start, kTraceFlagsVisibleWorld, zeroExt);
            if (clear == 0 && hit.Time < 1.0f) {
                fastDist = std::min(traceRad, std::max(0.0f, hit.Time * traceRad));
            }
        }
        fastDist = RefineFloorPlaneBlastRay(level, originActor, start, dirX, dirY, safeEndZ,
                                            fastDist, traceRad, maxRad, resolvedFloorZ, ceilZ, !forceSameZone, true);

        float dist = fastDist;

        // 2. SEF-FRTE SameZone bypass: beyond fastDist, targets are still hit IFF PointRegion(P).ZoneNumber == originZone!
        //    Closed doors on a ZonePortal (different Zone behind door) immediately fail ZoneNumber == originZone and STOP!
        if (useSameZone && originZone > 0 && fastDist < traceRad - 4.0f) {
            constexpr float kStep = 12.0f;
            float lastGood = fastDist;
            float d = fastDist + 10.0f;
            int solidRun = 0;
            while (d <= traceRad) {
                FPointRegion pr{};
                if (!QueryPointRegion(level, levelInfo, {start.X + dirX * d, start.Y + dirY * d, safeEndZ}, pr)) break;
                if (pr.iLeaf >= 0 && pr.ZoneNumber == originZone) {
                    lastGood = d;
                    solidRun = 0;
                } else if (pr.iLeaf >= 0 && pr.ZoneNumber != originZone) {
                    // Entered a different BSP Zone behind an occluder (closed door on ZonePortal or room wall) -> STOP!
                    // Binary-refine boundary between lastGood and d
                    float lo = lastGood, hi = d;
                    for (int bi = 0; bi < 4; ++bi) {
                        const float mid = (lo + hi) * 0.5f;
                        if (pointInOriginZone(start.X + dirX * mid, start.Y + dirY * mid, safeEndZ)) lo = mid;
                        else hi = mid;
                    }
                    lastGood = lo;
                    break;
                } else {
                    // Inside solid BSP geometry (wall thickness): allow crossing thin interior divider ONLY if same zone
                    // resumes immediately on the other side, otherwise stop at wall face!
                    if (++solidRun >= 3) break;
                }
                if (d >= traceRad) break;
                d = std::min(traceRad, d + kStep);
            }
            if (lastGood > dist) dist = std::min(traceRad, lastGood);
        }

        poly[i] = static_cast<int32_t>(std::lround(dist));
    }

    // 3. Analytical closed-door guard (handles both edge grazing against closed doorframes AND
    //    door-embedded traps like BoobyTrap_Door_Frag whose AttachSocket=FragTrap sits only ±1.6 UU
    //    from the door centerline, embedded inside the ±2.0 UU closed DoorModel where FastTrace
    //    starts inside the mesh and exits backfaces without hitting):
    //    - In Vanilla/TSS/FR/SEF_FR (!useSameZone): EVERY closed door blocks blasts to its far side.
    //    - In SEF-FRTE (useSameZone): a closed door blocks blasts ONLY across a BSP Zone boundary
    //      (where the far side is NOT in originZone); doors with originZone on both sides stay passable.
    if (!g_sess.liveDoors.empty()) {
        auto probeDoorSideZone = [&](float cx, float cy, float cz, float snx, float sny) -> int32_t {
            static constexpr float kProbeDists[3] = {24.0f, 16.0f, 36.0f};
            for (float d : kProbeDists) {
                FPointRegion pr{};
                if (QueryPointRegion(level, levelInfo, {cx + snx * d, cy + sny * d, cz}, pr) &&
                    pr.iLeaf >= 0 && pr.ZoneNumber > 0) {
                    return static_cast<int32_t>(pr.ZoneNumber);
                }
            }
            return -1;
        };

        struct ClosedSeg {
            float ax, ay, bx, by;
            float nx, ny;
            bool posInOrigin;
            bool negInOrigin;
            int8_t embeddedBlockedSign; // 0 = not embedded, +1 = +n half-space blocked, -1 = -n half-space blocked
        };
        std::vector<ClosedSeg> closedDoors;
        const float doorZMin = std::min(pos.Z, safeEndZ) - 115.0f;
        const float doorZMax = std::max(pos.Z, safeEndZ) + 115.0f;
        for (const auto& dkv : g_sess.liveDoors) {
            const DoorSnapshot& dr = dkv.second;
            if (dr.open || dr.detached || !dr.interactive) continue;
            if (dr.actorPtr == originActor) continue;
            if (dr.z < doorZMin || dr.z > doorZMax) continue;
            const float hw = ((dr.w >= 40.0f && dr.w <= 180.0f) ? dr.w : (dr.dbl ? 120.0f : 78.0f)) * 0.5f;
            if (std::hypot(dr.x - pos.X, dr.y - pos.Y) > traceRad + hw + 16.0f) continue;
            const float rad = static_cast<float>(dr.yaw) * (6.28318530717958647692f / 65536.0f);
            const float tx = std::cos(rad), ty = std::sin(rad);
            const float nx = -ty, ny = tx;
            const float ux = tx * hw, uy = ty * hw;

            bool posIn = false, negIn = false;
            if (useSameZone && originZone > 0) {
                const int32_t posZ = probeDoorSideZone(dr.x, dr.y, dr.z, nx, ny);
                const int32_t negZ = probeDoorSideZone(dr.x, dr.y, dr.z, -nx, -ny);
                posIn = (posZ == static_cast<int32_t>(originZone));
                negIn = (negZ == static_cast<int32_t>(originZone));
                if (posIn && negIn) {
                    continue; // Same BSP Zone on both sides of this closed door -> SEF-FRTE SameZone bypass!
                }
            }

            // Detect blast origins embedded inside or flush against this closed door leaf
            // (e.g., BoobyTrap_Door_Frag at ±1.6 UU or BoobyTrap_Door_IED at ±3.0 UU).
            const float relX = pos.X - dr.x, relY = pos.Y - dr.y;
            const float along = relX * tx + relY * ty;
            const float perp = relX * nx + relY * ny;
            int8_t embBlock = 0;
            if (std::fabs(perp) <= 6.5f && std::fabs(along) <= hw + 1.0f) {
                if (useSameZone && originZone > 0) {
                    if (posIn && !negIn) embBlock = -1;
                    else if (!posIn && negIn) embBlock = +1;
                    else if (std::fabs(perp) >= 0.3f) embBlock = (perp > 0.0f) ? -1 : +1;
                } else if (std::fabs(perp) >= 0.3f) {
                    embBlock = (perp > 0.0f) ? -1 : +1;
                }
            }

            closedDoors.push_back({dr.x - ux, dr.y - uy, dr.x + ux, dr.y + uy, nx, ny, posIn, negIn, embBlock});
        }
        if (!closedDoors.empty()) {
            for (int i = 0; i < kRays; ++i) {
                const float ang = static_cast<float>(i) * (6.28318530717958647692f / static_cast<float>(kRays));
                const float dx = std::cos(ang), dy = std::sin(ang);
                float bestD = static_cast<float>(poly[i]);
                for (const auto& seg : closedDoors) {
                    const float dirDotN = dx * seg.nx + dy * seg.ny;
                    if (seg.embeddedBlockedSign != 0 && (dirDotN * static_cast<float>(seg.embeddedBlockedSign)) > 0.02f) {
                        bestD = std::min(bestD, 2.0f);
                        continue;
                    }
                    const float sx = seg.bx - seg.ax, sy = seg.by - seg.ay;
                    const float denom = dx * sy - dy * sx;
                    if (std::fabs(denom) < 1e-5f) continue;
                    const float qpx = seg.ax - pos.X, qpy = seg.ay - pos.Y;
                    const float t = (qpx * sy - qpy * sx) / denom;
                    const float u = (qpx * dy - qpy * dx) / denom;
                    if (t > 0.1f && t < bestD && u >= -0.05f && u <= 1.05f) {
                        if (useSameZone && originZone > 0) {
                            const bool destInOrigin = (dirDotN > 0.0f) ? seg.posInOrigin : seg.negInOrigin;
                            if (destInOrigin) {
                                continue; // Entering originZone side -> allowed by SEF-FRTE SameZone rule!
                            }
                        }
                        bestD = t;
                    }
                }
                poly[i] = static_cast<int32_t>(std::lround(bestD));
            }
        }
    }

    return poly;
}

static void CalibratedBlastZOffsets(const std::string& kind, float& outStartZ, float& outEndZ) noexcept {
    // Verified directly against SwatEquipment.u (Flashbang/Ninebang/CSGas/Sting/Frag) + Engine.dll (0x0086 / 0x0286):
    // - Standing SwatPawn.Location is at floor + 71 UU, while a landed grenade rests at floor + 5.5 UU (delta ≈ +65.5 UU).
    if (kind == "gas" || kind == "smoke") {
        // CSGasGrenadeProjectile uses RadiusActors + (SameZone || FastTrace) -> BSP walls & dynamic doors only.
        outStartZ = 64.0f;
        outEndZ = 66.0f;
        return;
    }
    if (kind == "flash" || kind == "ninebang") {
        // Indoor Flashbang/Ninebang uses bspOnly (RadiusActors + SameZone); outdoor uses VisibleCollidingActors to standing Pawn.Location.
        outStartZ = 6.0f;
        outEndZ = 66.0f;
        return;
    }
    // Stinger / Frag / RPG / SuicideVest / Traps: VisibleCollidingActors traces SingleLineCheck(Grenade.Location, Pawn.Location, 0x0086).
    outStartZ = 6.0f;
    outEndZ = 66.0f;
}

static void DisableLinkedZonesForTrap(const std::string& trapId, int32_t tMs) {
    if (trapId.empty() || !g_sess.arch) return;
    for (auto& zkv : g_sess.liveZones) {
        ZoneSnapshot& z = zkv.second;
        if (!z.isHazard || !z.active || z.linkedTrapId != trapId) continue;
        z.active = false;
        ReplayEvent zev{};
        zev.tMs = tMs;
        zev.type = "zone_disable";
        zev.targetId = z.id;
        zev.text = z.label;
        zev.x = z.x; zev.y = z.y; zev.z = z.z;
        g_sess.arch->events.push_back(std::move(zev));
    }
}

// Engine-verified door socket -> attachment mode classifier (SWATDoorAnimation.ukx / SWATTrapAnimation.ukx / SWATdoubleDoorAnimations.ukx):
// - Bone DoorHinge / DoorHingeL / DoorHingeR (rotates with door leaf): FragTrap, BoomTrap, C2ChargeLeft/Right, BoobyTrapLeft/Right, SignLeft/Right, BreachAimLeft/Right
// - Bone DoorParent (fixed on doorframe, never rotates): BoobyTrapTriggerLeft/Right, DoorParent, DoorWedge, PickLockVolume, OptiwandLEFT/RIGHT, open*/throwOpen*/OR*/OL*/BreachKnob*
static void ClassifyDoorSocketAttach(const std::string& boneName, bool isBoobyTrapDoor,
                                     std::string& outAttach, int32_t& outLeaf) {
    outLeaf = 0;
    if (boneName.empty()) {
        outAttach = isBoobyTrapDoor ? "leaf" : "frame";
        return;
    }
    if (ContainsAsciiI(boneName, "BoobyTrapTrigger") ||
        ContainsAsciiI(boneName, "DoorParent") ||
        ContainsAsciiI(boneName, "DoorWedge") ||
        ContainsAsciiI(boneName, "PickLock") ||
        ContainsAsciiI(boneName, "Optiwand") ||
        ContainsAsciiI(boneName, "BreachKnob") ||
        ContainsAsciiI(boneName, "throwOpen") ||
        ContainsAsciiI(boneName, "openLeft") ||
        ContainsAsciiI(boneName, "openRight") ||
        ContainsAsciiI(boneName, "TowardsClose") ||
        ContainsAsciiI(boneName, "AwayClose")) {
        outAttach = "frame";
        return;
    }
    if (ContainsAsciiI(boneName, "DoorHingeR") || ContainsAsciiI(boneName, "BreachAimRight")) {
        outAttach = "leaf";
        outLeaf = 1;
        return;
    }
    if (ContainsAsciiI(boneName, "FragTrap") ||
        ContainsAsciiI(boneName, "BoomTrap") ||
        ContainsAsciiI(boneName, "C2Charge") ||
        ContainsAsciiI(boneName, "BoobyTrapLeft") ||
        ContainsAsciiI(boneName, "BoobyTrapRight") ||
        ContainsAsciiI(boneName, "DoorHinge") ||
        ContainsAsciiI(boneName, "SignLeft") ||
        ContainsAsciiI(boneName, "SignRight") ||
        ContainsAsciiI(boneName, "BreachAim")) {
        outAttach = "leaf";
        outLeaf = 0;
        return;
    }
    outAttach = isBoobyTrapDoor ? "leaf" : "frame";
}

static void ResolveTrapAttachment(AActor* a, const ClassOffsets& co, TrapSnapshot& tr) {
    tr.attach = "world";
    tr.socket.clear();
    tr.leaf = 0;
    if (!IsValidPtr(a) || co.isBomb || co.isBoobyTrapWorld) return;

    AActor* baseActor = (co.offBase >= 0) ? static_cast<AActor*>(ReadPtr(a, co.offBase)) : nullptr;
    const std::string attBone = ReadFNameProp(a, co.offAttachmentBone);
    const std::string sockProp = ReadFNameProp(a, co.offTrapAttachSocket);

    if (IsValidPtr(baseActor)) {
        auto dpit = g_sess.doorByPtr.find(baseActor);
        if (dpit != g_sess.doorByPtr.end() && g_sess.arch && dpit->second < g_sess.arch->initialDoors.size()) {
            if (tr.doorId.empty()) {
                tr.doorId = g_sess.arch->initialDoors[dpit->second].id;
            }
            const std::string effBone = !attBone.empty() ? attBone : sockProp;
            tr.socket = effBone;
            ClassifyDoorSocketAttach(effBone, co.isBoobyTrapDoor, tr.attach, tr.leaf);
            return;
        }
        // Fallback when door hasn't registered yet during initial actor scan: check if Base itself is a live non-hidden SwatDoor!
        if (g_fnGetClass) {
            UClass* bcls = g_fnGetClass(reinterpret_cast<const UObject*>(baseActor));
            if (IsValidPtr(bcls)) {
                const auto& bco = GetClassOffsets(bcls);
                const bool baseHidden = (bco.offHidden >= 0 && bco.maskHidden && ReadBoolProp(baseActor, bco.offHidden, bco.maskHidden));
                if (bco.isDoor && !baseHidden) {
                    const std::string effBone = !attBone.empty() ? attBone : sockProp;
                    tr.socket = effBone;
                    ClassifyDoorSocketAttach(effBone, co.isBoobyTrapDoor, tr.attach, tr.leaf);
                    return;
                }
            }
        }
    }
    // Base is nullptr or a hidden dummy sky door (e.g. SP-Hotel Door_Claymore_A/B/C/D, SP-City_Hall NukeDoor):
    // AttachToBone failed or wasn't called -> stays fixed in world coordinates!
    tr.attach = "world";
}

static bool UpdateTrapLiveLocation(TrapSnapshot& tr) {
    if (!IsValidPtr(tr.actorPtr) || !g_fnGetClass) return false;
    UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(tr.actorPtr));
    if (!IsValidPtr(tcls)) return false;
    const auto& tco = GetClassOffsets(tcls);
    if (!IsActorLive(tr.actorPtr, tco) || tco.offLoc < 0) return false;
    const FVector loc = ReadVec(tr.actorPtr, tco.offLoc);
    if (!std::isfinite(loc.X) || !std::isfinite(loc.Y) || !std::isfinite(loc.Z)) return false;
    tr.x = loc.X;
    tr.y = loc.Y;
    tr.z = loc.Z;
    int32_t leaf = -2;
    uint8_t zn = 0u;
    if (ReadActorRegion(tr.actorPtr, tco, leaf, zn)) {
        if (leaf >= 0 || tr.regionLeaf == -2) tr.regionLeaf = leaf;
        if (leaf >= 0 && zn > 0) tr.regionZone = zn;
    }
    return true;
}

// Engine-verified BoobyTrap blast vs Toolkit-disarm classifier!
// Why needed: SwatGame.BoobyTrap::ReactToTriggered() sets Door.bBoobyTrapTripped=true then IMMEDIATELY calls
// Deactivate() -> BoobyTrapDoor.SetBoobyTrap(None) which WIPES bBoobyTrapTripped back to false in the SAME tick!
// Meanwhile SwatDesignerClasses.u proves:
//   - Toolkit disarm (Handler_Used) runs Reaction_ChangeStaticMesh (trap stays ALIVE & visible, Reaction_DamageRadius NEVER runs).
//   - Trigger / gunshot / chain-blast (Handler_Triggered / Handler_Damaged) runs Reaction_DamageRadius + Reaction_Destroy!
// Verified in RWOSupport.u :: Reaction_DamageRadius::DealDamageTo():
// DropOffMode: 0=DropOff_None (constant damage across VisibleCollidingActors cylinder -> Radius + 24 UU Pawn radius),
//              1=DropOff_Linear / 2=DropOff_Exponential (Damage <= 0 when Distance >= Radius -> exact Radius!).
static inline float EffectiveRwoBlastRadius(float rawRad, uint8_t dropOffMode) noexcept {
    return (dropOffMode == 0u) ? (rawRad + 24.0f) : rawRad;
}

static uint8_t ReadRwoDropOffFromReactions(const std::vector<UObject*>& reactionPtrs) {
    if (!g_fnGetClass) return 1u;
    for (UObject* r : reactionPtrs) {
        if (!IsValidPtr(r)) continue;
        UClass* rcls = g_fnGetClass(r);
        if (!IsValidPtr(rcls)) continue;
        const auto& rco = GetClassOffsets(rcls);
        if (rco.isReactionDmgRad && rco.offReactionDropOff >= 0) {
            return ReadByte(r, rco.offReactionDropOff);
        }
    }
    return 1u;
}

static std::string ResolveDisarmerActorId(const TrapSnapshot& tr, const char* qKind, int32_t tMs) {
    if (!qKind) return {};
    for (const auto& ukv : g_sess.unitLast) {
        const auto& uls = ukv.second;
        if (uls.qualifyActive && uls.qualifyKind == qKind) {
            if ((!tr.id.empty() && uls.qualifyTargetId == tr.id) ||
                (!tr.doorId.empty() && uls.qualifyDoorId == tr.doorId) ||
                (std::hypot(uls.x - tr.x, uls.y - tr.y) <= 160.0f && std::fabs(uls.z - tr.z) <= 120.0f)) {
                return ukv.first;
            }
        }
    }
    if (g_sess.arch) {
        const auto& evs = g_sess.arch->events;
        for (auto rit = evs.rbegin(); rit != evs.rend(); ++rit) {
            if (tMs - rit->tMs > 1500) break;
            if (rit->type == "action_end" && rit->gadget == qKind && rit->text != "interrupted") {
                if ((!tr.id.empty() && rit->targetId == tr.id) ||
                    (!tr.doorId.empty() && rit->doorId == tr.doorId) ||
                    (std::hypot(rit->x - tr.x, rit->y - tr.y) <= 160.0f && std::fabs(rit->z - tr.z) <= 120.0f)) {
                    return rit->actorId;
                }
            }
        }
    }
    return {};
}

static bool DidTrapExplodeNow(const TrapSnapshot& tr, bool doorTrippedProp, bool doorJustOpened,
                              bool doorJustC2Breached, int32_t tMs, float& outRad,
                              std::string& outInstigator, std::string& outDisarmer,
                              uint8_t* outDropOff = nullptr) {
    outRad = tr.radius;
    outInstigator.clear();
    outDisarmer.clear();
    if (outDropOff) *outDropOff = ReadRwoDropOffFromReactions(tr.reactionPtrs);
    if (tr.isBomb) {
        outDisarmer = ResolveDisarmerActorId(tr, "bomb_defuse", tMs);
        return false;
    }
    if (tr.disarmed) return false;
    if (doorJustC2Breached && tr.c2Disables) return false;

    // 1. Check whether a player/officer actively disarmed this trap with a Toolkit
    outDisarmer = ResolveDisarmerActorId(tr, "trap_disarm", tMs);
    if (!outDisarmer.empty()) return false;

    // 2. Inspect live trap actor destruction (Reaction_Destroy) + Reaction_DamageRadius execution
    bool trapAlive = false;
    bool trapHiddenNow = false;
    if (IsValidPtr(tr.actorPtr) && IsReadableRange(tr.actorPtr, 0x28) && g_fnGetClass) {
        UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(tr.actorPtr));
        const int32_t tNameIdx = ReadInt32(tr.actorPtr, 0x20);
        if (IsValidPtr(tcls) &&
            SameUe2ObjIdentity(tr.actorPtr, tcls, tNameIdx, tr.actorPtr, tr.actorClass, tr.actorNameIdx)) {
            const auto& tco = GetClassOffsets(tcls);
            trapAlive = IsActorLive(tr.actorPtr, tco);
            if (trapAlive && !tr.initialHidden && tco.offHidden >= 0 && tco.maskHidden) {
                trapHiddenNow = ReadBoolProp(tr.actorPtr, tco.offHidden, tco.maskHidden);
            }
        }
    }
    const bool selfDestroyed = (!trapAlive || trapHiddenNow);

    bool reactionFired = false;
    for (UObject* r : tr.reactionPtrs) {
        if (!IsValidPtr(r) || !IsReadableRange(r, 0x28) || !g_fnGetClass) continue;
        UClass* rcls = g_fnGetClass(r);
        if (!IsValidPtr(rcls)) continue;
        const auto& rco = GetClassOffsets(rcls);
        if (!rco.isReactionDmgRad) continue;
        const float lex = (rco.offReactionLastExec >= 0) ? ReadFloat(r, rco.offReactionLastExec) : 0.0f;
        const int32_t dcnt = (rco.offReactionDeltCount >= 0) ? ReadInt32(r, rco.offReactionDeltCount) : 0;
        if (lex > 0.01f || dcnt > 0) {
            AActor* src = (rco.offReactionSource >= 0) ? static_cast<AActor*>(ReadPtr(r, rco.offReactionSource)) : nullptr;
            const bool exactSrc = (IsValidPtr(src) && src == tr.actorPtr);
            const bool recentLex = (g_sess.lastLevelTimeSec <= 0.01f) || (lex > 0.01f && std::fabs(g_sess.lastLevelTimeSec - lex) <= 1.5f);
            // Strict per-instance ownership (shared class-default Reaction_DamageRadius requires recency <= 1.5s!)
            if (exactSrc || (selfDestroyed && recentLex)) {
                reactionFired = true;
                if (rco.offReactionRadius >= 0) {
                    const float rr = ReadFloat(r, rco.offReactionRadius);
                    if (rr >= 20.0f && rr <= 3000.0f) outRad = rr;
                }
                if (outDropOff && rco.offReactionDropOff >= 0) {
                    *outDropOff = ReadByte(r, rco.offReactionDropOff);
                }
                if (rco.offReactionInstigator >= 0) {
                    AActor* inst = static_cast<AActor*>(ReadPtr(r, rco.offReactionInstigator));
                    outInstigator = LookupActorUnitId(inst);
                }
                break;
            }
        }
    }

    if (doorTrippedProp || reactionFired || selfDestroyed) return true;
    if (tr.kind == "alarm" && doorJustOpened) return true;
    return false;
}

static bool IsSwatUnitById(const std::string& uid);

static void PollLiveDoorsFast(int32_t tMs) {
    if (!g_sess.arch || !g_sess.clockAnchored || !g_sess.initialSnapshotDone) return;
    for (auto& kv : g_sess.liveDoors) {
        DoorSnapshot& prev = kv.second;
        // Only skip once the door panel has been completely blown off its doorframe (FR/FRTE C2 RemoveDoorFromFrame).
        // Breached doors still on hinges (FR/FRTE shotgun/ram/C2 breach) remain interactive and keep tracking open/close!
        if (prev.detached) continue;
        if (!IsValidPtr(prev.actorPtr) || !g_fnGetClass) continue;
        UClass* dcls = g_fnGetClass(reinterpret_cast<const UObject*>(prev.actorPtr));
        if (!IsValidPtr(dcls)) continue;
        const auto& dco = GetClassOffsets(dcls);
        if (!IsActorLive(prev.actorPtr, dco)) continue;

        UObject* dobj = reinterpret_cast<UObject*>(prev.actorPtr);

        // Pure-memory DoorModel visibility + StaticMesh + yaw delta (zero UFunction calls, zero heap allocs!):
        // FR/FRTE RemoveDoorFromFrame calls DoorModel.SetStaticMesh(None) rather than setting bHidden=true!
        int32_t attachedModels = 0;
        int32_t leafYaw0 = 0, leafYaw1 = 0;
        float maxYawDelta = 0.0f;
        float signedYawDelta = 0.0f;
        auto sampleModelYaw = [&](int32_t off) {
            if (off < 0) return;
            AActor* m = static_cast<AActor*>(ReadPtr(prev.actorPtr, off));
            if (!IsActorVisibleLive(m)) return;
            const auto& mco = GetClassOffsets(g_fnGetClass(reinterpret_cast<const UObject*>(m)));
            if (prev.hadStaticMesh && mco.offStaticMesh >= 0) {
                void* sm = ReadPtr(m, mco.offStaticMesh);
                if (!IsValidPtr(sm)) return; // Door leaf detached via RemoveDoorFromFrame -> SetStaticMesh(None)!
            }
            const FRotator mr = ReadRot(m, mco.offRot);
            const int32_t myaw = mr.Yaw & 65535;
            if (attachedModels == 0) leafYaw0 = myaw;
            else if (attachedModels == 1) leafYaw1 = myaw;
            ++attachedModels;
            const float delta = MinDoorModelYawDeltaDeg(myaw, prev.yaw);
            if (std::fabs(delta) > maxYawDelta) {
                maxYawDelta = std::fabs(delta);
                signedYawDelta = delta;
            }
        };
        if (dco.offDoorModel >= 0) sampleModelYaw(dco.offDoorModel);
        if (dco.offLeftModel >= 0) sampleModelYaw(dco.offLeftModel);
        if (dco.offRightModel >= 0) sampleModelYaw(dco.offRightModel);

        const bool curDetached = prev.hadVisibleModel && (attachedModels == 0);

        // Pure-memory idle fast-exit: skips 5 CallBoolUFunc VM calls/door/tick (~5,600 VM calls/sec saved!)
        // on strictly stationary doors with zero pending breaches, zero C2, zero booby traps, and zero field changes.
        const bool canFastFingerprint =
            !curDetached && !prev.trapped && !prev.trapPtr && !prev.hasC2 &&
            dco.offDoorCurPos >= 0 && dco.offDoorPendPos >= 0 && dco.offDoorDesPos >= 0 &&
            dco.offDoorIsBroken >= 0 && dco.maskDoorIsBroken != 0 &&
            dco.offDoorIsLocked >= 0 && dco.maskDoorIsLocked != 0 &&
            dco.offDeployedWedge >= 0;
        if (canFastFingerprint && prev.pollCached &&
            g_sess.pendingDoorBreach.find(prev.actorPtr) == g_sess.pendingDoorBreach.end()) {
            const uint8_t rCur  = ReadByte(prev.actorPtr, dco.offDoorCurPos);
            const uint8_t rPend = ReadByte(prev.actorPtr, dco.offDoorPendPos);
            const uint8_t rDes  = ReadByte(prev.actorPtr, dco.offDoorDesPos);
            const uint8_t rMr   = (dco.offDoorMoveReason >= 0) ? ReadByte(prev.actorPtr, dco.offDoorMoveReason) : 0u;
            const float   rRam  = (dco.offDoorRamDamage >= 0) ? ReadFloat(prev.actorPtr, dco.offDoorRamDamage) : 0.0f;
            const bool    rBrk  = ReadBoolProp(prev.actorPtr, dco.offDoorIsBroken, dco.maskDoorIsBroken);
            const bool    rLck  = ReadBoolProp(prev.actorPtr, dco.offDoorIsLocked, dco.maskDoorIsLocked);
            const bool    rTrp  = (dco.offDoorIsBoobyTrapped >= 0 && dco.maskDoorIsBoobyTrapped)
                                    ? ReadBoolProp(prev.actorPtr, dco.offDoorIsBoobyTrapped, dco.maskDoorIsBoobyTrapped) : false;
            const bool    rTrip = (dco.offDoorBoobyTripped >= 0 && dco.maskDoorBoobyTripped)
                                    ? ReadBoolProp(prev.actorPtr, dco.offDoorBoobyTripped, dco.maskDoorBoobyTripped) : false;
            AActor*       rWdgP = static_cast<AActor*>(ReadPtr(prev.actorPtr, dco.offDeployedWedge));
            const bool    rWdg  = IsActorVisibleLive(rWdgP);
            void*         rC2L  = (dco.offDeployedC2L >= 0) ? ReadPtr(prev.actorPtr, dco.offDeployedC2L) : nullptr;
            void*         rC2R  = (dco.offDeployedC2R >= 0) ? ReadPtr(prev.actorPtr, dco.offDeployedC2R) : nullptr;
            const bool    rC2Vis = (IsValidPtr(rC2L) && IsActorVisibleLive(static_cast<AActor*>(rC2L))) ||
                                   (IsValidPtr(rC2R) && IsActorVisibleLive(static_cast<AActor*>(rC2R)));
            const bool ramEqual = (std::isfinite(rRam) && std::fabs(rRam - prev.prevRawRamDmg) < 0.05f) ||
                                  (!std::isfinite(rRam) && prev.prevRawRamDmg < 0.0f);
            if (rCur == rDes && rCur == rPend &&
                rCur == prev.prevRawCurPos && rPend == prev.prevRawPendPos && rDes == prev.prevRawDesPos &&
                rMr == prev.prevRawMoveReason && ramEqual &&
                rBrk == prev.prevRawBroken && rLck == prev.prevRawLocked &&
                rTrp == prev.prevRawTrapped && rTrip == prev.prevRawTripped &&
                rWdg == prev.wedged && !rC2Vis &&
                rWdgP == prev.prevRawWedgePtr && rC2L == prev.prevRawC2LPtr && rC2R == prev.prevRawC2RPtr &&
                leafYaw0 == prev.prevLeafYaw0 && leafYaw1 == prev.prevLeafYaw1) {
                continue;
            }
        }

        bool curBroken = prev.broken;
        if (!curBroken) {
            if (dco.offDoorIsBroken >= 0 && dco.maskDoorIsBroken) {
                curBroken = ReadBoolProp(prev.actorPtr, dco.offDoorIsBroken, dco.maskDoorIsBroken);
            } else {
                CallBoolUFunc(dobj, dco.fnIsBroken, curBroken);
            }
        }
        if (curDetached) curBroken = true;

        bool curOpen = prev.open;
        int32_t curOpenDir = prev.openDir;
        uint8_t curDoorPos = prev.doorPos;
        float curOpenAngleDeg = prev.openAngleDeg;
        uint8_t curMoveReason = prev.moveReason;
        float curRamDamage = prev.ramDamage;
        bool curLocked = prev.locked;
        bool curWedged = prev.wedged;
        bool curHasC2 = prev.hasC2;
        bool curTrapped = prev.trapped;
        bool curTrapTripped = prev.trapTripped;

        if (dco.offDoorMoveReason >= 0) {
            const uint8_t mr = ReadByte(prev.actorPtr, dco.offDoorMoveReason);
            if (mr <= 2) curMoveReason = mr;
        }
        bool ramDamagedNow = false;
        if (dco.offDoorRamDamage >= 0) {
            const float rd = ReadFloat(prev.actorPtr, dco.offDoorRamDamage);
            if (std::isfinite(rd) && rd >= 0.0f && rd < 1000.0f) {
                if (rd > prev.ramDamage + 0.1f) {
                    ramDamagedNow = true;
                    prev.lastRamDamageMs = tMs;
                }
                curRamDamage = rd;
            }
        }
        ActiveSession::PendingDoorBreach pendingBreach{};
        bool hasPendingBreach = false;
        {
            auto pbit = g_sess.pendingDoorBreach.find(prev.actorPtr);
            if (pbit != g_sess.pendingDoorBreach.end()) {
                if (tMs - pbit->second.tMs >= -100 && tMs - pbit->second.tMs <= 600) {
                    pendingBreach = pbit->second;
                    hasPendingBreach = true;
                } else if (tMs - pbit->second.tMs > 600) {
                    g_sess.pendingDoorBreach.erase(pbit);
                }
            }
        }

        auto isDoorTrapPtrLive = [&](const DoorSnapshot& ds, const ClassOffsets** outTco = nullptr) -> bool {
            if (!IsValidPtr(ds.trapPtr) || !g_fnGetClass || !IsReadableRange(ds.trapPtr, 0x28)) return false;
            const int32_t tNameIdx = ReadInt32(ds.trapPtr, 0x20);
            if (ds.trapNameIdx >= 0 && tNameIdx >= 0 && tNameIdx != ds.trapNameIdx) return false;
            UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(ds.trapPtr));
            if (!IsValidPtr(tcls)) return false;
            const auto& tco = GetClassOffsets(tcls);
            if (!tco.isBoobyTrap || !IsActorLive(ds.trapPtr, tco)) return false;
            if (outTco) *outTco = &tco;
            return true;
        };

        if (prev.trapped || prev.trapPtr) {
            if (!prev.trapId.empty()) {
                auto ltitSync = g_sess.liveTraps.find(prev.trapId);
                if (ltitSync != g_sess.liveTraps.end() && !ltitSync->second.tripped && !ltitSync->second.disarmed) {
                    UpdateTrapLiveLocation(ltitSync->second);
                }
            }
            if (dco.offDoorBoobyTripped >= 0 && dco.maskDoorBoobyTripped) {
                curTrapTripped = ReadBoolProp(prev.actorPtr, dco.offDoorBoobyTripped, dco.maskDoorBoobyTripped);
            }
            if (dco.offDoorIsBoobyTrapped >= 0 && dco.maskDoorIsBoobyTrapped) {
                curTrapped = ReadBoolProp(prev.actorPtr, dco.offDoorIsBoobyTrapped, dco.maskDoorIsBoobyTrapped) && !curTrapTripped;
                if (curTrapped && IsValidPtr(prev.trapPtr) && !isDoorTrapPtrLive(prev)) {
                    curTrapped = false;
                }
            } else if (IsValidPtr(prev.trapPtr)) {
                const ClassOffsets* tcoPtr = nullptr;
                if (isDoorTrapPtrLive(prev, &tcoPtr) && tcoPtr) {
                    const bool act = (tcoPtr->offTrapActive >= 0 && tcoPtr->maskTrapActive
                        ? ReadBoolProp(prev.trapPtr, tcoPtr->offTrapActive, tcoPtr->maskTrapActive) : true);
                    curTrapped = act && !curTrapTripped;
                } else {
                    curTrapped = false;
                }
            }
        }

        // Pure-memory wedge check (runs even if door leaf detached: FRTE RemoveDoorFromFrame only hides BoobyTrap,
        // NOT DeployedWedge, and BeingBreached only calls DeployedWedge.OnRemoved() when !IsBroken()).
        if (dco.offDeployedWedge >= 0) {
            AActor* wedgePtr = static_cast<AActor*>(ReadPtr(prev.actorPtr, dco.offDeployedWedge));
            curWedged = IsActorVisibleLive(wedgePtr);
        } else if (dco.fnIsWedged) {
            bool tw = false;
            if (CallBoolUFunc(dobj, dco.fnIsWedged, tw)) curWedged = tw;
        }

        if (!curDetached) {
            curHasC2 = CaptureActiveC2Specs(prev.actorPtr, dco, prev);
        } else {
            curHasC2 = false;
        }

        // Distinguish C2 detonation from Toolkit disarming C2 BEFORE ResolveDoorPositionState so
        // C2 detonating on an already-broken wedged door (FRTE BeingBreached) resolves tick-0 swing cleanly!
        bool wasC2Disarmed = false;
        std::string c2DisarmerId;
        if (prev.hasC2 && !curHasC2) {
            auto dit = g_sess.lastC2DisarmMsByDoor.find(prev.id);
            if (dit != g_sess.lastC2DisarmMsByDoor.end() && (tMs - dit->second) >= -200 && (tMs - dit->second) <= 1200) {
                wasC2Disarmed = true;
                c2DisarmerId = g_sess.lastC2DisarmActorByDoor[prev.id];
            }
            if (!wasC2Disarmed) {
                for (const auto& ukv : g_sess.unitLast) {
                    const auto& uls = ukv.second;
                    if (uls.qualifyActive && uls.qualifyKind == "c2_disarm" &&
                        (uls.qualifyDoorId == prev.id ||
                         (std::hypot(uls.x - prev.x, uls.y - prev.y) <= 150.0f && std::fabs(uls.z - prev.z) <= 120.0f))) {
                        wasC2Disarmed = true;
                        c2DisarmerId = ukv.first;
                        break;
                    }
                }
            }
            if (!wasC2Disarmed) {
                const auto& evs = g_sess.arch->events;
                for (auto rit = evs.rbegin(); rit != evs.rend(); ++rit) {
                    if (tMs - rit->tMs > 1200) break;
                    if (rit->type == "action_end" && rit->gadget == "c2_disarm" && rit->text != "interrupted") {
                        if (rit->doorId == prev.id ||
                            (std::hypot(rit->x - prev.x, rit->y - prev.y) <= 160.0f && std::fabs(rit->z - prev.z) <= 120.0f)) {
                            wasC2Disarmed = true;
                            c2DisarmerId = rit->actorId;
                            break;
                        }
                    }
                }
            }
            if (!wasC2Disarmed && !prev.broken && !curBroken && curMoveReason != 1 &&
                !(hasPendingBreach && pendingBreach.gadget == "c2")) {
                // If an intact (unbroken) door loses C2 without breaking or MR_Breached, a Toolkit disarmed it!
                for (const auto& ukv : g_sess.unitLast) {
                    const auto& uls = ukv.second;
                    if (!uls.hasSample || !(uls.flags & 1u)) continue;
                    if (ContainsAsciiI(uls.weapon, "Toolkit") &&
                        std::hypot(uls.x - prev.x, uls.y - prev.y) <= 150.0f && std::fabs(uls.z - prev.z) <= 120.0f) {
                        wasC2Disarmed = true;
                        c2DisarmerId = ukv.first;
                        break;
                    }
                }
            }
        }
        const bool c2DetonatingNow =
            (hasPendingBreach && pendingBreach.gadget == "c2") ||
            (prev.hasC2 && !curHasC2 && !wasC2Disarmed) ||
            (curMoveReason == 1 && prev.moveReason != 1);

        bool curAbortedWedgedBlast = prev.abortedWedgedBlast;
        if (!curDetached) {
            bool isClosing = false, isOpening = false, isOpen = false;
            CallBoolUFunc(dobj, dco.fnIsClosing, isClosing);
            CallBoolUFunc(dobj, dco.fnIsOpening, isOpening);
            CallBoolUFunc(dobj, dco.fnIsOpen, isOpen);

            const uint8_t rawCurP  = (dco.offDoorCurPos  >= 0) ? ReadByte(prev.actorPtr, dco.offDoorCurPos)  : 0;
            const uint8_t rawPendP = (dco.offDoorPendPos >= 0) ? ReadByte(prev.actorPtr, dco.offDoorPendPos) : 0;

            // Track BeingBlasted aborted by IsWedged() (SwatDoor::BeingBlasted::StartMoving -> GotoState(''))
            // which leaves stale PendingPosition / DesiredPosition / ReasonForMove=MR_Blasted(2) in memory!
            // Never set this during MR_Breached(1) (C2 BeingBreached ignores IsWedged() and always swings open).
            if (c2DetonatingNow || curMoveReason == 1 || isOpen || isOpening || isClosing || rawCurP != 0 || maxYawDelta > 5.0f ||
                (rawPendP == 0 && curMoveReason != 2)) {
                curAbortedWedgedBlast = false;
            } else if (curWedged && curMoveReason != 1 && !prev.open && !isOpen && !isOpening && rawCurP == 0 && maxYawDelta <= 5.0f &&
                       ((rawPendP >= 1 && rawPendP <= 4) || curMoveReason == 2)) {
                curAbortedWedgedBlast = true;
            }

            // Treat MR_Breached(1) / MR_Blasted(2) on non-wedged doors (and C2 MR_Breached even on wedged doors,
            // since BeingBreached::StartMoving() never checks IsWedged()!) as breach-moving for tick-0 swing resolution.
            const bool isBreachMoving = c2DetonatingNow ||
                (!curAbortedWedgedBlast && (curBroken || (!curWedged && (curMoveReason == 1 || curMoveReason == 2))));
            ResolveDoorPositionState(prev.actorPtr, dobj, dco, isClosing, isOpening, isOpen, isBreachMoving,
                                     maxYawDelta, signedYawDelta,
                                     curOpen, curOpenDir, curDoorPos, curOpenAngleDeg);
            // Keep closed while wedged (unless actively C2-breached via MR_Breached) or holding stale aborted BeingBlasted fields
            if (((curWedged && !c2DetonatingNow && curMoveReason != 1 && !prev.open) || curAbortedWedgedBlast) &&
                !isOpen && !isOpening && maxYawDelta <= 5.0f && rawCurP == 0) {
                curOpen = false;
                curOpenDir = 0;
                curDoorPos = 0;
                curOpenAngleDeg = 0.0f;
            }

            // Prevent non-interactive Vanilla/TSS/SAS broken doors from flickering once permanently blown open,
            // and prevent BreachedLeft/BreachedRight >90-deg bounce overshoot from flipping openDir!
            if (prev.broken && prev.brokenFixed) {
                curOpen = true;
                if (prev.openDir != 0) curOpenDir = prev.openDir;
                if (prev.doorPos != 0) curDoorPos = prev.doorPos;
                curOpenAngleDeg = 84.0f;
            } else if ((!prev.broken && curBroken) || (c2DetonatingNow && !prev.open)) {
                // On exact C2/shotgun breach tick: if DoorPosition hadn't settled yet, derive exact direction from
                // existing open state (C2 on already-open door keeps prev.openDir!) or detonating C2 side (Left->2, Right->1)!
                if (prev.open && prev.openDir != 0 && curDoorPos == 0) {
                    curOpen = true;
                    curOpenDir = prev.openDir;
                    curDoorPos = static_cast<uint8_t>(prev.openDir);
                    curOpenAngleDeg = (prev.openAngleDeg > 1.0f) ? prev.openAngleDeg : 84.0f;
                } else if (curOpenDir == 0 && c2DetonatingNow && prev.hasC2 && prev.c2Side != 0) {
                    curOpen = true;
                    curOpenDir = (prev.c2Side == 1) ? 2 : 1;
                    curDoorPos = static_cast<uint8_t>(curOpenDir);
                    curOpenAngleDeg = 84.0f;
                }
            }

            bool tmpLocked = false;
            if (CallBoolUFunc(dobj, dco.fnIsLocked, tmpLocked)) curLocked = tmpLocked;
        } else {
            curAbortedWedgedBlast = false;
            curOpen = true;
            curLocked = false;
        }

        // Always keep RamDamage synced even on a failed ram swing so lastRamDamageMs stays fresh without emitting bogus door events
        prev.ramDamage = curRamDamage;

        auto storeDoorIdleFingerprint = [&]() {
            if (dco.offDoorCurPos >= 0 && dco.offDoorPendPos >= 0 && dco.offDoorDesPos >= 0 &&
                dco.offDoorIsBroken >= 0 && dco.maskDoorIsBroken != 0 &&
                dco.offDoorIsLocked >= 0 && dco.maskDoorIsLocked != 0 &&
                dco.offDeployedWedge >= 0) {
                prev.pollCached = true;
                prev.prevRawCurPos = ReadByte(prev.actorPtr, dco.offDoorCurPos);
                prev.prevRawPendPos = ReadByte(prev.actorPtr, dco.offDoorPendPos);
                prev.prevRawDesPos = ReadByte(prev.actorPtr, dco.offDoorDesPos);
                prev.prevRawMoveReason = (dco.offDoorMoveReason >= 0) ? ReadByte(prev.actorPtr, dco.offDoorMoveReason) : 0u;
                prev.prevRawRamDmg = (dco.offDoorRamDamage >= 0) ? ReadFloat(prev.actorPtr, dco.offDoorRamDamage) : 0.0f;
                if (!std::isfinite(prev.prevRawRamDmg)) prev.prevRawRamDmg = -1.0f;
                prev.prevRawBroken = ReadBoolProp(prev.actorPtr, dco.offDoorIsBroken, dco.maskDoorIsBroken);
                prev.prevRawLocked = ReadBoolProp(prev.actorPtr, dco.offDoorIsLocked, dco.maskDoorIsLocked);
                prev.prevRawTrapped = (dco.offDoorIsBoobyTrapped >= 0 && dco.maskDoorIsBoobyTrapped)
                    ? ReadBoolProp(prev.actorPtr, dco.offDoorIsBoobyTrapped, dco.maskDoorIsBoobyTrapped) : false;
                prev.prevRawTripped = (dco.offDoorBoobyTripped >= 0 && dco.maskDoorBoobyTripped)
                    ? ReadBoolProp(prev.actorPtr, dco.offDoorBoobyTripped, dco.maskDoorBoobyTripped) : false;
                prev.prevRawWedgePtr = ReadPtr(prev.actorPtr, dco.offDeployedWedge);
                prev.prevRawC2LPtr = (dco.offDeployedC2L >= 0) ? ReadPtr(prev.actorPtr, dco.offDeployedC2L) : nullptr;
                prev.prevRawC2RPtr = (dco.offDeployedC2R >= 0) ? ReadPtr(prev.actorPtr, dco.offDeployedC2R) : nullptr;
                prev.prevLeafYaw0 = leafYaw0;
                prev.prevLeafYaw1 = leafYaw1;
            }
        };

        const bool changed =
            (prev.broken != curBroken) || (prev.detached != curDetached) ||
            (prev.open != curOpen) || (prev.openDir != curOpenDir) || (prev.doorPos != curDoorPos) ||
            (prev.locked != curLocked) || (prev.wedged != curWedged) || (prev.hasC2 != curHasC2) ||
            (prev.trapped != curTrapped) || (prev.trapTripped != curTrapTripped);
        if (!changed) {
            if (curWedged && curAbortedWedgedBlast && hasPendingBreach && pendingBreach.gadget != "c2") {
                g_sess.pendingDoorBreach.erase(prev.actorPtr);
            }
            prev.moveReason = curMoveReason;
            prev.abortedWedgedBlast = curAbortedWedgedBlast;
            storeDoorIdleFingerprint();
            continue;
        }

        std::string rpcInteractorId;
        auto diIt = g_sess.pendingDoorInteract.find(prev.actorPtr);
        if (diIt != g_sess.pendingDoorInteract.end()) {
            const auto& di = diIt->second;
            const int32_t liveDoorNameIdx = ReadInt32(prev.actorPtr, 0x20);
            const bool validDoor = (di.doorNameIdx < 0 || di.doorNameIdx == liveDoorNameIdx);
            if (validDoor && (tMs - di.tMs) >= -200 && (tMs - di.tMs) <= 1500 && !di.actorId.empty()) {
                rpcInteractorId = di.actorId;
            } else if ((tMs - di.tMs) > 2500 || !validDoor) {
                g_sess.pendingDoorInteract.erase(diIt);
            }
        }
        std::string pendingInteractorId;
        if (dco.offPendingInteractor >= 0) {
            AActor* pInter = static_cast<AActor*>(ReadPtr(prev.actorPtr, dco.offPendingInteractor));
            pendingInteractorId = LookupActorUnitId(pInter);
        }
        std::string lastInteractorId;
        if (dco.offLastInteractor >= 0) {
            AActor* inter = static_cast<AActor*>(ReadPtr(prev.actorPtr, dco.offLastInteractor));
            lastInteractorId = LookupActorUnitId(inter);
        }
        std::string interactorId = !rpcInteractorId.empty()
            ? rpcInteractorId
            : (!pendingInteractorId.empty() ? pendingInteractorId : lastInteractorId);

        auto pushDoorEv = [&](const char* type, int32_t odir, const std::string& gadget = {},
                              const std::string& actorOverride = {}, const std::string& text = {},
                              bool attachC2Blast = false, float openAngDeg = 0.0f,
                              bool allowInteractorFallback = true, bool keepWedge = false) {
            ReplayEvent ev{};
            ev.tMs = tMs;
            ev.type = type;
            ev.doorId = prev.id;
            ev.actorId = !actorOverride.empty() ? actorOverride : (allowInteractorFallback ? interactorId : std::string{});
            ev.gadget = gadget;
            ev.text = text;
            ev.x = prev.x; ev.y = prev.y; ev.z = prev.z;
            ev.openDir = odir;
            ev.keepWedge = keepWedge;
            if (openAngDeg > 1.0f) ev.angleDeg = openAngDeg;
            if (attachC2Blast && prev.c2StunRad > 10.0f) {
                const float bx = prev.hasC2Loc ? prev.c2X : prev.x;
                const float by = prev.hasC2Loc ? prev.c2Y : prev.y;
                const float bz = prev.hasC2Loc ? prev.c2Z : prev.z;
                ev.x = bx; ev.y = by; ev.z = bz;
                ev.radius = prev.c2StunRad;
                ev.minRadius = prev.c2DmgRad;
                ev.angleDeg = (prev.c2StunAng > 1.0f) ? prev.c2StunAng : 100.0f;
                ev.dmgAngleDeg = (prev.c2DmgAng > 1.0f) ? prev.c2DmgAng : 85.0f;
                ev.duration = (prev.c2StunDur > 0.1f) ? prev.c2StunDur : 5.0f;
                ev.yawDeg = prev.c2BlastYaw;
                ev.hasYaw = prev.hasC2BlastYaw;
                // Verified directly against SwatGame.u :: DeployedC2ChargeBase::AffectVictims() (Vanilla, TSS & SEF-FRTE):
                // C2 stun (StunRadius x StunAngle, |dZ|<150) performs ZERO wall/door LOS trace — it penetrates walls,
                // counters, pillars, and doors across the entire geometric cone (SEF-FRTE lethal cone ignores walls too).
                // Leave ev.blastPoly empty so the Web Player renders the exact engine geometric stun & lethal cones!
            }
            g_sess.arch->events.push_back(std::move(ev));
        };

        auto resolveBreachMeta = [&](std::string& outGadget, std::string& outActor) {
            outActor = interactorId;
            if (hasPendingBreach) {
                if (!pendingBreach.actorId.empty()) outActor = pendingBreach.actorId;
                if (!pendingBreach.gadget.empty()) {
                    outGadget = pendingBreach.gadget;
                    return;
                }
            }
            if (c2DetonatingNow || curMoveReason == 1) {
                outGadget = "c2";
                if (!prev.c2PlanterId.empty()) outActor = prev.c2PlanterId;
                return;
            }
            // Check Battering Ram first: SwatDoor::RamDamage increment OR live unit standing beside door holding Battering Ram!
            // Note: FR/FRTE1 SwatDoor::Blasted(..., true) did not update LastInteractor, so nearest Ram carrier is authoritative!
            const bool recentRamHit = ramDamagedNow || (prev.lastRamDamageMs >= 0 && (tMs - prev.lastRamDamageMs) <= 1200);
            {
                float bestRamD = 220.0f;
                std::string bestRamActor;
                for (const auto& ukv : g_sess.unitLast) {
                    const UnitLastSample& uls = ukv.second;
                    if (!uls.hasSample || !(uls.flags & 1u)) continue;
                    if (!ContainsAsciiI(uls.weapon, "Ram") && !ContainsAsciiI(uls.weapon, "Battering")) continue;
                    const float d2 = std::hypot(uls.x - prev.x, uls.y - prev.y);
                    if (d2 < bestRamD && std::fabs(uls.z - prev.z) <= 130.0f) {
                        bestRamD = d2;
                        bestRamActor = ukv.first;
                    }
                }
                if (!bestRamActor.empty()) {
                    outGadget = "ram";
                    outActor = bestRamActor;
                    return;
                }
                if (recentRamHit) {
                    outGadget = "ram";
                    return;
                }
            }
            const auto& evs = g_sess.arch->events;
            for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
                if (tMs - it->tMs > 900) break;
                if (it->type == "fire" &&
                    (it->gadget == "breach" || ContainsAsciiI(it->weapon, "Breach") ||
                     ContainsAsciiI(it->weapon, "SuperShort") || ContainsAsciiI(it->weapon, "Shorty") ||
                     ContainsAsciiI(it->weapon, "Shotgun"))) {
                    const float dist = std::hypot(it->x - prev.x, it->y - prev.y);
                    if (dist <= 340.0f && std::fabs(it->z - prev.z) <= 130.0f) {
                        outGadget = "breach";
                        if (!it->actorId.empty()) outActor = it->actorId;
                        return;
                    }
                }
            }
            float bestD = 260.0f;
            for (const auto& ukv : g_sess.unitLast) {
                const UnitLastSample& uls = ukv.second;
                if (!uls.hasSample || !(uls.flags & 1u)) continue;
                if (!ContainsAsciiI(uls.weapon, "Breach") && !ContainsAsciiI(uls.weapon, "SuperShort") &&
                    !ContainsAsciiI(uls.weapon, "Shorty") && !ContainsAsciiI(uls.weapon, "Shotgun")) continue;
                const float d2 = std::hypot(uls.x - prev.x, uls.y - prev.y);
                if (d2 < bestD && std::fabs(uls.z - prev.z) <= 130.0f) {
                    bestD = d2;
                    outGadget = "breach";
                    outActor = ukv.first;
                }
            }
        };

        const bool newlyBroken = (!prev.broken && curBroken);
        const bool newlyDetached = (!prev.detached && curDetached);
        // Catch breaches that do NOT flip bIsBroken (e.g. FR/FRTE BatteringRam on MVT_ThickMetal doors where
        // SwatDoor::Blasted sets BlockBrokenDoor=true, OR shotgun/ram re-breaching an already-broken closed hinged door!).
        // Engine-verified across Vanilla/TSS/SEF/FR/FRTE: ReasonForMove is ONLY 1(MR_Breached) or 2(MR_Blasted) inside Breached()/Blasted().
        const bool newlyOpened = (!prev.open && curOpen);
        const bool newlyBreachOpened = !curDetached && !curAbortedWedgedBlast && (
            (newlyOpened && (c2DetonatingNow || (!curWedged && (curMoveReason == 1 || curMoveReason == 2 || hasPendingBreach || ramDamagedNow)))) ||
            ((prev.doorPos == 3 || prev.doorPos == 4) && (curDoorPos == 1 || curDoorPos == 2) &&
             (c2DetonatingNow || (!curWedged && (curMoveReason == 1 || curMoveReason == 2 || hasPendingBreach || ramDamagedNow)))));
        const bool isBreachNow = newlyBroken || newlyBreachOpened;
        const bool curBrokenFixed = curBroken && !curDetached && !dco.brokenDoorInteractive;
        bool c2ConsumedByBreach = false;
        bool emittedBreachThisTick = false;
        bool emittedLockOnlyBreach = false;
        if (isBreachNow) {
            emittedBreachThisTick = true;
            if (hasPendingBreach) g_sess.pendingDoorBreach.erase(prev.actorPtr);
            std::string breachGadget, breachActor;
            resolveBreachMeta(breachGadget, breachActor);
            if (newlyDetached && breachGadget.empty() && (c2DetonatingNow || curMoveReason == 1)) breachGadget = "c2";
            const bool isC2Blast = c2DetonatingNow && breachGadget == "c2";
            if (isC2Blast) c2ConsumedByBreach = true;
            // FRTE2 SwatDoor::FRTEIsLockOnlyBreach (SuperShortSG) & failed/wedged shotgun swing rolls break the lock
            // while leaving the door closed (curOpen == false, curDoorPos == 0) -> tag "lock_only" so Web Player keeps leaf closed!
            const bool isLockOnly = newlyBroken && !newlyBreachOpened && !newlyDetached && !isC2Blast && !curOpen && curDoorPos == 0;
            emittedLockOnlyBreach = isLockOnly;
            const std::string breachText = newlyDetached ? "detached"
                : (isLockOnly ? "lock_only" : (curBrokenFixed ? "fixed" : ""));
            pushDoorEv("door_breach", isLockOnly ? 0 : curOpenDir, breachGadget, breachActor, breachText,
                       isC2Blast, 0.0f, true, curWedged);
        } else if (newlyDetached) {
            // Door panel detached 1+ ticks after breach (or second C2 blew an already-breached door off its hinges!)
            emittedBreachThisTick = true;
            if (hasPendingBreach) g_sess.pendingDoorBreach.erase(prev.actorPtr);
            std::string breachGadget, breachActor;
            resolveBreachMeta(breachGadget, breachActor);
            if (breachGadget.empty() && (c2DetonatingNow || curMoveReason == 1)) breachGadget = "c2";
            const bool isC2Blast = c2DetonatingNow && breachGadget == "c2";
            if (isC2Blast) c2ConsumedByBreach = true;
            pushDoorEv("door_detach", 0, breachGadget, breachActor, "detached",
                       isC2Blast, 0.0f, true, curWedged);
        } else if (!curDetached) {
            if (curWedged && curAbortedWedgedBlast && hasPendingBreach && pendingBreach.gadget != "c2") {
                g_sess.pendingDoorBreach.erase(prev.actorPtr);
            }
            // Authoritative actor resolution for door_open / door_close:
            // 1) RPC caller from PullDoor / PartialDoorPush / PartialDoorPull (100% exact even with multiple officers stacked!)
            // 2) Live nearby PendingInteractor / LastInteractor (rejects stale arrested/dead/far history)
            // 3) Strict sole-unit fallback: ONLY if there is uniquely 1 live non-arrested unit within 150 UU of the door;
            //    if >= 2 live units stand near the door with no authoritative interactor, leave empty instead of guessing!
            auto resolveDoorOpenCloseActor = [&]() -> std::string {
                auto isLiveNear = [&](const std::string& uid, float maxXY) -> bool {
                    if (uid.empty()) return false;
                    auto uit = g_sess.unitLast.find(uid);
                    if (uit == g_sess.unitLast.end() || !uit->second.hasSample) return false;
                    const auto& uls = uit->second;
                    if (!(uls.flags & 1u) || (uls.flags & (4u | 8u | (1u << 28u))) != 0) return false;
                    return (std::fabs(uls.z - prev.z) <= 130.0f && std::hypot(uls.x - prev.x, uls.y - prev.y) <= maxXY);
                };
                if (!rpcInteractorId.empty()) return rpcInteractorId;
                if (isLiveNear(pendingInteractorId, 220.0f)) return pendingInteractorId;
                if (isLiveNear(lastInteractorId, 220.0f)) return lastInteractorId;
                std::string soleUid;
                int nearCount = 0;
                for (const auto& ukv : g_sess.unitLast) {
                    const auto& uls = ukv.second;
                    if (!uls.hasSample || !(uls.flags & 1u) || (uls.flags & (4u | 8u | (1u << 28u))) != 0) continue;
                    if (std::fabs(uls.z - prev.z) > 120.0f) continue;
                    if (std::hypot(uls.x - prev.x, uls.y - prev.y) <= 150.0f) {
                        ++nearCount;
                        if (nearCount == 1) soleUid = ukv.first;
                        else return {}; // Ambiguous (>= 2 units near door): never guess closer unit!
                    }
                }
                return (nearCount == 1) ? soleUid : std::string{};
            };
            // Track open/partial-open/full-open/close transitions (including FR/FRTE half-pull / half-push & breached hinged doors!)
            if (curOpen && (!prev.open || prev.openDir != curOpenDir || prev.doorPos != curDoorPos)) {
                const bool isPartialNow = (curDoorPos == 3 || curDoorPos == 4 || (curOpenAngleDeg > 1.0f && curOpenAngleDeg < 60.0f));
                const std::string openTag = isPartialNow ? "partial" : (prev.open ? "full" : "");
                const std::string openActor = resolveDoorOpenCloseActor();
                if (!rpcInteractorId.empty()) g_sess.pendingDoorInteract.erase(prev.actorPtr);
                pushDoorEv("door_open", curOpenDir, {}, openActor, openTag, false, curOpenAngleDeg, false);
            } else if (prev.open && !curOpen) {
                const std::string closeActor = resolveDoorOpenCloseActor();
                if (!rpcInteractorId.empty()) g_sess.pendingDoorInteract.erase(prev.actorPtr);
                pushDoorEv("door_close", 0, {}, closeActor, {}, false, 0.0f, false);
            }
        }

        // Resolve the real actor for QualifiedUse door tools (Wedge place/remove, Toolkit lockpick, C2 plant).
        // UE2 SwatDoor::LastInteractor is NOT updated by wedging/unwedging/lockpicking, so falling back blindly
        // to LastInteractor falsely blames a suspect/hostage who opened or closed the door minutes earlier!
        auto isLiveNearDoor = [&](const std::string& uid, float maxDistXY, bool requireToolCapable) -> bool {
            if (uid.empty()) return false;
            if (requireToolCapable && g_sess.arch && g_sess.arch->isCoop && !IsSwatUnitById(uid)) return false;
            auto uit = g_sess.unitLast.find(uid);
            if (uit == g_sess.unitLast.end() || !uit->second.hasSample) return false;
            const auto& uls = uit->second;
            if (!(uls.flags & 1u) || (uls.flags & (4u | 8u | (1u << 28u))) != 0) return false;
            return (std::fabs(uls.z - prev.z) <= 130.0f && std::hypot(uls.x - prev.x, uls.y - prev.y) <= maxDistXY);
        };
        auto resolveDoorToolActor = [&](const std::unordered_map<std::string, ActiveSession::DoorActionRecord>& recMap,
                                        const char* qKind, const char* wepSub1, const char* wepSub2) -> std::string {
            auto rit = recMap.find(prev.id);
            if (rit != recMap.end() && (tMs - rit->second.tMs) >= -200 && (tMs - rit->second.tMs) <= 1500 &&
                !rit->second.actorId.empty()) {
                return rit->second.actorId;
            }
            for (const auto& ukv : g_sess.unitLast) {
                const auto& uls = ukv.second;
                if (!uls.hasSample || !(uls.flags & 1u) || (uls.flags & (4u | 8u | (1u << 28u))) != 0) continue;
                if (uls.qualifyActive && uls.qualifyKind == qKind &&
                    (uls.qualifyDoorId == prev.id ||
                     (std::hypot(uls.x - prev.x, uls.y - prev.y) <= 165.0f && std::fabs(uls.z - prev.z) <= 130.0f))) {
                    return ukv.first;
                }
            }
            const auto& evs = g_sess.arch->events;
            for (auto eit = evs.rbegin(); eit != evs.rend(); ++eit) {
                if (tMs - eit->tMs > 1500) break;
                if (eit->type == "action_end" && eit->gadget == qKind && eit->text != "interrupted" && !eit->actorId.empty()) {
                    if (eit->doorId == prev.id ||
                        (std::hypot(eit->x - prev.x, eit->y - prev.y) <= 165.0f && std::fabs(eit->z - prev.z) <= 130.0f)) {
                        return eit->actorId;
                    }
                }
            }
            float bestD = 160.0f;
            std::string bestId;
            for (const auto& ukv : g_sess.unitLast) {
                const auto& uls = ukv.second;
                if (!uls.hasSample || !(uls.flags & 1u) || (uls.flags & (4u | 8u | (1u << 28u))) != 0) continue;
                const bool matchWep = (wepSub1 && ContainsAsciiI(uls.weapon, wepSub1)) ||
                                      (wepSub2 && ContainsAsciiI(uls.weapon, wepSub2));
                if (!matchWep) continue;
                if (std::fabs(uls.z - prev.z) > 130.0f) continue;
                const float d2 = std::hypot(uls.x - prev.x, uls.y - prev.y);
                if (d2 < bestD) { bestD = d2; bestId = ukv.first; }
            }
            return bestId;
        };

        if (!prev.locked && curLocked) {
            const std::string lockActor = isLiveNearDoor(interactorId, 220.0f, false) ? interactorId : std::string{};
            pushDoorEv("door_lock", 0, {}, lockActor, {}, false, 0.0f, false);
        } else if (prev.locked && !curLocked && !emittedBreachThisTick) {
            std::string unlockActor = resolveDoorToolActor(g_sess.lastLockpickByDoor, "lockpick", "Toolkit", nullptr);
            if (unlockActor.empty()) {
                if (!prev.open && curOpen) {
                    // Door opened simultaneously from the inside (e.g. suspect/player unlocking & opening in one action)
                    unlockActor = interactorId;
                } else if (isLiveNearDoor(interactorId, 200.0f, false)) {
                    unlockActor = interactorId;
                }
            }
            pushDoorEv("door_unlock", 0, {}, unlockActor, {}, false, 0.0f, false);
        }
        if (!prev.wedged && curWedged) {
            std::string wedgeActor = resolveDoorToolActor(g_sess.lastWedgePlaceByDoor, "wedge_place", "Wedge", nullptr);
            if (wedgeActor.empty() && isLiveNearDoor(interactorId, 180.0f, true)) wedgeActor = interactorId;
            pushDoorEv("door_wedge", 0, {}, wedgeActor, {}, false, 0.0f, false);
            g_sess.forceInvRefresh = true;
        } else if (prev.wedged && !curWedged && !(emittedBreachThisTick && !emittedLockOnlyBreach)) {
            std::string unwedgeActor;
            if (!emittedLockOnlyBreach) {
                unwedgeActor = resolveDoorToolActor(g_sess.lastWedgeRemoveByDoor, "wedge_remove", "Toolkit", "Wedge");
                if (unwedgeActor.empty() && isLiveNearDoor(interactorId, 180.0f, true)) unwedgeActor = interactorId;
            }
            pushDoorEv("door_unwedge", 0, {}, unwedgeActor, {}, false, 0.0f, false);
            g_sess.forceInvRefresh = true;
        }
        if (!prev.hasC2 && curHasC2) {
            std::string c2Actor = prev.c2PlanterId;
            if (c2Actor.empty()) c2Actor = resolveDoorToolActor(g_sess.lastC2PlantByDoor, "c2_plant", "C2", nullptr);
            if (c2Actor.empty() && isLiveNearDoor(interactorId, 180.0f, true)) c2Actor = interactorId;
            ReplayEvent cev{};
            cev.tMs = tMs;
            cev.type = "door_c2_plant";
            cev.doorId = prev.id;
            cev.actorId = c2Actor;
            cev.gadget = "c2";
            cev.x = prev.hasC2Loc ? prev.c2X : prev.x;
            cev.y = prev.hasC2Loc ? prev.c2Y : prev.y;
            cev.z = prev.hasC2Loc ? prev.c2Z : prev.z;
            g_sess.arch->events.push_back(std::move(cev));
            g_sess.forceInvRefresh = true;
        } else if (prev.hasC2 && !curHasC2 && !c2ConsumedByBreach) {
            // C2 vanished on a door that was NOT newly broken/breached/detached:
            // Either disarmed by Toolkit, OR 2nd/Nth C2 detonated on an already-open broken FRTE door!
            if (wasC2Disarmed) {
                pushDoorEv("door_c2_remove", 0, "c2", c2DisarmerId, "", false, 0.0f, false);
            } else {
                // 2nd/Nth C2 detonation on already-open broken door -> emit full directional blast cone & clear C2 icon!
                if (hasPendingBreach && pendingBreach.gadget == "c2") g_sess.pendingDoorBreach.erase(prev.actorPtr);
                pushDoorEv("door_breach", curOpenDir, "c2", prev.c2PlanterId, "c2_reblast", true, 0.0f, true, curWedged);
            }
        }

        if (prev.trapped && (!curTrapped || curTrapTripped)) {
            bool alreadyHandled = false;
            bool trapExploded = curTrapTripped;
            float blastRad = prev.trapRadius;
            uint8_t trapDropOff = 1u;
            std::string blastInstigator;
            std::string disarmerId;
            const bool doorJustOpened = (!prev.open && curOpen);
            const bool doorJustC2Breached = c2DetonatingNow;
            if (!prev.trapId.empty()) {
                auto tit = g_sess.liveTraps.find(prev.trapId);
                if (tit != g_sess.liveTraps.end()) {
                    TrapSnapshot& tr = tit->second;
                    alreadyHandled = (tr.tripped || tr.disarmed);
                    if (!alreadyHandled) {
                        UpdateTrapLiveLocation(tr);
                        trapExploded = DidTrapExplodeNow(tr, curTrapTripped, doorJustOpened, doorJustC2Breached, tMs, blastRad, blastInstigator, disarmerId, &trapDropOff);
                        tr.active = false;
                        if (trapExploded) tr.tripped = true;
                        else tr.disarmed = true;
                        DisableLinkedZonesForTrap(tr.id, tMs);
                    }
                }
            } else if (!trapExploded && IsValidPtr(prev.trapPtr) && !isDoorTrapPtrLive(prev)) {
                trapExploded = true;
            }
            if (!alreadyHandled) {
                ReplayEvent tev{};
                tev.tMs = tMs;
                tev.doorId = prev.id;
                tev.targetId = prev.trapId;
                auto isNearDoorTrigger = [&](const std::string& uid) -> bool {
                    if (uid.empty()) return false;
                    auto uit = g_sess.unitLast.find(uid);
                    if (uit == g_sess.unitLast.end() || !uit->second.hasSample) return false;
                    const auto& uls = uit->second;
                    // Reject arrested or EMT-evacuated stale LastInteractor; allow just-killed opener when doorJustOpened!
                    if ((uls.flags & (4u | (1u << 28u))) != 0) return false;
                    if (!doorJustOpened && (!(uls.flags & 1u) || (uls.flags & 8u) != 0)) return false;
                    return (std::fabs(uls.z - prev.z) <= 130.0f && std::hypot(uls.x - prev.x, uls.y - prev.y) <= 260.0f);
                };
                tev.actorId = trapExploded
                    ? (!blastInstigator.empty() ? blastInstigator
                       : (isNearDoorTrigger(interactorId) ? interactorId : std::string{}))
                    : (!disarmerId.empty() ? disarmerId
                       : (isLiveNearDoor(interactorId, 180.0f, true) ? interactorId : std::string{}));
                tev.gadget = prev.trapKind.empty() ? "explosive" : prev.trapKind;
                // Use the actual BoobyTrap actor's live Location (tracks swung DoorHinge leaf too!) rather than the Door center!
                // Never pass prev.actorPtr (the SwatDoor itself) as trapIgnore: Reaction_DamageRadius::DealDamage() only ignores
                // the trap DamageSource, NEVER the door's DoorModel (which is still closed at 0 deg on frame-0 opening triggers!).
                FVector trapOrigin{prev.x, prev.y, prev.z};
                AActor* trapIgnore = isDoorTrapPtrLive(prev) ? prev.trapPtr : nullptr;
                uint8_t trapCachedZone = 0;
                int32_t trapCachedLeaf = -2;
                auto ltit = g_sess.liveTraps.find(prev.trapId);
                if (ltit != g_sess.liveTraps.end()) {
                    trapOrigin = {ltit->second.x, ltit->second.y, ltit->second.z};
                    tev.text = ltit->second.label;
                    trapCachedZone = ltit->second.regionZone;
                    trapCachedLeaf = ltit->second.regionLeaf;
                }
                tev.x = trapOrigin.X; tev.y = trapOrigin.Y; tev.z = trapOrigin.Z;
                if (trapExploded) {
                    tev.type = "trap_trigger";
                    const float rawRad = (tev.gadget == "alarm") ? 360.0f
                        : ((blastRad >= 20.0f) ? blastRad : (tev.gadget == "flash" ? 500.0f : 320.0f));
                    // Verified in RWOSupport.u :: Reaction_DamageRadius::DealDamage() + Engine.dll execFastTrace (0x0286):
                    // RadiusActors / VisibleCollidingActors adds +24 UU Pawn.CollisionRadius;
                    // SEF-FRTE checks SameZone || FastTrace(0x0286), Vanilla/TSS/FR/SEF_FR checks FastTrace(0x0286).
                    // Never artificially skip the attached door's DoorModel: if triggered on frame-0 of door opening,
                    // the physical DoorModel is still at 0 deg closed and blocks foreign-Zone targets in-game!
                    const float effRad = (tev.gadget == "alarm" || tev.gadget == "flash") ? rawRad : EffectiveRwoBlastRadius(rawRad, trapDropOff);
                    tev.radius = effRad;
                    if (tev.gadget != "alarm") {
                        tev.blastPoly = ComputeRwoBlastOcclusionPoly(g_sess.level, trapIgnore,
                                                                     trapOrigin, effRad, 0.0f, 0.0f,
                                                                     false, &tev.effZ, &tev.hasEffZ,
                                                                     trapCachedZone, trapCachedLeaf);
                    }
                } else {
                    tev.type = "trap_disarm";
                }
                g_sess.arch->events.push_back(std::move(tev));
            }
        }

        prev.open = curOpen;
        prev.openDir = curOpenDir;
        prev.doorPos = curDoorPos;
        prev.openAngleDeg = curOpenAngleDeg;
        prev.moveReason = curMoveReason;
        prev.abortedWedgedBlast = curAbortedWedgedBlast;
        prev.ramDamage = curRamDamage;
        prev.locked = curLocked;
        prev.wedged = curWedged;
        prev.broken = curBroken;
        prev.brokenFixed = curBrokenFixed;
        prev.detached = curDetached;
        prev.hasC2 = curHasC2;
        prev.trapped = curTrapped;
        prev.trapTripped = curTrapTripped;
        if (!curTrapped) {
            prev.trapPtr = nullptr;
            prev.trapNameIdx = -1;
        }
        storeDoorIdleFingerprint();
    }
}

static std::string RegisterTrapOrBomb(AActor* a, const ClassOffsets& co, const std::string& linkedDoorId) {
    if (!g_sess.arch || !IsValidPtr(a)) return {};
    auto it = g_sess.trapIdByPtr.find(a);
    if (it != g_sess.trapIdByPtr.end()) {
        if (!linkedDoorId.empty()) {
            auto lit = g_sess.liveTraps.find(it->second);
            if (lit != g_sess.liveTraps.end()) {
                if (lit->second.doorId.empty()) lit->second.doorId = linkedDoorId;
                ResolveTrapAttachment(a, co, lit->second);
                int32_t leaf = -2;
                uint8_t zn = 0u;
                if (ReadActorRegion(a, co, leaf, zn)) {
                    if (leaf >= 0 || lit->second.regionLeaf == -2) lit->second.regionLeaf = leaf;
                    if (leaf >= 0 && zn > 0) lit->second.regionZone = zn;
                }
                for (auto& initT : g_sess.arch->initialTraps) {
                    if (initT.id == it->second) {
                        initT.doorId = lit->second.doorId;
                        initT.attach = lit->second.attach;
                        initT.socket = lit->second.socket;
                        initT.leaf = lit->second.leaf;
                        break;
                    }
                }
            }
        }
        return it->second;
    }
    const FVector loc = ReadVec(a, co.offLoc);
    if (!std::isfinite(loc.X) || !std::isfinite(loc.Y)) return {};
    TrapSnapshot tr{};
    tr.id = "T" + std::to_string(g_sess.nextTrapSeq++);
    tr.isBomb = co.isBomb;
    tr.kind = co.isBomb ? "bomb" : ClassifyBoobyTrapKind(co.className);
    tr.label = GetObjNameUtf8(reinterpret_cast<const UObject*>(a));
    tr.doorId = linkedDoorId;
    ResolveTrapAttachment(a, co, tr);
    tr.x = loc.X; tr.y = loc.Y; tr.z = loc.Z;
    float rxRad = 0.0f, rxDur = 0.0f;
    if (!co.isBomb) {
        CollectRwoDamageReactions(a, co, tr.reactionPtrs, rxRad, rxDur);
    }
    tr.radius = co.isBomb ? 600.0f : (rxRad >= 20.0f ? rxRad : ReadRwoDamageRadius(a, co));
    if (!co.isBomb && tr.kind == "flash" && tr.radius < 40.0f) tr.radius = 500.0f;
    const float qt = (co.offTrapQualifyTime >= 0) ? ReadFloat(a, co.offTrapQualifyTime) : 4.0f;
    tr.qualifySec = (qt >= 0.5f && qt <= 30.0f) ? qt : (co.isBomb ? 5.0f : 4.0f);
    tr.active = (co.offTrapActive >= 0 && co.maskTrapActive)
        ? ReadBoolProp(a, co.offTrapActive, co.maskTrapActive) : true;
    tr.initialHidden = (co.offHidden >= 0 && co.maskHidden && ReadBoolProp(a, co.offHidden, co.maskHidden));
    tr.c2Disables = (co.offTrapC2Disables >= 0 && co.maskTrapC2Disables && ReadBoolProp(a, co.offTrapC2Disables, co.maskTrapC2Disables));
    {
        int32_t leaf = -2;
        uint8_t zn = 0u;
        if (ReadActorRegion(a, co, leaf, zn)) {
            tr.regionLeaf = leaf;
            tr.regionZone = (leaf >= 0 && zn > 0) ? zn : 0u;
        }
    }
    tr.actorPtr = a;
    tr.actorClass = g_fnGetClass ? g_fnGetClass(reinterpret_cast<const UObject*>(a)) : nullptr;
    tr.actorNameIdx = ReadInt32(a, 0x20);

    g_sess.trapIdByPtr[a] = tr.id;
    g_sess.arch->initialTraps.push_back(tr);
    g_sess.liveTraps[tr.id] = tr;
    return tr.id;
}

static std::string RegisterExplosiveProp(AActor* a, const ClassOffsets& co, bool isInitial = true) {
    if (!g_sess.arch || !IsValidPtr(a)) return {};
    const int32_t curNameIdx = ReadInt32(a, 0x20);
    const uint64_t rwoKey = PackActorIdentity(a, curNameIdx);
    UClass* curCls = g_fnGetClass ? g_fnGetClass(reinterpret_cast<const UObject*>(a)) : nullptr;
    auto it = g_sess.propIdByPtr.find(a);
    if (it != g_sess.propIdByPtr.end()) {
        auto lit = g_sess.liveProps.find(it->second);
        if (lit != g_sess.liveProps.end() &&
            SameUe2ObjIdentity(a, curCls, curNameIdx, lit->second.actorPtr, lit->second.actorClass, lit->second.actorNameIdx)) {
            return it->second;
        }
        g_sess.propIdByPtr.erase(it);
    }
    if (g_sess.nonExplosiveRwoChecked.find(rwoKey) != g_sess.nonExplosiveRwoChecked.end()) return {};

    const bool initHidden = (co.offHidden >= 0 && co.maskHidden && ReadBoolProp(a, co.offHidden, co.maskHidden));
    const bool initBroken = (co.offRwoBroken >= 0 && co.maskRwoBroken && ReadBoolProp(a, co.offRwoBroken, co.maskRwoBroken));
    // Skip already-broken props permanently; skip hidden template props (e.g. SP-Hotel door-mounted Trap_PipeBomb with bHidden=True!)
    // WITHOUT blacklisting hidden actors so any scripted explosive prop that unhides mid-round still registers dynamically!
    if (initBroken) {
        g_sess.nonExplosiveRwoChecked.insert(rwoKey);
        return {};
    }
    if (initHidden) {
        return {};
    }
    (void)isInitial;

    std::vector<UObject*> reacts;
    float bestRad = 0.0f, bestDur = 0.0f;
    CollectRwoDamageReactions(a, co, reacts, bestRad, bestDur);
    if (reacts.empty() || bestRad < 20.0f) {
        g_sess.nonExplosiveRwoChecked.insert(rwoKey);
        return {};
    }

    const FVector loc = ReadVec(a, co.offLoc);
    if (!std::isfinite(loc.X) || !std::isfinite(loc.Y) || !std::isfinite(loc.Z)) return {};

    ExplosivePropSnapshot pr{};
    pr.id = "X" + std::to_string(g_sess.nextPropSeq++);
    pr.label = GetObjNameUtf8(reinterpret_cast<const UObject*>(a));
    pr.kind = ClassifyExplosivePropKind(co.className, pr.label);
    pr.x = loc.X; pr.y = loc.Y; pr.z = loc.Z;
    pr.radius = bestRad;
    pr.duration = bestDur;
    pr.initialHidden = initHidden;
    pr.initialBroken = initBroken;
    {
        int32_t leaf = -2;
        uint8_t zn = 0u;
        if (ReadActorRegion(a, co, leaf, zn)) {
            pr.regionLeaf = leaf;
            pr.regionZone = (leaf >= 0 && zn > 0) ? zn : 0u;
        }
    }
    pr.actorPtr = a;
    pr.actorClass = curCls;
    pr.actorNameIdx = curNameIdx;
    pr.reactionPtrs = std::move(reacts);

    g_sess.propIdByPtr[a] = pr.id;
    g_sess.arch->initialProps.push_back(pr);
    g_sess.liveProps[pr.id] = pr;
    return pr.id;
}

static std::string FindNearestLiveSwatId(float x, float y, float z, float maxDistXY);

static void PollLiveTrapsAndZonesFast(int32_t tMs) {
    if (!g_sess.arch || !g_sess.clockAnchored || !g_sess.initialSnapshotDone) return;

    // Pre-count how many registered explosive props share each Reaction_DamageRadius UObject*!
    // In SWAT4 maps like SP-Tenement, RWO subclasses (Tenement_PipeBomb / Hosp_OxygenTank) can share a single
    // default GrenadeDetonatedHandlers Reaction_DamageRadius across dozens of instances across multiple floors!
    // Checking DamageSource ownership + own-actor destruction prevents 1 grenade blast from wiping out all 85 sibling props!
    std::unordered_map<UObject*, int32_t> reactUseCount;
    reactUseCount.reserve(g_sess.liveProps.size());
    for (const auto& kv : g_sess.liveProps) {
        for (UObject* r : kv.second.reactionPtrs) {
            if (IsValidPtr(r)) reactUseCount[r]++;
        }
    }

    // 0. Explosive World Props (Gas Canisters / Propane Tanks / Fuel Barrels / PipeBombs / All RWO Reaction_DamageRadius objects)
    for (auto& kv : g_sess.liveProps) {
        ExplosivePropSnapshot& pr = kv.second;
        if (pr.exploded) continue;
        UObject* firedReact = nullptr;
        float firedRad = pr.radius;
        uint8_t firedDropOff = ReadRwoDropOffFromReactions(pr.reactionPtrs);
        std::string instigatorId;
        FVector blastPos{pr.x, pr.y, pr.z};
        AActor* ignoreObj = pr.actorPtr;

        // Track live physics location + detect own-actor destruction / Reaction_Destroy / IsConseptuallyBroken
        bool actorGone = !IsValidPtr(pr.actorPtr) || !IsReadableRange(pr.actorPtr, 0x28);
        bool actorHiddenNow = false;
        bool actorBrokenNow = false;
        if (!actorGone && g_fnGetClass) {
            UClass* pcls = g_fnGetClass(reinterpret_cast<const UObject*>(pr.actorPtr));
            const int32_t pNameIdx = ReadInt32(pr.actorPtr, 0x20);
            if (!IsValidPtr(pcls) ||
                !SameUe2ObjIdentity(pr.actorPtr, pcls, pNameIdx, pr.actorPtr, pr.actorClass, pr.actorNameIdx)) {
                actorGone = true;
                auto pit = g_sess.propIdByPtr.find(pr.actorPtr);
                if (pit != g_sess.propIdByPtr.end() && pit->second == pr.id) g_sess.propIdByPtr.erase(pit);
                pr.actorPtr = nullptr;
            } else {
                const auto& pco = GetClassOffsets(pcls);
                if (!IsActorLive(pr.actorPtr, pco)) {
                    actorGone = true;
                } else {
                    if (!pr.initialHidden && pco.offHidden >= 0 && pco.maskHidden &&
                        ReadBoolProp(pr.actorPtr, pco.offHidden, pco.maskHidden)) {
                        actorHiddenNow = true;
                    }
                    if (!pr.initialBroken && pco.offRwoBroken >= 0 && pco.maskRwoBroken &&
                        ReadBoolProp(pr.actorPtr, pco.offRwoBroken, pco.maskRwoBroken)) {
                        actorBrokenNow = true;
                    }
                    if (!actorHiddenNow && pco.offLoc >= 0) {
                        const FVector cl = ReadVec(pr.actorPtr, pco.offLoc);
                        if (std::isfinite(cl.X) && std::isfinite(cl.Y) && std::isfinite(cl.Z)) {
                            pr.x = cl.X; pr.y = cl.Y; pr.z = cl.Z;
                            blastPos = cl;
                        }
                    }
                    if (!actorHiddenNow && !actorBrokenNow) {
                        int32_t leaf = -2;
                        uint8_t zn = 0u;
                        if (ReadActorRegion(pr.actorPtr, pco, leaf, zn)) {
                            if (leaf >= 0 || pr.regionLeaf == -2) pr.regionLeaf = leaf;
                            if (leaf >= 0 && zn > 0) pr.regionZone = zn;
                        }
                    }
                }
            }
        }
        if (actorGone) ignoreObj = nullptr;
        uint8_t propCachedZone = pr.regionZone;
        int32_t propCachedLeaf = pr.regionLeaf;
        const bool selfDestroyed = actorGone || actorHiddenNow || actorBrokenNow;

        int32_t bestMatchRank = 0; // 3=exact DamageSource==self, 2=unique reaction, 1=shared reaction + selfDestroyed
        float bestMatchLex = -1.0f;
        for (UObject* r : pr.reactionPtrs) {
            if (!IsValidPtr(r) || !IsReadableRange(r, 0x28) || !g_fnGetClass) continue;
            UClass* rcls = g_fnGetClass(r);
            if (!IsValidPtr(rcls)) continue;
            const auto& rco = GetClassOffsets(rcls);
            if (!rco.isReactionDmgRad) continue;
            const float lex = (rco.offReactionLastExec >= 0) ? ReadFloat(r, rco.offReactionLastExec) : 0.0f;
            const int32_t dcnt = (rco.offReactionDeltCount >= 0) ? ReadInt32(r, rco.offReactionDeltCount) : 0;
            if (lex > 0.01f || dcnt > 0) {
                AActor* src = (rco.offReactionSource >= 0) ? static_cast<AActor*>(ReadPtr(r, rco.offReactionSource)) : nullptr;
                const bool hasAltOrigin = (rco.offReactionAltOrigin >= 0 && ReadInt32(r, rco.offReactionAltOrigin) != 0);
                auto ucIt = reactUseCount.find(r);
                const bool isShared = (ucIt != reactUseCount.end() && ucIt->second > 1);
                const bool recentLex = (g_sess.lastLevelTimeSec <= 0.01f) || (lex > 0.01f && std::fabs(g_sess.lastLevelTimeSec - lex) <= 1.5f);

                // Strict per-instance ownership check (preferring exact DamageSource==self over shared-reaction fallback!):
                // 3) Exact DamageSource == pr.actorPtr -> definitely THIS prop executed r!
                // 2) Unique (non-shared) reaction with DamageSource==null or DamageAlternateOrigin -> belongs exclusively to THIS prop!
                // 1) Shared reaction where THIS prop itself just vanished/hid/broke within 1.5s of LastExecuteTime!
                int32_t rank = 0;
                if (IsValidPtr(src) && pr.actorPtr && src == pr.actorPtr) rank = 3;
                else if (!isShared && (!IsValidPtr(src) || hasAltOrigin)) rank = 2;
                else if (isShared && selfDestroyed && recentLex) rank = 1;
                if (rank == 0) continue;
                if (rank < bestMatchRank || (rank == bestMatchRank && lex <= bestMatchLex)) continue;

                bestMatchRank = rank;
                bestMatchLex = lex;
                firedReact = r;
                firedRad = pr.radius;
                instigatorId.clear();
                blastPos = {pr.x, pr.y, pr.z};
                ignoreObj = actorGone ? nullptr : pr.actorPtr;
                propCachedZone = pr.regionZone;
                propCachedLeaf = pr.regionLeaf;
                if (rco.offReactionRadius >= 0) {
                    const float rr = ReadFloat(r, rco.offReactionRadius);
                    if (rr >= 20.0f && rr <= 3000.0f) firedRad = rr;
                }
                if (rco.offReactionDropOff >= 0) {
                    firedDropOff = ReadByte(r, rco.offReactionDropOff);
                }
                if (rco.offReactionInstigator >= 0) {
                    AActor* inst = static_cast<AActor*>(ReadPtr(r, rco.offReactionInstigator));
                    instigatorId = LookupActorUnitId(inst);
                }
                // Only use DamageSource coordinates when src IS this prop or an explicit DamageAlternateOrigin!
                if (IsValidPtr(src) && (src == pr.actorPtr || hasAltOrigin) && g_fnGetClass) {
                    UClass* scls = g_fnGetClass(reinterpret_cast<const UObject*>(src));
                    if (IsValidPtr(scls)) {
                        const auto& sco = GetClassOffsets(scls);
                        const bool srcLive = IsActorLive(src, sco);
                        if (srcLive) {
                            const FVector sl = ReadVec(src, sco.offLoc);
                            if (std::isfinite(sl.X) && std::isfinite(sl.Y) && std::isfinite(sl.Z)) {
                                blastPos = sl;
                                ignoreObj = src;
                            }
                            int32_t sleaf = -2;
                            uint8_t szn = 0u;
                            if (ReadActorRegion(src, sco, sleaf, szn)) {
                                if (hasAltOrigin || sleaf >= 0 || propCachedLeaf == -2) {
                                    propCachedLeaf = sleaf;
                                }
                                if (sleaf >= 0 && szn > 0) {
                                    propCachedZone = szn;
                                } else if (hasAltOrigin && sleaf < 0) {
                                    propCachedZone = 0u;
                                }
                            }
                        } else if (src == pr.actorPtr) {
                            ignoreObj = nullptr;
                        }
                    }
                }
            }
        }
        if (!firedReact) continue;

        pr.exploded = true;
        ReplayEvent pev{};
        pev.tMs = tMs;
        pev.type = "prop_explode";
        pev.targetId = pr.id;
        pev.actorId = instigatorId;
        pev.gadget = pr.kind;
        pev.text = pr.label;
        pev.x = blastPos.X; pev.y = blastPos.Y; pev.z = blastPos.Z;
        // Verified directly in RWOSupport.u :: Reaction_DamageRadius::DealDamage() + Engine.dll execFastTrace (0x0286):
        // Map explosive props strictly obey FastTrace(0x0286) (closed doors with DoorModel.bWorldGeometry=true block across Zones
        // and in all Vanilla/TSS/FR/SEF_FR builds; SEF-FRTE additionally bypasses occluders within the exact same BSP ZoneNumber).
        const float reachRad = EffectiveRwoBlastRadius(firedRad, firedDropOff);
        pev.radius = reachRad;
        pev.duration = pr.duration;
        pev.blastPoly = ComputeRwoBlastOcclusionPoly(g_sess.level, ignoreObj, blastPos, reachRad, 0.0f, 0.0f,
                                                     false, &pev.effZ, &pev.hasEffZ, propCachedZone, propCachedLeaf);
        g_sess.arch->events.push_back(std::move(pev));
    }

    // 1. Standalone Bombs & BoobyTraps (door-attached traps are handled inside PollLiveDoorsFast + ProcessEvent)
    for (auto& kv : g_sess.liveTraps) {
        TrapSnapshot& prev = kv.second;
        // 1a. Live Nuke / Bomb Script-Guarded Laser Security Interlock (e.g. SP-City_Hall Script2.Enabled & Mover1.bHidden)
        if (prev.hasLaser && prev.laserArmed && prev.active && !prev.tripped && !prev.disarmed && g_fnGetClass) {
            bool disarmedNow = false;
            if (IsValidPtr(prev.laserScriptPtr) && IsReadableRange(prev.laserScriptPtr, 0x28)) {
                const int32_t sNameIdx = ReadInt32(prev.laserScriptPtr, 0x20);
                if (prev.laserScriptNameIdx >= 0 && sNameIdx >= 0 && sNameIdx != prev.laserScriptNameIdx) {
                    disarmedNow = true;
                    prev.laserScriptPtr = nullptr;
                } else {
                    UClass* scls = g_fnGetClass(reinterpret_cast<const UObject*>(prev.laserScriptPtr));
                    if (IsValidPtr(scls)) {
                        const auto& sco = GetClassOffsets(scls);
                        if (!IsActorLive(prev.laserScriptPtr, sco)) {
                            disarmedNow = true;
                        } else if (sco.offScriptEnabled >= 0 && sco.maskScriptEnabled &&
                                   !ReadBoolProp(prev.laserScriptPtr, sco.offScriptEnabled, sco.maskScriptEnabled)) {
                            disarmedNow = true;
                        }
                    }
                }
            }
            if (!disarmedNow && IsValidPtr(prev.laserMeshPtr) && IsReadableRange(prev.laserMeshPtr, 0x28)) {
                const int32_t mNameIdx = ReadInt32(prev.laserMeshPtr, 0x20);
                if (prev.laserMeshNameIdx >= 0 && mNameIdx >= 0 && mNameIdx != prev.laserMeshNameIdx) {
                    disarmedNow = true;
                    prev.laserMeshPtr = nullptr;
                } else {
                    UClass* mcls = g_fnGetClass(reinterpret_cast<const UObject*>(prev.laserMeshPtr));
                    if (IsValidPtr(mcls)) {
                        const auto& mco = GetClassOffsets(mcls);
                        if (!IsActorLive(prev.laserMeshPtr, mco) ||
                            (mco.offHidden >= 0 && mco.maskHidden && ReadBoolProp(prev.laserMeshPtr, mco.offHidden, mco.maskHidden))) {
                            disarmedNow = true;
                        }
                    }
                }
            }
            if (disarmedNow) {
                prev.laserArmed = false;
                const float sx = prev.hasLaserSwitch ? prev.laserSwitchX : prev.x;
                const float sy = prev.hasLaserSwitch ? prev.laserSwitchY : prev.y;
                const float sz = prev.hasLaserSwitch ? prev.laserSwitchZ : prev.z;
                ReplayEvent lev{};
                lev.tMs = tMs;
                lev.type = "laser_disable";
                lev.targetId = prev.id;
                lev.actorId = FindNearestLiveSwatId(sx, sy, sz, 280.0f);
                lev.gadget = "laser";
                lev.x = sx; lev.y = sy; lev.z = sz;
                lev.text = "Laser security disarmed";
                g_sess.arch->events.push_back(std::move(lev));
            }
        }
        if (!prev.active || prev.tripped || prev.disarmed) continue;
        if (!prev.doorId.empty()) continue;
        if (!IsValidPtr(prev.actorPtr) || !g_fnGetClass) continue;

        bool alive = false;
        bool curActive = false;
        if (IsReadableRange(prev.actorPtr, 0x28)) {
            UClass* cls = g_fnGetClass(reinterpret_cast<const UObject*>(prev.actorPtr));
            const int32_t tNameIdx = ReadInt32(prev.actorPtr, 0x20);
            if (IsValidPtr(cls) &&
                SameUe2ObjIdentity(prev.actorPtr, cls, tNameIdx, prev.actorPtr, prev.actorClass, prev.actorNameIdx)) {
                const auto& co = GetClassOffsets(cls);
                alive = IsActorLive(prev.actorPtr, co);
                if (alive) {
                    int32_t leaf = -2;
                    uint8_t zn = 0u;
                    if (ReadActorRegion(prev.actorPtr, co, leaf, zn)) {
                        if (leaf >= 0 || prev.regionLeaf == -2) prev.regionLeaf = leaf;
                        if (leaf >= 0 && zn > 0) prev.regionZone = zn;
                    }
                }
                curActive = alive;
                if (alive && co.offTrapActive >= 0 && co.maskTrapActive) {
                    curActive = ReadBoolProp(prev.actorPtr, co.offTrapActive, co.maskTrapActive);
                }
            } else {
                auto tit = g_sess.trapIdByPtr.find(prev.actorPtr);
                if (tit != g_sess.trapIdByPtr.end() && tit->second == prev.id) g_sess.trapIdByPtr.erase(tit);
                prev.actorPtr = nullptr;
            }
        }
        if (curActive) continue;

        prev.active = false;
        if (alive) UpdateTrapLiveLocation(prev);
        float blastRad = prev.radius;
        uint8_t trapDropOff = 1u;
        std::string blastInst;
        std::string disarmer;
        // Always call DidTrapExplodeNow (populates disarmer for BOTH bombs & traps instead of short-circuiting bombs!)
        const bool exploded = DidTrapExplodeNow(prev, false, false, false, tMs, blastRad, blastInst, disarmer, &trapDropOff);
        if (!exploded && disarmer.empty() && prev.isBomb) {
            disarmer = FindNearestLiveSwatId(prev.x, prev.y, prev.z, 180.0f);
        }
        ReplayEvent ev{};
        ev.tMs = tMs;
        ev.targetId = prev.id;
        ev.actorId = exploded ? blastInst : disarmer;
        ev.gadget = prev.kind;
        ev.text = prev.label;
        ev.x = prev.x; ev.y = prev.y; ev.z = prev.z;
        if (exploded) {
            prev.tripped = true;
            ev.type = "trap_trigger";
            const float rawRad = (prev.kind == "alarm") ? 360.0f
                : ((blastRad >= 20.0f) ? blastRad : (prev.kind == "flash" ? 500.0f : 320.0f));
            const float effRad = (prev.kind == "alarm" || prev.kind == "flash") ? rawRad : EffectiveRwoBlastRadius(rawRad, trapDropOff);
            ev.radius = effRad;
            if (prev.kind != "alarm") {
                AActor* trapIgnore = alive ? prev.actorPtr : nullptr;
                ev.blastPoly = ComputeRwoBlastOcclusionPoly(g_sess.level, trapIgnore,
                                                            {prev.x, prev.y, prev.z}, effRad, 0.0f, 0.0f,
                                                            false, &ev.effZ, &ev.hasEffZ,
                                                            prev.regionZone, prev.regionLeaf);
            }
        } else {
            prev.disarmed = true;
            ev.type = prev.isBomb ? "bomb_defused" : "trap_disarm";
        }
        DisableLinkedZonesForTrap(prev.id, tMs);
        g_sess.arch->events.push_back(std::move(ev));
    }

    // 2. Functional TriggerVolume Hazard / Infrared Zones (ONLY real hazard zones — never SP story checkpoints!)
    for (auto& kv : g_sess.liveZones) {
        ZoneSnapshot& prev = kv.second;
        if (!prev.isHazard) continue;
        if (!IsValidPtr(prev.actorPtr) || !IsReadableRange(prev.actorPtr, 0x28) || !g_fnGetClass) continue;
        UClass* zcls = g_fnGetClass(reinterpret_cast<const UObject*>(prev.actorPtr));
        const int32_t zNameIdx = ReadInt32(prev.actorPtr, 0x20);
        if (!IsValidPtr(zcls) ||
            !SameUe2ObjIdentity(prev.actorPtr, zcls, zNameIdx, prev.actorPtr, prev.actorClass, prev.actorNameIdx)) {
            prev.actorPtr = nullptr;
            continue;
        }
        const auto& zco = GetClassOffsets(zcls);
        if (!IsActorLive(prev.actorPtr, zco)) continue;

        const bool curDisabled = (zco.offTvDisabled >= 0 && zco.maskTvDisabled)
            ? ReadBoolProp(prev.actorPtr, zco.offTvDisabled, zco.maskTvDisabled) : false;
        const bool curTriggered = (zco.offTvAlreadyEntered >= 0 && zco.maskTvAlreadyEntered)
            ? ReadBoolProp(prev.actorPtr, zco.offTvAlreadyEntered, zco.maskTvAlreadyEntered) : prev.triggered;
        const bool curActive = !curDisabled;

        if (!prev.triggered && curTriggered) {
            prev.triggered = true;
            ReplayEvent zev{};
            zev.tMs = tMs;
            zev.type = "trap_trigger";
            zev.targetId = prev.id;
            zev.gadget = "zone";
            zev.text = prev.label;
            zev.x = prev.x; zev.y = prev.y; zev.z = prev.z;
            g_sess.arch->events.push_back(std::move(zev));
        }
        if (prev.active && !curActive) {
            prev.active = false;
            ReplayEvent zev{};
            zev.tMs = tMs;
            zev.type = "zone_disable";
            zev.targetId = prev.id;
            zev.text = prev.label;
            zev.x = prev.x; zev.y = prev.y; zev.z = prev.z;
            g_sess.arch->events.push_back(std::move(zev));
        }
    }
}

static void PollLiveObjectives(AActor* levelInfo, const ClassOffsets& lco, int32_t tMs, bool force) {
    if (!g_sess.arch || !IsValidPtr(levelInfo) || (lco.offGame < 0 && lco.offGRI < 0)) return;
    if (!force && (tMs - g_sess.lastObjPollMs) < 250) return;
    g_sess.lastObjPollMs = tMs;

    UObject* gri = ResolveLiveGRI(levelInfo, lco);
    if (!IsValidPtr(gri) || !g_fnGetClass) return;
    UClass* gcls = g_fnGetClass(gri);
    if (!IsValidPtr(gcls)) return;
    const auto& gco = GetClassOffsets(gcls);
    if (gco.offObjNames < 0 || gco.offObjStatus < 0) return;

    const int32_t timedIdx = (gco.offTimedObjIdx >= 0) ? ReadInt32(gri, gco.offTimedObjIdx) : -1;
    const int32_t specialTime = (gco.offSpecialTime >= 0) ? ReadInt32(gri, gco.offSpecialTime) : 0;

    constexpr int32_t kMaxObjSlots = 30;
    for (int32_t i = 0; i < kMaxObjSlots; ++i) {
        std::string nm = ReadFStringProp(gri, gco.offObjNames + i * static_cast<int32_t>(sizeof(FString)));
        if (nm.empty()) continue;
        const int32_t status = static_cast<int32_t>(ReadByte(gri, gco.offObjStatus + i));
        const bool hidden = (gco.offObjHidden >= 0) ? (ReadByte(gri, gco.offObjHidden + i) != 0) : false;
        const bool isTimed = (timedIdx == i && specialTime > 0);
        const int32_t tSec = isTimed ? specialTime : 0;

        auto it = g_sess.liveObjectives.find(i);
        if (it == g_sess.liveObjectives.end()) {
            ObjectiveSnapshot ob{};
            ob.idx = i;
            ob.name = nm;
            ob.status = status;
            ob.hidden = hidden;
            ob.timed = isTimed;
            ob.timeSec = tSec;
            g_sess.liveObjectives[i] = ob;
            if (force || g_sess.arch->initialObjectives.size() < 30) {
                g_sess.arch->initialObjectives.push_back(ob);
            }
            if (!force && !hidden) {
                ReplayEvent ev{};
                ev.tMs = tMs;
                ev.type = "objective_update";
                ev.objIdx = i;
                ev.objState = (status > 0) ? status : 3;
                ev.text = nm;
                if (tSec > 0) ev.duration = static_cast<float>(tSec);
                g_sess.arch->events.push_back(std::move(ev));
            }
        } else {
            ObjectiveSnapshot& prev = it->second;
            const bool statusChanged = (prev.status != status);
            const bool revealed = (prev.hidden && !hidden);
            const bool timerStarted = (!prev.timed && isTimed);
            if (statusChanged || revealed || timerStarted) {
                ReplayEvent ev{};
                ev.tMs = tMs;
                ev.type = "objective_update";
                ev.objIdx = i;
                ev.objState = statusChanged ? status : 3; // 3 = revealed / timer started
                ev.text = nm;
                if (tSec > 0) ev.duration = static_cast<float>(tSec);
                g_sess.arch->events.push_back(std::move(ev));
            }
            prev.name = nm;
            prev.status = status;
            prev.hidden = hidden;
            prev.timed = isTimed;
            prev.timeSec = tSec;
        }
    }
}

enum class ProjectileSourceKind {
    HandThrow,
    SuicideVest,
    RpgLaunch,
    GlLaunch
};

static bool HasRecentActorEvent(const std::string& actorId, const char* evType, int32_t tMs, int32_t windowMs) {
    if (actorId.empty() || !g_sess.arch) return false;
    const auto& evs = g_sess.arch->events;
    for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
        if (tMs - it->tMs > windowMs) break;
        if (it->tMs - tMs > windowMs) continue;
        if (it->actorId == actorId && it->type == evType) return true;
    }
    return false;
}

static bool IsHandThrownGadgetKind(const std::string& g) noexcept {
    return (g == "flash" || g == "ninebang" || g == "gas" || g == "smoke" ||
            g == "frag" || g == "sting" || g == "lightstick");
}

static void ResolveProjectileKindAndSource(
    AActor* proj, const ClassOffsets& co, AActor* inst, const std::string& throwerId, int32_t tMs,
    std::string& outKind, ProjectileSourceKind& outSource) {
    outKind = co.gadgetKind;
    outSource = ProjectileSourceKind::HandThrow;

    std::string instWepKind;
    std::string instWepClsName;
    if (IsValidPtr(inst) && g_fnGetClass) {
        UClass* icls = g_fnGetClass(reinterpret_cast<const UObject*>(inst));
        if (IsValidPtr(icls)) {
            const auto& ico = GetClassOffsets(icls);
            void* actItem = nullptr;
            if (ico.fnGetActiveItem &&
                CallPtrUFunc(reinterpret_cast<UObject*>(inst), ico.fnGetActiveItem, actItem) &&
                IsValidPtr(actItem)) {
                UClass* wcls = g_fnGetClass(static_cast<const UObject*>(actItem));
                if (IsValidPtr(wcls)) {
                    const auto& wco = GetClassOffsets(wcls);
                    instWepKind = wco.gadgetKind;
                    instWepClsName = wco.className;
                }
            }
        }
    }

    std::string recentFireType;
    if (!throwerId.empty() && g_sess.arch) {
        const auto& evs = g_sess.arch->events;
        for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
            if (tMs - it->tMs > 450) break;
            if (it->actorId != throwerId) continue;
            if (it->type == "suicide_trigger" || it->type == "rpg_fire" ||
                it->type == "gl_fire" || it->type == "gadget_throw") {
                recentFireType = it->type;
                break;
            }
        }
    }

    const bool wasFired = (co.offWasFired >= 0 && co.maskWasFired && ReadBoolProp(proj, co.offWasFired, co.maskWasFired));

    if (instWepKind == "suicide_vest" || recentFireType == "suicide_trigger" || outKind == "suicide_vest") {
        if (ContainsAsciiI(co.className, "RPGGrenadeProjectile") && (instWepKind == "rpg" || recentFireType == "rpg_fire")) {
            outKind = "rpg";
            outSource = ProjectileSourceKind::RpgLaunch;
        } else {
            outKind = "suicide_vest";
            outSource = ProjectileSourceKind::SuicideVest;
        }
        return;
    }

    if (outKind == "rpg" || instWepKind == "rpg" || recentFireType == "rpg_fire") {
        outKind = "rpg";
        outSource = ProjectileSourceKind::RpgLaunch;
        return;
    }

    // FRTE implements AI suspect hand-thrown grenades (EnemySmokeGrenade / EnemyFragGrenade / EnemyStingGrenade /
    // EnemyGasGrenade / EnemyFlashGrenade) as RoundBasedWeapon subclasses that spawn *_HK69 projectiles with
    // bWasFired=true while leaving SwatGrenadeProjectile.Launcher == None (whereas GrenadeLauncherBase always sets Launcher=self!).
    AActor* launcherPtr = (co.offProjLauncher >= 0) ? static_cast<AActor*>(ReadPtr(proj, co.offProjLauncher)) : nullptr;
    if (IsValidPtr(launcherPtr)) {
        if (g_fnGetClass) {
            UClass* lcls = g_fnGetClass(reinterpret_cast<const UObject*>(launcherPtr));
            if (IsValidPtr(lcls) && GetClassOffsets(lcls).gadgetKind == "rpg") {
                outKind = "rpg";
                outSource = ProjectileSourceKind::RpgLaunch;
                return;
            }
        }
        outSource = ProjectileSourceKind::GlLaunch;
        if (outKind == "frag" || outKind == "gl") outKind = "gl_frag";
        return;
    }

    const bool hasLauncherProp = (co.offProjLauncher >= 0);
    const bool isExplicitLauncherProj = ContainsAsciiI(co.className, "_HK69") || outKind == "gl" || outKind == "baton";
    bool holdingHandGrenade = IsHandThrownGadgetKind(instWepKind) ||
        ContainsAsciiI(instWepClsName, "EnemySmoke") || ContainsAsciiI(instWepClsName, "EnemyFrag") ||
        ContainsAsciiI(instWepClsName, "EnemySting") || ContainsAsciiI(instWepClsName, "EnemyGas") ||
        ContainsAsciiI(instWepClsName, "EnemyFlash") || (recentFireType == "gadget_throw");
    if (!holdingHandGrenade && !throwerId.empty() && instWepKind != "gl") {
        auto uit = g_sess.unitLast.find(throwerId);
        if (uit != g_sess.unitLast.end() && !uit->second.weapon.empty()) {
            const std::string& lw = uit->second.weapon;
            if (ContainsAsciiI(lw, "Smoke Grenade") || ContainsAsciiI(lw, "Frag Grenade") ||
                ContainsAsciiI(lw, "Stinger Grenade") || ContainsAsciiI(lw, "CS Gas Grenade") ||
                ContainsAsciiI(lw, "Flashbang")) {
                holdingHandGrenade = true;
            }
        }
    }
    // When SwatGrenadeProjectile.Launcher exists and is nullptr, an Enemy*Grenade / hand-thrower holding a grenade
    // NEVER fired a launcher even if it reuses a *_HK69 projectile class!
    if (holdingHandGrenade && (hasLauncherProp || !isExplicitLauncherProj) &&
        instWepKind != "gl" && recentFireType != "gl_fire") {
        outSource = ProjectileSourceKind::HandThrow;
        return;
    }

    if (instWepKind == "gl" || recentFireType == "gl_fire" ||
        (!hasLauncherProp && (isExplicitLauncherProj || wasFired)) ||
        (hasLauncherProp && outKind == "baton")) {
        outSource = ProjectileSourceKind::GlLaunch;
        if (outKind == "frag" || outKind == "gl") outKind = "gl_frag";
        return;
    }
}

static void ReadProjectileSpecs(AActor* a, const ClassOffsets& co, ProjectileTrack& pt) {
    if (co.offGasRadius >= 0) {
        // CSGasGrenadeProjectile.Radius is UE2 StructProperty FRange { float Min; float Max; }
        const float rMin = ReadFloat(a, co.offGasRadius);
        const float rMax = ReadFloat(a, co.offGasRadius + 4);
        if (rMax >= 40.0f && rMax <= 1600.0f) {
            pt.radius = rMax;
            pt.minRadius = (rMin >= 0.0f && rMin <= rMax) ? rMin : (rMax * 0.2f);
        }
    }
    if (co.offStunRadius >= 0) {
        const float r = ReadFloat(a, co.offStunRadius);
        if (r >= 40.0f && r <= 1600.0f) pt.radius = r;
    }
    if ((pt.kind == "frag" || pt.kind == "gl_frag" || pt.kind == "rpg" || pt.kind == "suicide_vest") && co.offDamageRadius >= 0) {
        // Frag / RPG / SuicideVest have BOTH StingRadius and DamageRadius (for RPG/SuicideVest DamageRadius=1000 > StingRadius=650!)
        const float dr = ReadFloat(a, co.offDamageRadius);
        if (dr >= 40.0f && dr <= 2000.0f) {
            pt.minRadius = dr;
            if (pt.radius < dr) pt.radius = dr;
        }
    }
    if (co.offGasDuration >= 0) {
        const float gd = ReadFloat(a, co.offGasDuration);
        if (gd > 0.5f && gd <= 90.0f) pt.duration = gd;
    }
    if (co.offExpansionTime >= 0) {
        const float ex = ReadFloat(a, co.offExpansionTime);
        if (ex >= 0.5f && ex <= 30.0f) pt.expandSec = ex;
    }
    if (pt.kind == "gas") {
        if (pt.duration <= 0.5f) pt.duration = 18.0f;
        if (pt.radius < 260.0f) pt.radius = 400.0f;
    } else if (pt.kind == "smoke") {
        // Purely visual smoke grenades (FRTE SmokeGrenadeProjectile Radius=(0,0) Duration=0,
        // SAS Mod RedSmokeGrenadeProjectile Radius=(10,40) GasEmissionDuration=5 ExpansionTime=10)
        // use tiny/zero gas-cough logic fields while emitting a large ~280 UU visual smoke cloud for ~20-25s.
        if (pt.radius <= 80.0f || pt.radius == 240.0f) {
            pt.radius = 280.0f;
            pt.minRadius = 60.0f;
            if (pt.duration < 15.0f) pt.duration = 22.0f;
            if (pt.expandSec <= 0.1f || pt.expandSec > 6.0f) pt.expandSec = 4.5f;
        } else {
            if (pt.duration <= 0.5f) pt.duration = 20.0f;
            if (pt.expandSec <= 0.1f) pt.expandSec = 4.0f;
        }
    } else if (pt.kind == "ninebang") {
        pt.duration = 3.6f;
    } else if (pt.kind == "lightstick") {
        // LightstickProjectile::PostBeginPlay() already multiplies GlowLifetime by MPGlowLifetimeMultiplier
        // on non-COOP MP servers (and intentionally leaves it unmultiplied on CO-OP & SP!). Read live GlowLifetime directly!
        const float life = (co.offGlowLifetime >= 0) ? ReadFloat(a, co.offGlowLifetime) : 0.0f;
        if (life >= 5.0f && life <= 3600.0f) {
            pt.duration = life;
        }
    }
    if (co.offFuseTime >= 0) {
        const float ft = ReadFloat(a, co.offFuseTime);
        if (ft >= 0.05f && ft <= 10.0f) pt.fuseSec = ft;
    }
    if (co.offTimeThrown >= 0) {
        const float tt = ReadFloat(a, co.offTimeThrown);
        if (tt > 0.01f) pt.timeThrownSec = tt;
    }
    if (co.offLifeSpan >= 0) {
        const float ls = ReadFloat(a, co.offLifeSpan);
        if (ls >= 0.0f && ls < 1000.0f) pt.initialLifeSpan = ls;
    }
}

static void UpdatePepperBallSpecsFromActor(AActor* a, const ClassOffsets& co, int32_t tMs) {
    bool updated = false;
    if (co.offCloudRadius >= 0) {
        const float r = ReadFloat(a, co.offCloudRadius);
        if (r >= 5.0f && r <= 400.0f) {
            g_sess.cachedPepperBallRad = r;
            updated = true;
        }
    }
    if (co.offCloudDuration >= 0) {
        const float d = ReadFloat(a, co.offCloudDuration);
        if (d >= 0.2f && d <= 30.0f) {
            g_sess.cachedPepperBallDur = d;
            updated = true;
        }
    }
    if (updated && g_sess.arch) {
        // Backfill any pepper_ball event emitted in the last 350ms so even the very first shot of the match is exact
        auto& evs = g_sess.arch->events;
        for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
            if (tMs - it->tMs > 350) break;
            if (it->type == "pepper_ball") {
                it->radius = g_sess.cachedPepperBallRad;
                it->duration = g_sess.cachedPepperBallDur;
            }
        }
    }
}

static std::string ResolvePepperBallShooterId(AActor* ball, const ClassOffsets& co) {
    if (!IsValidPtr(ball) || !g_fnGetClass) return {};
    if (co.offInstigator >= 0) {
        AActor* inst = static_cast<AActor*>(ReadPtr(ball, co.offInstigator));
        std::string uid = LookupActorUnitId(inst);
        if (!uid.empty()) return uid;
    }
    if (co.offOwner >= 0) {
        AActor* ow = static_cast<AActor*>(ReadPtr(ball, co.offOwner));
        if (IsValidPtr(ow)) {
            std::string uid = LookupActorUnitId(ow);
            if (!uid.empty()) return uid;
            UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(ow));
            if (IsValidPtr(ocls)) {
                const auto& oco = GetClassOffsets(ocls);
                if (oco.offOwner >= 0) {
                    AActor* p = static_cast<AActor*>(ReadPtr(ow, oco.offOwner));
                    uid = LookupActorUnitId(p);
                    if (!uid.empty()) return uid;
                }
                if (oco.offInstigator >= 0) {
                    AActor* p = static_cast<AActor*>(ReadPtr(ow, oco.offInstigator));
                    uid = LookupActorUnitId(p);
                    if (!uid.empty()) return uid;
                }
            }
        }
    }
    return {};
}

static void TrackPepperBallImpact(AActor* ball, const ClassOffsets& co, int32_t tMs, bool forceHitNow) {
    if (!g_sess.arch || !g_cfg.recordGadgets || !IsValidPtr(ball)) return;
    UpdatePepperBallSpecsFromActor(ball, co, tMs);

    const FVector loc = ReadVec(ball, co.offLoc);
    if (!std::isfinite(loc.X) || !std::isfinite(loc.Y) || !std::isfinite(loc.Z)) return;

    bool isHit = forceHitNow;
    if (!isHit) {
        if (co.offPhysics >= 0 && ReadByte(ball, co.offPhysics) == 0u) isHit = true;      // PHYS_None (CSBallBase::Hit)
        else if (co.offDrawType >= 0 && ReadByte(ball, co.offDrawType) == 0u) isHit = true; // DT_None (CSBallBase::Hit)
        else if (co.offVel >= 0) {
            const FVector v = ReadVec(ball, co.offVel);
            if (std::isfinite(v.X) && std::isfinite(v.Y) && std::isfinite(v.Z) &&
                (v.X * v.X + v.Y * v.Y + v.Z * v.Z) < 225.0f) {
                isHit = true;
            }
        }
    }

    const int32_t curNameIdx = ReadInt32(ball, 0x20);
    auto& pb = g_sess.pepperBalls[ball];
    if (pb.initialized && pb.actorNameIdx >= 0 && curNameIdx >= 0 && curNameIdx != pb.actorNameIdx) {
        // Exact UE2 Name.Index mismatch -> recycled heap address for a brand-new rapid-fire pepper-ball!
        pb = {};
    }
    if (!pb.initialized) {
        pb.initialized = true;
        pb.firstSeenMs = tMs;
        pb.actorNameIdx = curNameIdx;
        pb.actorId = ResolvePepperBallShooterId(ball, co);
    }
    if (pb.cloudEmitted) {
        // Fallback heuristic when actorNameIdx is unavailable
        const bool movedFar = (std::hypot(loc.X - pb.lastX, loc.Y - pb.lastY) > 20.0f || std::fabs(loc.Z - pb.lastZ) > 20.0f);
        if ((pb.actorNameIdx < 0 || curNameIdx < 0) && (tMs - pb.hitMs) > 600 && (!isHit || movedFar)) {
            pb = {};
            pb.initialized = true;
            pb.firstSeenMs = tMs;
            pb.actorNameIdx = curNameIdx;
            pb.actorId = ResolvePepperBallShooterId(ball, co);
        } else {
            return;
        }
    }

    if (!isHit) {
        pb.lastX = loc.X; pb.lastY = loc.Y; pb.lastZ = loc.Z;
        pb.hasFlightPos = true;
        return;
    }

    pb.cloudEmitted = true;
    pb.hitMs = tMs;
    if (pb.actorId.empty()) pb.actorId = ResolvePepperBallShooterId(ball, co);

    float cloudRad = g_sess.cachedPepperBallRad;
    if (co.offCloudRadius >= 0) {
        const float r = ReadFloat(ball, co.offCloudRadius);
        if (r >= 5.0f && r <= 400.0f) cloudRad = r;
    }
    float cloudDur = g_sess.cachedPepperBallDur;
    if (co.offCloudDuration >= 0) {
        const float d = ReadFloat(ball, co.offCloudDuration);
        if (d >= 0.2f && d <= 30.0f) cloudDur = d;
    }

    FVector fromOrigin{};
    bool hasFrom = false;
    if (pb.hasFlightPos && std::hypot(loc.X - pb.lastX, loc.Y - pb.lastY) >= 4.0f) {
        fromOrigin = {pb.lastX, pb.lastY, pb.lastZ};
        hasFrom = true;
    }

    // Bind & refine the matching pepper_ball fire event's exact 3D impact endpoint (including direct hits on Pawns!)
    bool matchedPendingFire = false;
    if (!pb.actorId.empty()) {
        auto qit = g_sess.pendingPepperFireIdx.find(pb.actorId);
        if (qit != g_sess.pendingPepperFireIdx.end()) {
            auto& q = qit->second;
            while (!q.empty()) {
                const size_t idx = q.front();
                q.pop_front();
                if (idx >= g_sess.arch->events.size()) continue;
                auto& fev = g_sess.arch->events[idx];
                if (fev.type != "pepper_ball") continue;
                if (tMs - fev.tMs > 1500) continue;
                fev.tx = loc.X; fev.ty = loc.Y; fev.tz = loc.Z;
                fev.hasEnd = true;
                fev.radius = cloudRad;
                fev.duration = cloudDur;
                fev.blastPoly.clear(); // Exact wall/door-occluded cloud is carried by the pepper_cloud event below
                if (!hasFrom) {
                    fromOrigin = {fev.x, fev.y, fev.z + 52.0f};
                    hasFrom = true;
                }
                matchedPendingFire = true;
                break;
            }
        }
    }

    FVector cloudCenter = loc;
    std::vector<int32_t> poly = ComputePepperCloudOcclusionPoly(
        g_sess.level, ball, cloudCenter, hasFrom ? &fromOrigin : nullptr, cloudRad);
    pb.lastX = cloudCenter.X; pb.lastY = cloudCenter.Y; pb.lastZ = cloudCenter.Z;

    // If HitWall fired BEFORE SampleWorldTick emitted the pepper_ball fire event (point-blank shot),
    // stash cloud metadata so BuildFireEvent pairs cleanly without drawing a duplicate fallback ring!
    if (!matchedPendingFire && !pb.actorId.empty()) {
        auto& uq = g_sess.recentUnmatchedPepperClouds[pb.actorId];
        while (uq.size() >= 8) uq.pop_front();
        uq.push_back({tMs, cloudCenter.X, cloudCenter.Y, cloudCenter.Z, cloudRad, cloudDur});
    }

    ReplayEvent cev{};
    cev.tMs = tMs;
    cev.type = "pepper_cloud";
    cev.actorId = pb.actorId;
    cev.gadget = "pepper_ball";
    cev.x = cloudCenter.X; cev.y = cloudCenter.Y; cev.z = cloudCenter.Z;
    cev.radius = cloudRad;
    cev.duration = cloudDur;
    cev.blastPoly = std::move(poly);
    g_sess.arch->events.push_back(std::move(cev));

    if (g_sess.pepperBalls.size() > 64) {
        for (auto it = g_sess.pepperBalls.begin(); it != g_sess.pepperBalls.end(); ) {
            if (it->first != ball && it->second.cloudEmitted && (tMs - it->second.hitMs) > 6000) {
                it = g_sess.pepperBalls.erase(it);
            } else {
                ++it;
            }
        }
    }
}

static FVector ComputeLeanedFireOrigin(ULevel* level, AActor* shooter, const ClassOffsets& oco,
                                       const FVector& loc, float eyeH, float fallbackYawDeg) {
    if (!IsValidPtr(shooter) || oco.isSniperPawn) return loc;
    int32_t dir = 0;
    float dist = 0.0f;
    float zDrop = 0.0f;
    bool usedBigLean = false;
    if (oco.offLeanState >= 0) {
        const uint8_t ls = ReadByte(shooter, oco.offLeanState);
        const float la = (oco.offLeanAlpha >= 0) ? ReadFloat(shooter, oco.offLeanAlpha) : 1.0f;
        if ((ls == 1u || ls == 2u) && (!std::isfinite(la) || la > 0.03f)) {
            dir = (ls == 1u) ? -1 : 1;
            const float effA = std::isfinite(la) ? std::clamp(la, 0.0f, 1.0f) : 1.0f;
            dist = 44.0f * effA;
            zDrop = -16.0f * effA; // Exact engine APawn::ApplyLeanAlphaDelta vertical crouch dip during big lean
            usedBigLean = true;
        }
    }
    if (dir == 0 && oco.offLWS >= 0) {
        const uint8_t lws = ReadByte(shooter, oco.offLWS);
        // SwatPlayer.LWS: 1=Lean_Left, 2=Lean_Right, 3=Lean_UnLeft, 4=Lean_UnRight; LWSrollrate is int32 in [-2500, +2500]
        if (lws == 1u || lws == 2u || lws == 3u || lws == 4u) {
            dir = (lws == 1u || lws == 3u) ? -1 : 1;
            float frac = (lws == 1u || lws == 2u) ? 1.0f : 0.0f;
            if (oco.offLwsRollRate >= 0) {
                const int32_t rr = ReadInt32(shooter, oco.offLwsRollRate);
                if (std::abs(rr) <= 4000) {
                    frac = std::clamp(std::fabs(static_cast<float>(rr)) / 2500.0f, 0.0f, 1.0f);
                }
            }
            dist = 14.88f * frac; // Exact engine Q/E small lean lateral shift (|LWSrollrate| / 168.0 = 14.88 UU max)
        }
    }
    if (dir == 0 || dist < 1.0f) return loc;

    float bodyYawDeg = fallbackYawDeg;
    if (usedBigLean) {
        if (oco.offLeanLockedYaw >= 0) {
            // Engine APawn::ApplyLeanAlphaDelta computes lateral peek using Pawn.LeanLockedYaw (never rotated by ServerMove ViewYaw).
            const int32_t lockedYaw = ReadInt32(shooter, oco.offLeanLockedYaw);
            bodyYawDeg = static_cast<float>(lockedYaw & 65535) * (360.0f / 65536.0f);
        } else if (oco.offRot >= 0) {
            const FRotator r = ReadRot(shooter, oco.offRot);
            bodyYawDeg = static_cast<float>(r.Yaw & 65535) * (360.0f / 65536.0f);
        }
    }
    // Note: Q/E small lean (LWS) uses CameraRotation (fallbackYawDeg), NOT lagged Pawn.Rotation!
    const float rad = bodyYawDeg * (3.14159265358979323846f / 180.0f);
    // UE2 Right = (-sin(yaw), cos(yaw)), Left = -Right
    const float rx = -std::sin(rad), ry = std::cos(rad);
    FVector out = {loc.X + rx * static_cast<float>(dir) * dist,
                   loc.Y + ry * static_cast<float>(dir) * dist,
                   loc.Z + zDrop};
    if (IsValidPtr(level) && g_fnSingleLineCheck) {
        const FVector startEye{loc.X, loc.Y, loc.Z + eyeH};
        const FVector endEye{out.X, out.Y, out.Z + eyeH};
        const FVector zeroExt{0.0f, 0.0f, 0.0f};
        FCheckResult hit{};
        hit.Time = 1.0f;
        if (g_fnSingleLineCheck(level, &hit, shooter, &endEye, &startEye, kTraceFlagsStaticWorld, zeroExt) == 0 &&
            hit.Time > 0.0f && hit.Time < 1.0f) {
            const float safeT = std::max(0.0f, hit.Time - 4.0f / dist);
            out.X = loc.X + (out.X - loc.X) * safeT;
            out.Y = loc.Y + (out.Y - loc.Y) * safeT;
            out.Z = loc.Z + (out.Z - loc.Z) * safeT;
        }
    }
    return out;
}

// UE2 HandheldEquipment.Range is declared `var(Firing) config int Range;` across Vanilla/TSS/SEF/FR/FRTE/FRTE2
// (with rare custom mods potentially overriding as float). Always read by verified UProperty class!
static inline float ReadWeaponLiveRange(void* wepPtr, const ClassOffsets& wco,
                                        float minV, float maxV, float fallback) noexcept {
    if (!IsValidPtr(wepPtr) || wco.offWepRange < 0) return fallback;
    if (wco.wepRangeKind == 1u) {
        const float rf = static_cast<float>(ReadInt32(wepPtr, wco.offWepRange));
        if (rf >= minV && rf <= maxV) return rf;
        return fallback;
    }
    if (wco.wepRangeKind == 2u) {
        const float rf = ReadFloat(wepPtr, wco.offWepRange);
        if (std::isfinite(rf) && rf >= minV && rf <= maxV) return rf;
        return fallback;
    }
    const float rf = ReadFloat(wepPtr, wco.offWepRange);
    if (std::isfinite(rf) && rf >= minV && rf <= maxV) return rf;
    const float rif = static_cast<float>(ReadInt32(wepPtr, wco.offWepRange));
    if (rif >= minV && rif <= maxV) return rif;
    return fallback;
}

static ReplayEvent BuildFireEvent(ULevel* level, AActor* shooter, const ClassOffsets& oco,
                                  const std::string& actorId, const FVector& rawLoc, float fallbackYawDeg,
                                  void* wepPtr, const ClassOffsets& wco, const std::string& wepName,
                                  const std::string& effGadget, int32_t tMs,
                                  const FVector* explicitStart = nullptr, const FVector* explicitEnd = nullptr,
                                  std::vector<FVector>* outRawImpacts = nullptr,
                                  const FVector* authoritativeTaserHit = nullptr,
                                  AActor* knownTaserVictim = nullptr,
                                  bool* outPairedEarlyCloud = nullptr) {
    if (outRawImpacts) outRawImpacts->clear();
    if (outPairedEarlyCloud) *outPairedEarlyCloud = false;
    float pitchDeg = 0.0f, yawDeg = fallbackYawDeg, eyeH = 56.0f;
    ReadShooterAim3D(shooter, oco, fallbackYawDeg, pitchDeg, yawDeg, eyeH);
    const FVector loc = ComputeLeanedFireOrigin(level, shooter, oco, rawLoc, eyeH, yawDeg);
    const float kDeg2Rad = 3.14159265358979323846f / 180.0f;
    float yawRad = yawDeg * kDeg2Rad;
    float pitchRad = pitchDeg * kDeg2Rad;

    // When BallisticFire(StartTrace, EndTrace) provides the authoritative 3D launch vector, align pitch/yaw directly to it!
    FVector launchStart{loc.X, loc.Y, loc.Z + eyeH};
    if (explicitStart && explicitEnd &&
        std::isfinite(explicitStart->X) && std::isfinite(explicitStart->Y) && std::isfinite(explicitStart->Z) &&
        std::isfinite(explicitEnd->X) && std::isfinite(explicitEnd->Y) && std::isfinite(explicitEnd->Z)) {
        const float ex = explicitEnd->X - explicitStart->X;
        const float ey = explicitEnd->Y - explicitStart->Y;
        const float ez = explicitEnd->Z - explicitStart->Z;
        const float elen = std::sqrt(ex * ex + ey * ey + ez * ez);
        if (elen >= 4.0f && elen <= 20000.0f) {
            const float eh = std::hypot(ex, ey);
            yawRad = std::atan2(ey, ex);
            pitchRad = std::atan2(ez, std::max(0.001f, eh));
            yawDeg = yawRad * (180.0f / 3.14159265358979323846f);
            if (yawDeg < 0.0f) yawDeg += 360.0f;
            pitchDeg = pitchRad * (180.0f / 3.14159265358979323846f);
            if (std::hypot(explicitStart->X - loc.X, explicitStart->Y - loc.Y) <= 120.0f) {
                launchStart = *explicitStart;
            }
        }
    }

    ReplayEvent fev{};
    fev.tMs = tMs;
    fev.actorId = actorId;
    fev.weapon = wepName;
    fev.x = loc.X; fev.y = loc.Y; fev.z = loc.Z;
    fev.yawDeg = yawDeg;
    fev.pitchDeg = pitchDeg;
    fev.hasYaw = true;

    auto readLiveRange = [&](float minV, float maxV, float fallback) -> float {
        return ReadWeaponLiveRange(wepPtr, wco, minV, maxV, fallback);
    };

    const FVector muzzle{loc.X, loc.Y, loc.Z + eyeH};
    std::string resolvedGadget = effGadget;
    int32_t shotsPerRound = 0;
    if (IsValidPtr(wepPtr) && wco.offWepAmmo >= 0 && g_fnGetClass) {
        UObject* ammoObj = static_cast<UObject*>(ReadPtr(wepPtr, wco.offWepAmmo));
        if (IsValidPtr(ammoObj)) {
            UClass* acls = g_fnGetClass(ammoObj);
            if (IsValidPtr(acls)) {
                const auto& aco = GetClassOffsets(acls);
                if (aco.offShotsPerRound >= 0) {
                    const int32_t spr = ReadInt32(ammoObj, aco.offShotsPerRound);
                    if (spr >= 1 && spr <= 64) shotsPerRound = spr;
                }
                if (resolvedGadget.empty()) {
                    const std::string aclsNm = aco.className;
                    if (ClassInheritsNameI(acls, L"TaserAmmo") || ContainsAsciiI(aclsNm, "Taser") ||
                        ContainsAsciiI(aclsNm, "XREP") || ContainsAsciiI(aclsNm, "StunShotgun") ||
                        ContainsAsciiI(aclsNm, "StunGun")) {
                        resolvedGadget = "taser";
                    }
                }
            }
        }
    }
    const bool isAiShooter = !oco.isSwatPlayer && !oco.isSniperPawn;
    const bool allowDoorPen = WeaponCanPenetrateDoors(wepPtr, wco, resolvedGadget);
    const bool allowGlassPen = WeaponCanShootThroughGlass(wepPtr, wco, resolvedGadget);

    if (resolvedGadget == "pepper_spray") {
        fev.type = "pepper_spray"; fev.gadget = "pepper_spray";
        const float spRange = readLiveRange(40.0f, 5000.0f, 300.0f);
        // Real PepperSpray::TraceFire() tests PointWithinInfiniteCone(..., 2 * GetAimError()):
        // Vanilla/TSS = 28..34 deg (crouch/stand/walk/run), FRTE/FRTE2 = 16 deg (StandingAimError=8.0)!
        float halfConeDeg = 17.0f;
        if (IsValidPtr(wepPtr)) {
            float liveAe = -1.0f;
            if (wco.offAimError >= 0) {
                const float ae = ReadFloat(wepPtr, wco.offAimError);
                if (std::isfinite(ae) && ae >= 1.0f && ae <= 60.0f) liveAe = ae;
            }
            if (liveAe < 0.0f && wco.offStandingAimError >= 0) {
                const float sae = ReadFloat(wepPtr, wco.offStandingAimError);
                if (std::isfinite(sae) && sae >= 1.0f && sae <= 60.0f) liveAe = sae;
            }
            if (liveAe > 0.0f) halfConeDeg = liveAe;
        }
        fev.angleDeg = std::clamp(halfConeDeg * 2.0f, 6.0f, 90.0f);
        fev.duration = 1.2f;
        std::vector<BulletPathNode> tmpPath;
        ComputeTracerPath3D(level, shooter, loc, eyeH, pitchRad, yawRad, spRange, false, tmpPath, fev.tx, fev.ty, fev.tz, false);
        fev.hasEnd = true;
        // 3D pitch & floor/ceiling projection: only clamp full cone radius by center-ray horizHit when pitching steeply
        // (|pitchRad| >= 0.20 rad ≈ 11.5 deg), so level doorframe/edge hits don't shrink the unobstructed half of the spray cone!
        const float horizHit = std::hypot(fev.tx - loc.X, fev.ty - loc.Y);
        const float pitchProj = spRange * std::max(0.12f, std::cos(pitchRad));
        const float effHoriz = (std::fabs(pitchRad) >= 0.20f)
            ? std::max(24.0f, std::min(pitchProj, std::max(24.0f, horizHit)))
            : std::max(24.0f, pitchProj);
        fev.radius = effHoriz;
        const float clampedPitch = std::clamp(pitchRad, -1.35f, 1.35f);
        const float endZ = std::clamp(eyeH + std::tan(clampedPitch) * effHoriz, -48.0f, 60.0f);
        const float coneHalfRad = (fev.angleDeg * 0.5f) * kDeg2Rad;
        fev.blastPoly = ComputeBlastOcclusionPoly(level, shooter, loc, effHoriz, eyeH, endZ,
                                                  false, false, false, nullptr, nullptr,
                                                  true, yawRad, coneHalfRad);
    } else if (resolvedGadget == "pepper_ball") {
        fev.type = "pepper_ball"; fev.gadget = "pepper_ball";
        fev.radius = g_sess.cachedPepperBallRad;
        fev.duration = g_sess.cachedPepperBallDur;
        // Pair immediately if CSBallBase::HitWall fired before SampleWorldTick detected this shot (point-blank hit)!
        bool pairedEarlyCloud = false;
        if (!actorId.empty()) {
            auto uqIt = g_sess.recentUnmatchedPepperClouds.find(actorId);
            if (uqIt != g_sess.recentUnmatchedPepperClouds.end()) {
                auto& uq = uqIt->second;
                while (!uq.empty() && (tMs - uq.front().tMs) > 250) uq.pop_front();
                if (!uq.empty() && std::abs(tMs - uq.front().tMs) <= 250) {
                    const auto uc = uq.front();
                    uq.pop_front();
                    fev.tx = uc.x; fev.ty = uc.y; fev.tz = uc.z;
                    fev.radius = uc.rad;
                    fev.duration = uc.dur;
                    fev.blastPoly.clear();
                    fev.hasEnd = true;
                    pairedEarlyCloud = true;
                    if (outPairedEarlyCloud) *outPairedEarlyCloud = true;
                }
            }
        }
        if (!pairedEarlyCloud) {
            const float pbRange = readLiveRange(60.0f, 100000.0f, 4000.0f);
            float muzzleVel = 4000.0f;
            if (IsValidPtr(wepPtr) && wco.offMuzzleVelocity >= 0) {
                const float mv = ReadFloat(wepPtr, wco.offMuzzleVelocity);
                if (mv >= 200.0f && mv <= 100000.0f) muzzleVel = mv;
            }
            const float cp = std::cos(pitchRad);
            ComputeBallisticArc3D(level, shooter, launchStart,
                                  cp * std::cos(yawRad), cp * std::sin(yawRad), std::sin(pitchRad),
                                  muzzleVel, pbRange, fev.tx, fev.ty, fev.tz);
            fev.hasEnd = true;
            FVector fbCenter{fev.tx, fev.ty, fev.tz};
            fev.blastPoly = ComputePepperCloudOcclusionPoly(level, shooter, fbCenter, &launchStart, fev.radius);
            fev.tx = fbCenter.X; fev.ty = fbCenter.Y; fev.tz = fbCenter.Z;
        }
    } else if (resolvedGadget == "taser") {
        fev.type = "taser"; fev.gadget = "taser";
        g_sess.lastTaserFireMs[actorId] = tMs;
        // Real engine Taser/Stingray/X12SG Range spans 336 (Vanilla/TSS), 457 (BTLA), 560 (FR), 1000/2000/4000 (FRTE/FRTE2)!
        const float tRange = readLiveRange(40.0f, 100000.0f, 336.0f);
        fev.radius = tRange;
        FVector liveProbeHit{};
        const FVector* effTaserHit = authoritativeTaserHit;
        AActor* effTaserVictim = knownTaserVictim;
        if (!effTaserHit && wco.isTaserClass && IsValidPtr(wepPtr)) {
            TaserProbeSnap liveSnaps[kMaxTaserProbeSnaps];
            const int nLive = ReadTaserProbesSnapshot(wepPtr, wco, liveSnaps);
            const float cp = std::cos(pitchRad);
            const float ax = cp * std::cos(yawRad), ay = cp * std::sin(yawRad), az = std::sin(pitchRad);
            float bestDot = 0.70f;
            for (int pi = 0; pi < nLive; ++pi) {
                if (!liveSnaps[pi].valid) continue;
                const FVector& tl = liveSnaps[pi].targetLoc;
                if (std::fabs(tl.X) < 0.05f && std::fabs(tl.Y) < 0.05f && std::fabs(tl.Z) < 0.05f) continue;
                const float dx = tl.X - muzzle.X, dy = tl.Y - muzzle.Y, dz = tl.Z - muzzle.Z;
                const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (d < 4.0f || d > tRange + 120.0f) continue;
                const float dot = (dx * ax + dy * ay + dz * az) / d;
                if (dot > bestDot) {
                    bestDot = dot;
                    liveProbeHit = tl;
                    effTaserHit = &liveProbeHit;
                    if (!effTaserVictim && IsValidPtr(liveSnaps[pi].victim)) effTaserVictim = liveSnaps[pi].victim;
                }
            }
        }
        if (!effTaserHit && !wco.isTaserClass) {
            // Custom non-Taser mod weapon classified as stun gun: prefer authoritative first Ammo impact (no penetration!)
            std::vector<BulletPathNode> tmpPath;
            if (TryBuildBulletPathFromAmmoImpacts(level, actorId, wepPtr, wco.isShotgun, false,
                                                  muzzle, pitchRad, yawRad,
                                                  tmpPath, fev.tx, fev.ty, fev.tz, false, outRawImpacts,
                                                  shotsPerRound, isAiShooter) &&
                tmpPath.size() >= 2) {
                fev.tx = tmpPath[1].x;
                fev.ty = tmpPath[1].y;
                fev.tz = tmpPath[1].z;
                fev.bulletPath.clear();
                fev.hasEnd = true;
                return fev;
            }
        }
        ComputeTaserPath3D(level, shooter, actorId, loc, eyeH, pitchRad, yawRad, tRange,
                           effTaserHit, effTaserVictim, fev.tx, fev.ty, fev.tz);
        fev.bulletPath.clear();
        fev.hasEnd = true;
    } else if (resolvedGadget == "rpg") {
        fev.type = "rpg_fire"; fev.gadget = "rpg";
        const float rpgRange = readLiveRange(100.0f, 100000.0f, 4000.0f);
        std::vector<BulletPathNode> tmpPath;
        ComputeTracerPath3D(level, shooter, loc, eyeH, pitchRad, yawRad, rpgRange, false, tmpPath, fev.tx, fev.ty, fev.tz, true, actorId);
        fev.hasEnd = true;
    } else if (resolvedGadget == "suicide_vest") {
        fev.type = "suicide_trigger"; fev.gadget = "suicide_vest";
        fev.radius = readLiveRange(60.0f, 5000.0f, 250.0f);
    } else if (resolvedGadget == "gl") {
        fev.type = "gl_fire"; fev.gadget = "gl";
        const float glRange = readLiveRange(100.0f, 100000.0f, 3000.0f);
        float muzzleVel = 3000.0f;
        if (IsValidPtr(wepPtr) && wco.offMuzzleVelocity >= 0) {
            const float mv = ReadFloat(wepPtr, wco.offMuzzleVelocity);
            if (mv >= 200.0f && mv <= 100000.0f) muzzleVel = mv;
        }
        const float cp = std::cos(pitchRad);
        ComputeBallisticArc3D(level, shooter, launchStart,
                              cp * std::cos(yawRad), cp * std::sin(yawRad), std::sin(pitchRad),
                              muzzleVel, glRange, fev.tx, fev.ty, fev.tz);
        fev.hasEnd = true;
    } else if (IsHandThrownGadgetKind(resolvedGadget)) {
        // FRTE EnemySmokeGrenade / EnemyFragGrenade / EnemyStingGrenade / EnemyGasGrenade / EnemyFlashGrenade
        // extend RoundBasedWeapon -> emit clean gadget_throw instead of a bogus gunshot tracer!
        if (!HasRecentActorEvent(actorId, "gadget_throw", tMs, 450)) {
            fev.type = "gadget_throw";
            fev.gadget = resolvedGadget;
            fev.hasYaw = false;
            fev.hasEnd = false;
        }
    } else if (resolvedGadget == "breach") {
        fev.type = "fire"; fev.gadget = "breach";
        // Vanilla/TSS BreachingSG Range=82; FR&BFHLR/FRTE/FRTE2/BTLA BreachingSG Range=4000!
        const float brRange = readLiveRange(40.0f, 100000.0f, 220.0f);
        if (!TryBuildBulletPathFromAmmoImpacts(level, actorId, wepPtr, true, false, muzzle, pitchRad, yawRad,
                                               fev.bulletPath, fev.tx, fev.ty, fev.tz, false, outRawImpacts,
                                               shotsPerRound, isAiShooter)) {
            ComputeTracerPath3D(level, shooter, loc, eyeH, pitchRad, yawRad, brRange, false,
                                fev.bulletPath, fev.tx, fev.ty, fev.tz, allowGlassPen, actorId);
        }
        fev.hasEnd = true;
    } else {
        const bool isSniper = (oco.isSniperPawn || wco.isSniperRifle || resolvedGadget == "sniper");
        fev.type = "fire";
        if (isSniper) fev.gadget = "sniper";
        // Covers Vanilla/TSS (1536..4000), FRTE HK33 (10000), SSF (16000..32000), 11-99/Remake (40000..90000)
        const float wRange = readLiveRange(20.0f, 100000.0f, isSniper ? 4500.0f : 2200.0f);
        const bool fromAmmo = TryBuildBulletPathFromAmmoImpacts(level, actorId, wepPtr, wco.isShotgun, allowDoorPen,
                                                                muzzle, pitchRad, yawRad,
                                                                fev.bulletPath, fev.tx, fev.ty, fev.tz, isSniper, outRawImpacts,
                                                                shotsPerRound, isAiShooter);
        if (!fromAmmo) {
            ComputeTracerPath3D(level, shooter, loc, eyeH, pitchRad, yawRad, wRange, allowDoorPen,
                                fev.bulletPath, fev.tx, fev.ty, fev.tz, allowGlassPen, actorId);
        } else if (isSniper && fev.bulletPath.size() >= 2) {
            // Re-sync sniper fire yaw/pitch directly to the authoritative engine impact ray!
            const float dx = fev.bulletPath[1].x - muzzle.X;
            const float dy = fev.bulletPath[1].y - muzzle.Y;
            const float dz = fev.bulletPath[1].z - muzzle.Z;
            const float hxy = std::hypot(dx, dy);
            if (hxy > 1.0f || std::fabs(dz) > 1.0f) {
                float ny = std::atan2(dy, dx) * (180.0f / 3.14159265358979323846f);
                if (ny < 0.0f) ny += 360.0f;
                fev.yawDeg = ny;
                fev.pitchDeg = std::atan2(dz, std::max(0.001f, hxy)) * (180.0f / 3.14159265358979323846f);
            }
        }
        // Only serialize multi-hop bpath when penetration or ricochet occurred (keeps JSON tiny for normal single-segment shots!)
        if (fev.bulletPath.size() <= 2) {
            fev.bulletPath.clear();
        }
        fev.hasEnd = true;
    }
    return fev;
}

static void RecordNonLethalShotIfNeeded(int32_t tMs, const std::string& shooterId,
                                        void* wepPtr, const ClassOffsets& wco,
                                        const std::string& wepName, const std::string& fireGadget,
                                        const ReplayEvent& fev, const std::vector<FVector>& rawImpacts,
                                        const std::string& ammoClsName = {}, const std::string& ammoFriendly = {}) {
    if (fev.type.empty()) return;
    if (fev.type == "gl_fire" || fev.type == "rpg_fire" || fireGadget == "gl" || fireGadget == "rpg") {
        // Trigger high-rate projectile discovery & tracking for launched GL/RPG & 1st-bounce TripleBaton splits
        // across BOTH ProcessEvent(BallisticFire) AND state-diff SampleWorldTick paths!
        if (g_sess.forceProjDiscoverTicks < 8) g_sess.forceProjDiscoverTicks = 8;
        g_sess.fastProjBurstUntilQpc = QpcNow() + static_cast<int64_t>(g_qpcFreq) * 2;
    }

    std::string aCls = ammoClsName;
    std::string aFriendly = ammoFriendly;
    if (aCls.empty() && IsValidPtr(wepPtr) && wco.offWepAmmo >= 0 && g_fnGetClass) {
        UObject* ammoObj = static_cast<UObject*>(ReadPtr(wepPtr, wco.offWepAmmo));
        if (IsValidPtr(ammoObj)) {
            UClass* ac = g_fnGetClass(ammoObj);
            if (IsValidPtr(ac)) aCls = GetClassNameUtf8(ac);
            aFriendly = FriendlyEquipmentName(ammoObj);
        }
    }

    const bool isPb = (fev.type == "pepper_ball");
    const bool isBatonShot =
        (fireGadget == "baton") ||
        (fev.type == "gl_fire" &&
         (ContainsAsciiI(aCls, "Baton") || ContainsAsciiI(aCls, "Rubber") ||
          ContainsAsciiI(aFriendly, "Baton") || ContainsAsciiI(aFriendly, "Rubber") ||
          aFriendly.find("\xE6\xA9\xA1\xE8\x83\xB6") != std::string::npos));
    const bool runtimeLL =
        (!isBatonShot && !isPb && fireGadget != "taser" && fireGadget != "pepper_spray" &&
         fireGadget != "gl" && fireGadget != "sniper" &&
         IsValidPtr(wepPtr) && wco.offWepIsLessLethal >= 0 && wco.maskWepIsLessLethal &&
         ReadBoolProp(wepPtr, wco.offWepIsLessLethal, wco.maskWepIsLessLethal));
    const bool isBeanbagShot =
        !isBatonShot && !isPb && fireGadget != "taser" && fireGadget != "pepper_spray" &&
        fireGadget != "gl" && fireGadget != "sniper" &&
        (wco.isBeanbagWeapon || runtimeLL ||
         ContainsAsciiI(wepName, "Beanbag") || ContainsAsciiI(wepName, "Less Lethal") ||
         ContainsAsciiI(wepName, "Less-Lethal") ||
         wepName.find("\xE8\xB1\x86\xE8\xA2\x8B") != std::string::npos ||
         wepName.find("\xE4\xBD\x8E\xE8\x87\xB4\xE5\x91\xBD") != std::string::npos ||
         wepName.find("\xE9\x9D\x9E\xE8\x87\xB4\xE5\x91\xBD") != std::string::npos ||
         ContainsAsciiI(aCls, "Beanbag") || ContainsAsciiI(aCls, "LessLethal") ||
         aFriendly.find("\xE8\xB1\x86\xE8\xA2\x8B") != std::string::npos);
    if (!isBeanbagShot && !isBatonShot) return;

    while (!g_sess.recentNlShots.empty() && (tMs - g_sess.recentNlShots.front().tMs) > 2200) {
        g_sess.recentNlShots.erase(g_sess.recentNlShots.begin());
    }
    if (g_sess.recentNlShots.size() >= 64) return;

    ActiveSession::RecentNonLethalShot rec{};
    rec.tMs = tMs;
    rec.kind = static_cast<uint8_t>(isBatonShot ? 2u : 1u);
    rec.shooterId = shooterId;
    rec.weapon = wepName;
    rec.ox = (!fev.bulletPath.empty()) ? fev.bulletPath[0].x : fev.x;
    rec.oy = (!fev.bulletPath.empty()) ? fev.bulletPath[0].y : fev.y;
    rec.oz = (!fev.bulletPath.empty()) ? fev.bulletPath[0].z : (fev.z + 48.0f);
    rec.ex = fev.tx;
    rec.ey = fev.ty;
    rec.ez = fev.tz;
    rec.hasEnd = fev.hasEnd;
    constexpr float kDeg2Rad = 3.14159265358979323846f / 180.0f;
    const float yr = fev.yawDeg * kDeg2Rad;
    const float pr = fev.pitchDeg * kDeg2Rad;
    const float cp = std::cos(pr);
    rec.dirX = cp * std::cos(yr);
    rec.dirY = cp * std::sin(yr);
    rec.dirZ = std::sin(pr);
    rec.maxRange = ReadWeaponLiveRange(wepPtr, wco, 200.0f, 100000.0f, 2200.0f);
    rec.impactPts.reserve(std::min<size_t>(16, rawImpacts.size() + fev.bulletPath.size()));
    for (const auto& pt : rawImpacts) {
        if (rec.impactPts.size() >= 16) break;
        rec.impactPts.push_back(pt);
    }
    for (size_t bi = 1; bi < fev.bulletPath.size() && rec.impactPts.size() < 16; ++bi) {
        const auto& bn = fev.bulletPath[bi];
        bool dup = false;
        for (const auto& ep : rec.impactPts) {
            if (std::fabs(ep.X - bn.x) < 4.0f && std::fabs(ep.Y - bn.y) < 4.0f && std::fabs(ep.Z - bn.z) < 4.0f) {
                dup = true; break;
            }
        }
        if (!dup) rec.impactPts.push_back({bn.x, bn.y, bn.z});
    }
    g_sess.recentNlShots.push_back(std::move(rec));
}

static bool HasProjectileDetonatedNow(const ProjectileTrack& pt, AActor* a, const ClassOffsets& co, int32_t tMs) {
    if (pt.kind == "lightstick" || pt.kind == "baton") return false;
    // 1. CS Gas sets DetonatedTime = Level.TimeSeconds on detonation
    if (co.offDetonatedTime >= 0 && ReadFloat(a, co.offDetonatedTime) > 0.01f) return true;
    // 2. Flashbang / Ninebang keep the spent canister visible on the floor and set Actor.LifeSpan = 180.0 on Detonated()!
    if (co.offLifeSpan >= 0 && pt.initialLifeSpan <= 0.01f && ReadFloat(a, co.offLifeSpan) > 0.01f) return true;
    // 3. FuseTime expiry against LevelInfo.TimeSeconds (use QPC fallback ONLY when engine clocks are unavailable!)
    if (pt.fuseSec > 0.05f) {
        if (pt.timeThrownSec > 0.01f && g_sess.lastLevelTimeSec > 0.01f) {
            if (g_sess.lastLevelTimeSec >= (pt.timeThrownSec + pt.fuseSec)) {
                return true;
            }
        } else if ((tMs - pt.startMs) >= static_cast<int32_t>(pt.fuseSec * 1000.0f + 90.0f)) {
            return true;
        }
    }
    // 4. Impact / Stinger / Frag / RPG / SuicideVest hides projectile on Detonated()
    const bool isHidden = (co.offHidden >= 0 && co.maskHidden && ReadBoolProp(a, co.offHidden, co.maskHidden));
    const int32_t minHideAge = (pt.kind == "rpg" || pt.kind == "suicide_vest") ? 0 : 180;
    if (isHidden && (tMs - pt.startMs) >= minHideAge) return true;
    return false;
}

static void EmitProjectileDetonation(ProjectileTrack& pt, ULevel* level, AActor* projActor, const FVector& loc, int32_t tMs) {
    if (pt.detonateMs >= 0) return;
    pt.detonateMs = tMs;
    pt.detX = loc.X; pt.detY = loc.Y; pt.detZ = loc.Z;
    pt.active = false;
    if (pt.path.empty() ||
        std::hypot(pt.path.back().x - loc.X, pt.path.back().y - loc.Y) >= 2.0f ||
        std::fabs(pt.path.back().z - loc.Z) >= 2.0f) {
        pt.path.push_back({tMs, loc.X, loc.Y, loc.Z});
    }
    ReplayEvent dev{};
    dev.tMs = tMs;
    dev.type = "grenade_detonate";
    dev.actorId = pt.throwerId;
    dev.gadget = pt.kind;
    dev.x = loc.X; dev.y = loc.Y; dev.z = loc.Z;
    dev.radius = pt.radius;
    dev.minRadius = pt.minRadius;
    dev.expandSec = pt.expandSec;
    dev.duration = pt.duration;
    float sz = 6.0f, ez = 66.0f;
    CalibratedBlastZOffsets(pt.kind, sz, ez);
    const bool isCloud = (pt.kind == "gas" || pt.kind == "smoke");
    // Exact 7-version engine LOS parity verified directly from SwatEquipment.u & Engine.dll:
    // - CSGasGrenadeProjectile ALWAYS uses RadiusActors + (SameZone || FastTrace) -> BSP walls & dynamic doors only.
    // - Flashbang / Ninebang:
    //   * Vanilla / TSS (ContentExpansion) / SAS Mod (g_flashUsesIndoorRadius == false):
    //     ALWAYS uses VisibleCollidingActors (0x0086: StaticMesh counters/tables/desks BLOCK flash to Pawns!).
    //   * FR&BFHLR / SEF_FR / SEF-FRTE / FRTE2 (g_flashUsesIndoorRadius == true):
    //     Tests FastTrace(Location, Location + (0,0,600)): indoors uses RadiusActors + (SameZone || FastTrace)
    //     (same-zone furniture bypassed; adjacent rooms still trace FastTrace(0x0286); closed ZonePortal doors block!),
    //     outdoors uses VisibleCollidingActors (0x0086).
    // - Stinger / Frag / RPG / SuicideVest ALWAYS use VisibleCollidingActors (0x0086) from Grenade.Location to Pawn.Location.
    if (g_flashUsesIndoorRadius && (pt.kind == "flash" || pt.kind == "ninebang")) {
        bool indoorCeiling = false;
        if (g_fnSingleLineCheck && IsValidPtr(level)) {
            const FVector ceilStart{loc.X, loc.Y, loc.Z + 4.0f};
            const FVector ceilEnd{loc.X, loc.Y, loc.Z + 600.0f};
            const FVector zeroExt{0.0f, 0.0f, 0.0f};
            FCheckResult ch{};
            ch.Time = 1.0f;
            if (g_fnSingleLineCheck(level, &ch, projActor, &ceilEnd, &ceilStart, kTraceFlagsFastTrace, zeroExt) == 0 && ch.Time < 1.0f) {
                indoorCeiling = true;
            }
        }
        if (indoorCeiling) {
            dev.blastPoly = ComputeRwoBlastOcclusionPoly(level, projActor, loc, pt.radius, 0.0f, 66.0f, true,
                                                         &dev.effZ, &dev.hasEffZ, pt.regionZone, pt.regionLeaf);
            g_sess.arch->events.push_back(std::move(dev));
            return;
        }
    }
    dev.blastPoly = ComputeBlastOcclusionPoly(level, projActor, loc, pt.radius, sz, ez, isCloud, isCloud, !isCloud,
                                              &dev.effZ, &dev.hasEffZ);
    g_sess.arch->events.push_back(std::move(dev));
}

static void TrySettleLightstick(ProjectileTrack& pt, AActor* a, const ClassOffsets& co, const FVector& loc, int32_t tMs) {
    if (pt.kind != "lightstick" || pt.detonateMs >= 0) return;
    const int32_t ageMs = tMs - pt.startMs;
    if (ageMs < 400) return;
    bool settled = (ageMs >= 1500);
    if (!settled && co.offVel >= 0 && IsValidPtr(a)) {
        const FVector vel = ReadVec(a, co.offVel);
        if (std::isfinite(vel.X) && std::isfinite(vel.Y) && std::isfinite(vel.Z)) {
            if (std::fabs(vel.Z) < 12.0f && std::hypot(vel.X, vel.Y) < 28.0f) {
                settled = true;
            }
        }
    }
    if (settled) {
        if (pt.path.empty() ||
            std::hypot(pt.path.back().x - loc.X, pt.path.back().y - loc.Y) >= 1.5f ||
            std::fabs(pt.path.back().z - loc.Z) >= 1.5f) {
            pt.path.push_back({tMs, loc.X, loc.Y, loc.Z});
        }
        pt.detonateMs = tMs;
        pt.detX = loc.X; pt.detY = loc.Y; pt.detZ = loc.Z;
        // Keep pt.active = true for lightsticks so SampleWorldTick keeps tracking real floor kicks/blasts
        // (with a 10 UU jitter filter + pre-move anchor) while PollActiveProjectilesFast skips settled sticks.
    }
}

// TripleBatonProjectile (HK69/Arwen37 rubber baton) never explodes — it bounces BounceCount times
// (splitting into 3 projectiles on its 1st bounce) then disables HitWall/Touch and sets LifeSpan = 3.0.
// Settle cleanly at its final resting/impact position without emitting a bogus grenade_detonate blast!
static void TrySettleBaton(ProjectileTrack& pt, AActor* a, const ClassOffsets& co, const FVector& loc, int32_t tMs) {
    if (pt.kind != "baton" || pt.detonateMs >= 0) return;
    const int32_t ageMs = tMs - pt.startMs;
    bool settled = (ageMs >= 4000);
    if (!settled && co.offBounceCount >= 0 && IsValidPtr(a)) {
        const int32_t bc = ReadInt32(a, co.offBounceCount);
        if (bc <= 0) settled = true;
    }
    if (!settled && co.offLifeSpan >= 0 && pt.initialLifeSpan <= 0.01f && IsValidPtr(a)) {
        if (ReadFloat(a, co.offLifeSpan) > 0.01f) settled = true;
    }
    if (!settled && ageMs >= 160 && co.offVel >= 0 && IsValidPtr(a)) {
        const FVector vel = ReadVec(a, co.offVel);
        if (std::isfinite(vel.X) && std::isfinite(vel.Y) && std::isfinite(vel.Z)) {
            if (std::fabs(vel.Z) < 18.0f && std::hypot(vel.X, vel.Y) < 35.0f) {
                settled = true;
            }
        }
    }
    if (settled) {
        if (pt.path.empty() ||
            std::hypot(pt.path.back().x - loc.X, pt.path.back().y - loc.Y) >= 1.5f ||
            std::fabs(pt.path.back().z - loc.Z) >= 1.5f) {
            pt.path.push_back({tMs, loc.X, loc.Y, loc.Z});
        }
        pt.detonateMs = tMs;
        pt.detX = loc.X; pt.detY = loc.Y; pt.detZ = loc.Z;
        pt.active = false;
    }
}

static bool IsRecycledProjectilePtr(const ProjectileTrack& pt, AActor* a, const ClassOffsets& co, const FVector& loc, int32_t tMs) {
    // Check exact UE2 object identity (UObject::Name.Index) FIRST!
    // Must precede kind comparison because ResolveProjectileKindAndSource can specialize co.gadgetKind
    // (e.g. "frag"/"gl" -> "gl_frag", or "suicide_vest" -> "rpg") on the EXACT same live projectile instance!
    const int32_t curNameIdx = ReadInt32(a, 0x20);
    if (pt.actorNameIdx >= 0 && curNameIdx >= 0) {
        return (curNameIdx != pt.actorNameIdx);
    }
    const bool kindCompat = (pt.kind == co.gadgetKind) ||
                            (pt.kind == "gl_frag" && (co.gadgetKind == "frag" || co.gadgetKind == "gl")) ||
                            (pt.kind == "rpg" && co.gadgetKind == "suicide_vest");
    if (!kindCompat) return true;
    if (!pt.active && pt.detonateMs < 0) return true;
    // Fallback spent-state checks when actorNameIdx is unavailable
    if (pt.kind == "baton") {
        if (pt.detonateMs >= 0) {
            const bool spentBounce = (co.offBounceCount >= 0 && ReadInt32(a, co.offBounceCount) <= 0);
            const bool spentLife = (co.offLifeSpan >= 0 && pt.initialLifeSpan <= 0.01f && ReadFloat(a, co.offLifeSpan) > 0.01f);
            if (spentBounce || spentLife) return false;
        }
    }
    if (pt.detonateMs >= 0) {
        if (co.offHidden >= 0 && co.maskHidden && ReadBoolProp(a, co.offHidden, co.maskHidden)) return false;
        if (co.offDetonatedTime >= 0 && ReadFloat(a, co.offDetonatedTime) > 0.01f) return false;
        if (co.offLifeSpan >= 0 && pt.initialLifeSpan <= 0.01f && ReadFloat(a, co.offLifeSpan) > 0.01f) return false;
    }
    if (pt.kind != "lightstick" && pt.detonateMs >= 0 && (tMs - pt.detonateMs) > 400) {
        if (co.offTimeThrown >= 0) {
            const float tt = ReadFloat(a, co.offTimeThrown);
            if (tt > 0.01f && pt.timeThrownSec > 0.01f) {
                return (std::fabs(tt - pt.timeThrownSec) > 0.1f);
            }
        }
        if (std::hypot(loc.X - pt.detX, loc.Y - pt.detY) > 45.0f || std::fabs(loc.Z - pt.detZ) > 45.0f) {
            return true;
        }
    }
    return false;
}

static void PollActiveProjectilesFast(int32_t tMs) {
    if (!g_sess.arch || !g_sess.clockAnchored || !g_cfg.recordGadgets) return;
    for (size_t pidx = 0; pidx < g_sess.arch->projectiles.size(); ++pidx) {
        auto& pt = g_sess.arch->projectiles[pidx];
        if (!pt.active || pt.detonateMs >= 0 || !IsValidPtr(pt.actorPtr)) continue;
        if (!IsReadableRange(pt.actorPtr, 64) || !g_fnGetClass) continue;
        UClass* cls = g_fnGetClass(reinterpret_cast<const UObject*>(pt.actorPtr));
        if (!IsValidPtr(cls)) continue;
        const auto& co = GetClassOffsets(cls);
        const int32_t curNameIdx = ReadInt32(pt.actorPtr, 0x20);
        const bool recycledNow = !co.isProjectile ||
                                 (pt.actorNameIdx >= 0 && curNameIdx >= 0 && curNameIdx != pt.actorNameIdx);

        if (recycledNow || !IsActorLive(pt.actorPtr, co)) {
            AActor* deadPtr = pt.actorPtr;
            pt.active = false;
            pt.actorPtr = nullptr;
            auto mit = g_sess.projByPtr.find(deadPtr);
            if (mit != g_sess.projByPtr.end() && mit->second == pidx) g_sess.projByPtr.erase(mit);
            const int32_t ageMs = tMs - pt.startMs;
            const int32_t minDetAge = (pt.kind == "suicide_vest" || pt.kind == "rpg") ? 0 : 150;
            if (pt.kind == "baton") {
                if (pt.detonateMs < 0 && !pt.path.empty()) {
                    const auto& lastPt = pt.path.back();
                    pt.detonateMs = tMs;
                    pt.detX = lastPt.x; pt.detY = lastPt.y; pt.detZ = lastPt.z;
                }
            } else if (pt.kind != "lightstick" && !pt.path.empty() && ageMs >= minDetAge && ageMs <= 8000) {
                const auto& lastPt = pt.path.back();
                EmitProjectileDetonation(pt, g_sess.level, nullptr, {lastPt.x, lastPt.y, lastPt.z}, tMs);
            }
            continue;
        }

        const FVector loc = ReadVec(pt.actorPtr, co.offLoc);
        if (!std::isfinite(loc.X) || !std::isfinite(loc.Y) || !std::isfinite(loc.Z)) continue;
        {
            int32_t pleaf = -2; uint8_t pzn = 0u;
            if (ReadActorRegion(pt.actorPtr, co, pleaf, pzn)) {
                if (pleaf >= 0 || pt.regionLeaf == -2) pt.regionLeaf = pleaf;
                if (pleaf >= 0 && pzn > 0) pt.regionZone = pzn;
            }
        }
        if (pt.path.empty() ||
            std::hypot(pt.path.back().x - loc.X, pt.path.back().y - loc.Y) >= 4.0f ||
            std::fabs(pt.path.back().z - loc.Z) >= 4.0f) {
            pt.path.push_back({tMs, loc.X, loc.Y, loc.Z});
        }
        if (pt.kind == "lightstick") {
            TrySettleLightstick(pt, pt.actorPtr, co, loc, tMs);
        } else if (pt.kind == "baton") {
            TrySettleBaton(pt, pt.actorPtr, co, loc, tMs);
        } else if (HasProjectileDetonatedNow(pt, pt.actorPtr, co, tMs)) {
            EmitProjectileDetonation(pt, g_sess.level, pt.actorPtr, loc, tMs);
        }
    }
}

static bool IsMoverInSkyZone(AActor* a, const ClassOffsets& co) noexcept {
    if (!IsValidPtr(a) || co.offRegion < 0 || !g_fnGetClass) return false;
    void* zone = ReadPtr(a, co.offRegion);
    if (!IsValidPtr(zone)) return false;
    UClass* zcls = g_fnGetClass(reinterpret_cast<const UObject*>(zone));
    return IsValidPtr(zcls) && ClassInheritsNameI(zcls, L"SkyZoneInfo");
}

static bool ExtractRecorderMoverSnapshot(AActor* a, UClass* cls, const ClassOffsets& co, MoverSnapshot& out) {
    if (co.offBasePos < 0 || co.offKeyPos < 0 || co.offLoc < 0) return false;
    const uint8_t drawType = (co.offDrawType >= 0) ? ReadByte(a, co.offDrawType) : 8u;
    swat4mover::FBox localBox{};
    bool gotBox = false;
    if (drawType == 8u && co.offStaticMesh >= 0 && g_fnSmGetRenderBBox) {
        void* sm = ReadPtr(a, co.offStaticMesh);
        if (IsValidPtr(sm)) {
            g_fnSmGetRenderBBox(sm, &localBox, nullptr);
            gotBox = swat4mover::IsValidLocalBox(localBox);
        }
    }
    if (!gotBox && drawType == 3u && co.offBrush >= 0 && g_fnModelGetRenderBBox) {
        void* br = ReadPtr(a, co.offBrush);
        if (IsValidPtr(br)) {
            g_fnModelGetRenderBBox(br, &localBox, nullptr);
            gotBox = swat4mover::IsValidLocalBox(localBox);
        }
    }
    if (!gotBox && co.offStaticMesh >= 0 && g_fnSmGetRenderBBox) {
        void* sm = ReadPtr(a, co.offStaticMesh);
        if (IsValidPtr(sm)) {
            g_fnSmGetRenderBBox(sm, &localBox, nullptr);
            gotBox = swat4mover::IsValidLocalBox(localBox);
        }
    }
    if (!gotBox) return false;

    swat4mover::MoverInput in{};
    in.localBox = localBox;
    const FVector loc = ReadVec(a, co.offLoc);
    const FRotator rot = (co.offRot >= 0) ? ReadRot(a, co.offRot) : FRotator{0, 0, 0};
    const FVector basePos = ReadVec(a, co.offBasePos);
    const FRotator baseRot = (co.offBaseRot >= 0) ? ReadRot(a, co.offBaseRot) : FRotator{0, 0, 0};
    in.location = {loc.X, loc.Y, loc.Z};
    in.rotation = {rot.Pitch, rot.Yaw, rot.Roll};
    in.basePos = {basePos.X, basePos.Y, basePos.Z};
    in.baseRot = {baseRot.Pitch, baseRot.Yaw, baseRot.Roll};

    if (co.offRotRate >= 0) {
        const FRotator rr = ReadRot(a, co.offRotRate);
        in.rotationRate = {rr.Pitch, rr.Yaw, rr.Roll};
    }
    if (co.offDrawScale >= 0) in.drawScale = ReadFloat(a, co.offDrawScale);
    if (co.offDrawScale3D >= 0) {
        const FVector ds3 = ReadVec(a, co.offDrawScale3D);
        in.drawScale3D = {ds3.X, ds3.Y, ds3.Z};
    }
    if (co.offPrePivot >= 0) {
        const FVector pp = ReadVec(a, co.offPrePivot);
        in.prePivot = {pp.X, pp.Y, pp.Z};
    }
    if (co.offPhysics >= 0) in.physics = ReadByte(a, co.offPhysics);

    uint8_t numKeys = (co.offNumKeys >= 0) ? ReadByte(a, co.offNumKeys) : 2u;
    if (numKeys == 0) numKeys = 1;
    if (numKeys > 24) numKeys = 24;
    in.numKeys = numKeys;
    in.keyNum = (co.offKeyNum >= 0) ? ReadByte(a, co.offKeyNum) : 0u;
    if (in.keyNum >= numKeys) in.keyNum = 0;

    in.bHidden = (co.offHidden >= 0 && co.maskHidden) ? ReadBoolProp(a, co.offHidden, co.maskHidden) : false;
    in.bCollideActors = (co.offCollideActors >= 0 && co.maskCollideActors) ? ReadBoolProp(a, co.offCollideActors, co.maskCollideActors) : true;
    in.bBlockActors = (co.offBlockActors >= 0 && co.maskBlockActors) ? ReadBoolProp(a, co.offBlockActors, co.maskBlockActors) : true;
    in.bBlockPlayers = (co.offBlockPlayers >= 0 && co.maskBlockPlayers) ? ReadBoolProp(a, co.offBlockPlayers, co.maskBlockPlayers) : true;
    in.bDamageTriggered = (co.offMoverDmgTrig >= 0 && co.maskMoverDmgTrig) ? ReadBoolProp(a, co.offMoverDmgTrig, co.maskMoverDmgTrig) : false;
    in.bTriggerOnceOnly = (co.offMoverTrigOnce >= 0 && co.maskMoverTrigOnce) ? ReadBoolProp(a, co.offMoverTrigOnce, co.maskMoverTrigOnce) : false;
    in.bInSkyZone = IsMoverInSkyZone(a, co);

    if (co.offMoveTime >= 0) {
        const float mt = ReadFloat(a, co.offMoveTime);
        if (std::isfinite(mt) && mt >= 0.0f && mt <= 600.0f) in.moveTime = mt;
    }
    if (co.offStayOpenTime >= 0) {
        const float st = ReadFloat(a, co.offStayOpenTime);
        if (std::isfinite(st) && st >= 0.0f && st <= 1e9f) in.stayOpenTime = st;
    }

    in.keyPos.resize(numKeys);
    in.keyRot.resize(numKeys);
    const bool canReadKp = IsReadableRange(static_cast<const uint8_t*>(static_cast<const void*>(a)) + co.offKeyPos,
                                           static_cast<size_t>(numKeys) * sizeof(FVector));
    const bool canReadKr = (co.offKeyRot >= 0) &&
                           IsReadableRange(static_cast<const uint8_t*>(static_cast<const void*>(a)) + co.offKeyRot,
                                           static_cast<size_t>(numKeys) * sizeof(FRotator));
    for (uint8_t k = 0; k < numKeys; ++k) {
        if (canReadKp) {
            const FVector kp = ReadVec(a, co.offKeyPos + static_cast<int32_t>(k) * 12);
            in.keyPos[k] = {kp.X, kp.Y, kp.Z};
        }
        if (canReadKr) {
            const FRotator kr = ReadRot(a, co.offKeyRot + static_cast<int32_t>(k) * 12);
            in.keyRot[k] = {kr.Pitch, kr.Yaw, kr.Roll};
        }
    }

    const swat4mover::MoverEvalResult ev = swat4mover::EvaluateMover(in);
    if (!ev.accepted || ev.keyObbs.empty()) return false;

    out.name = GetObjNameUtf8(reinterpret_cast<const UObject*>(a));
    out.cls = co.className;
    out.tag = (co.offTag >= 0) ? ReadFNameProp(a, co.offTag) : std::string();
    out.kind = ev.kind;
    out.keyNum = in.keyNum;
    out.numKeys = numKeys;
    out.moveTime = in.moveTime;
    out.stayOpenTime = in.stayOpenTime;
    out.triggerOnce = in.bTriggerOnceOnly;
    out.isContinuousSpin = ev.isContinuousSpin;
    out.majLocalAxis = ev.majLocalAxis;
    out.dPRDeg = ev.dPRDeg;
    out.localBox = localBox;
    out.drawScale = in.drawScale;
    out.drawScale3D = in.drawScale3D;
    out.prePivot = in.prePivot;
    out.initialObb = ev.liveObb;
    out.keyObbs = ev.keyObbs;
    if (ev.keyObbs.size() >= 2) {
        out.moveDx = ev.keyObbs[1].cx - ev.keyObbs[0].cx;
        out.moveDy = ev.keyObbs[1].cy - ev.keyObbs[0].cy;
        out.moveDz = ev.keyObbs[1].zMin - ev.keyObbs[0].zMin;
    }

    out.actorPtr = a;
    out.actorClass = cls;
    out.actorNameIdx = ReadInt32(a, 0x20);
    out.prevLoc = loc;
    out.prevRot = rot;
    out.prevKeyNum = in.keyNum;
    out.prevInterp = (co.offInterpolating >= 0 && co.maskInterpolating)
        ? ReadBoolProp(a, co.offInterpolating, co.maskInterpolating) : false;
    out.prevHidden = in.bHidden;
    const auto& k0 = ev.keyObbs[0];
    out.prevOpen = (in.keyNum > 0) ||
                   (std::hypot(ev.liveObb.cx - k0.cx, ev.liveObb.cy - k0.cy) >= 8.0f) ||
                   (std::fabs(ev.liveObb.zMin - k0.zMin) >= 8.0f) ||
                   (swat4mover::ShortestAngleDeltaDeg(ev.liveObb.yawDeg, k0.yawDeg) >= 8.0f);
    out.lastEmittedObb = ev.liveObb;
    out.lastEmittedKey = in.keyNum;
    out.lastEmittedFlags = (out.prevInterp ? 1u : 0u) | (out.prevOpen ? 2u : 0u) | (out.prevHidden ? 4u : 0u);
    out.lastEmittedMs = 0;
    return true;
}

static void DiscoverInitialMovers(const ActorArrayView& actors) {
    if (!g_sess.arch || !g_sess.liveMovers.empty()) return;
    if (!g_fnSmGetRenderBBox && !g_fnModelGetRenderBBox) return;

    std::vector<MoverSnapshot> found;
    g_sess.moverButtons.clear();
    UClass* moverStaticCls = g_fnMoverStaticClass ? g_fnMoverStaticClass() : nullptr;

    for (int32_t i = 1; i < actors.count; ++i) {
        AActor* a = actors.data[i];
        if (!IsValidPtr(a) || !g_fnGetClass) continue;
        UClass* cls = g_fnGetClass(reinterpret_cast<const UObject*>(a));
        if (!IsValidPtr(cls)) continue;
        const auto& co = GetClassOffsets(cls);
        if (!IsActorLive(a, co)) continue;

        const bool isMover = co.isMover || (IsValidPtr(moverStaticCls) && g_fnIsA &&
                                            g_fnIsA(reinterpret_cast<const UObject*>(a), moverStaticCls));
        if (isMover) {
            MoverSnapshot ms{};
            if (ExtractRecorderMoverSnapshot(a, cls, co, ms)) {
                found.push_back(std::move(ms));
            }
            continue;
        }
        // Cache interactive button / trigger positions by Event tag for Mover actor attribution
        if (co.offEvent >= 0 && co.offLoc >= 0) {
            const std::string evTag = ReadFNameProp(a, co.offEvent);
            if (!evTag.empty()) {
                const FVector bl = ReadVec(a, co.offLoc);
                if (std::isfinite(bl.X) && std::isfinite(bl.Y) && std::isfinite(bl.Z)) {
                    g_sess.moverButtons.push_back({evTag, bl.X, bl.Y, bl.Z});
                }
            }
        }
    }

    if (found.empty()) return;

    // Remove co-moving flat elevator ceiling-trim fixtures (h <= 24 UU inside taller Elevator cabin)
    std::vector<MoverSnapshot> dedup;
    dedup.reserve(found.size());
    for (size_t i = 0; i < found.size(); ++i) {
        const auto& m = found[i];
        bool isCeilingTrim = false;
        if (!m.keyObbs.empty() && m.keyObbs[0].h <= 24.0f) {
            for (size_t j = 0; j < found.size(); ++j) {
                if (i == j) continue;
                const auto& c = found[j];
                if (c.kind != swat4mover::MoverKind::Elevator || c.keyObbs.empty() || c.keyObbs[0].h < 120.0f) continue;
                if (std::fabs(m.moveDx - c.moveDx) <= 16.0f &&
                    std::fabs(m.moveDy - c.moveDy) <= 16.0f &&
                    std::fabs(m.moveDz - c.moveDz) <= 16.0f &&
                    m.keyObbs[0].zMin >= c.keyObbs[0].zMin + 120.0f &&
                    swat4mover::PointToObb2DDistance(m.keyObbs[0].cx, m.keyObbs[0].cy, c.keyObbs[0]) <= 24.0f) {
                    isCeilingTrim = true;
                    break;
                }
            }
        }
        if (!isCeilingTrim) dedup.push_back(std::move(found[i]));
    }

    std::sort(dedup.begin(), dedup.end(), [](const MoverSnapshot& a, const MoverSnapshot& b) {
        return a.name < b.name;
    });

    std::vector<swat4mover::PairCandidate> pairCands;
    pairCands.reserve(dedup.size());
    for (const auto& m : dedup) {
        swat4mover::PairCandidate pc{};
        pc.kind = m.kind;
        pc.obb0 = m.keyObbs[0];
        pc.moveDx = m.moveDx;
        pc.moveDy = m.moveDy;
        pairCands.push_back(pc);
    }
    swat4mover::AssignDoubleSlidingPairs(pairCands);

    for (size_t i = 0; i < dedup.size(); ++i) {
        dedup[i].pairGroup = pairCands[i].pairGroup;
        dedup[i].id = "M" + std::to_string(i + 1);
    }
    g_sess.arch->initialMovers = dedup;
    g_sess.liveMovers = std::move(dedup);
}

static std::string FindMoverInteractorId(const MoverSnapshot& m, AActor* a, const ClassOffsets& co,
                                         const swat4mover::Obb2D& curObb) {
    // 1. Authoritative Mover.Instigator (directly populated on Bump/Trigger) & Mover.SavedTrigger -> Instigator
    if (IsValidPtr(a) && g_fnGetClass) {
        if (co.offInstigator >= 0) {
            AActor* inst = static_cast<AActor*>(ReadPtr(a, co.offInstigator));
            if (std::string uid = LookupActorUnitId(inst); !uid.empty()) return uid;
        }
        if (co.offMoverSavedTrigger >= 0) {
            AActor* trig = static_cast<AActor*>(ReadPtr(a, co.offMoverSavedTrigger));
            if (IsValidPtr(trig)) {
                if (std::string uid = LookupActorUnitId(trig); !uid.empty()) return uid;
                UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(trig));
                if (IsValidPtr(tcls)) {
                    const auto& tco = GetClassOffsets(tcls);
                    if (tco.offInstigator >= 0) {
                        AActor* inst = static_cast<AActor*>(ReadPtr(trig, tco.offInstigator));
                        if (std::string uid = LookupActorUnitId(inst); !uid.empty()) return uid;
                    }
                }
            }
        }
    }
    auto findNearestLivingUnit = [](float px, float py, float pz, float maxXY, float maxZ) -> std::string {
        if (!g_sess.arch) return {};
        std::string bestId;
        float bestD = maxXY;
        for (const auto& u : g_sess.arch->units) {
            auto uit = g_sess.unitLast.find(u.id);
            if (uit == g_sess.unitLast.end() || !uit->second.hasSample) continue;
            const auto& uls = uit->second;
            if ((uls.flags & 1u) == 0 || (uls.flags & (4u | 8u | (1u << 28u))) != 0) continue;
            if (std::fabs(uls.z - pz) > maxZ) continue;
            const float d = std::hypot(uls.x - px, uls.y - py);
            if (d < bestD) {
                bestD = d;
                bestId = u.id;
            }
        }
        return bestId;
    };
    // 2. Nearest living unit to any Training_Button / Trigger whose Event matches Mover.Tag!
    if (!m.tag.empty() && !g_sess.moverButtons.empty()) {
        std::string bestBtnActor;
        float bestBtnD = 180.0f;
        for (const auto& btn : g_sess.moverButtons) {
            if (_stricmp(btn.eventTag.c_str(), m.tag.c_str()) != 0) continue;
            for (const auto& u : g_sess.arch->units) {
                auto uit = g_sess.unitLast.find(u.id);
                if (uit == g_sess.unitLast.end() || !uit->second.hasSample) continue;
                const auto& uls = uit->second;
                if ((uls.flags & 1u) == 0 || (uls.flags & (4u | 8u | (1u << 28u))) != 0) continue;
                if (std::fabs(uls.z - btn.z) > 130.0f) continue;
                const float d = std::hypot(uls.x - btn.x, uls.y - btn.y);
                if (d < bestBtnD) {
                    bestBtnD = d;
                    bestBtnActor = u.id;
                }
            }
        }
        if (!bestBtnActor.empty()) return bestBtnActor;
    }
    // 3. Fallback: nearest living unit right next to the Mover itself
    return findNearestLivingUnit(curObb.cx, curObb.cy, curObb.zMin + 64.0f, 180.0f, 130.0f);
}

static void PollLiveMoversFast(int32_t tMs, std::vector<FrameMoverSample>& outFrameMovers) {
    if (!g_sess.arch || !g_sess.clockAnchored || !g_sess.initialSnapshotDone || g_sess.liveMovers.empty()) return;

    std::vector<FrameMoverSample> anchorSamples;
    for (auto& m : g_sess.liveMovers) {
        if (!IsValidPtr(m.actorPtr) || !IsValidPtr(m.actorClass) || !g_fnGetClass) continue;
        if (!IsReadableRange(m.actorPtr, 0x28)) {
            m.actorPtr = nullptr;
            continue;
        }
        UClass* liveCls = g_fnGetClass(reinterpret_cast<const UObject*>(m.actorPtr));
        const int32_t liveNameIdx = ReadInt32(m.actorPtr, 0x20);
        if (!SameUe2ObjIdentity(m.actorPtr, liveCls, liveNameIdx, m.actorPtr, m.actorClass, m.actorNameIdx)) {
            m.actorPtr = nullptr;
            continue;
        }
        const auto& co = GetClassOffsets(m.actorClass);
        if (!IsActorLive(m.actorPtr, co) || co.offLoc < 0) continue;

        const FVector loc = ReadVec(m.actorPtr, co.offLoc);
        if (!std::isfinite(loc.X) || !std::isfinite(loc.Y) || !std::isfinite(loc.Z)) continue;
        const FRotator rot = (co.offRot >= 0) ? ReadRot(m.actorPtr, co.offRot) : FRotator{0, 0, 0};
        uint8_t curKey = (co.offKeyNum >= 0) ? ReadByte(m.actorPtr, co.offKeyNum) : m.prevKeyNum;
        if (curKey >= m.numKeys) curKey = 0;
        const bool curInterp = (co.offInterpolating >= 0 && co.maskInterpolating)
            ? ReadBoolProp(m.actorPtr, co.offInterpolating, co.maskInterpolating) : false;
        const bool curHidden = (co.offHidden >= 0 && co.maskHidden)
            ? ReadBoolProp(m.actorPtr, co.offHidden, co.maskHidden) : false;

        // Ultra-fast idle exit (~50 ns/Mover when stationary!)
        const bool rawChanged =
            (std::fabs(loc.X - m.prevLoc.X) >= 0.25f) ||
            (std::fabs(loc.Y - m.prevLoc.Y) >= 0.25f) ||
            (std::fabs(loc.Z - m.prevLoc.Z) >= 0.25f) ||
            (rot.Pitch != m.prevRot.Pitch) ||
            (rot.Yaw != m.prevRot.Yaw) ||
            (rot.Roll != m.prevRot.Roll) ||
            (curKey != m.prevKeyNum) ||
            (curInterp != m.prevInterp) ||
            (curHidden != m.prevHidden);
        if (!rawChanged) continue;

        const swat4mover::Obb2D curObb = swat4mover::ComputeObbAtPose(
            m.localBox, {loc.X, loc.Y, loc.Z}, {rot.Pitch, rot.Yaw, rot.Roll},
            m.drawScale, m.drawScale3D, m.prePivot, (m.dPRDeg < 20.0f) ? m.majLocalAxis : -1);
        const auto& k0 = m.keyObbs[0];
        const float dispFromK0 = std::hypot(curObb.cx - k0.cx, curObb.cy - k0.cy);
        const float dzFromK0 = std::fabs(curObb.zMin - k0.zMin);
        const float dyawFromK0 = swat4mover::ShortestAngleDeltaDeg(curObb.yawDeg, k0.yawDeg);
        const bool curOpen = (curKey > 0) || (dispFromK0 >= 8.0f) || (dzFromK0 >= 8.0f) || (dyawFromK0 >= 8.0f);
        const uint8_t curFlags = (curInterp ? 1u : 0u) | (curOpen ? 2u : 0u) | (curHidden ? 4u : 0u);

        const float dEmitXY = std::hypot(curObb.cx - m.lastEmittedObb.cx, curObb.cy - m.lastEmittedObb.cy);
        const float dEmitZ = std::fabs(curObb.zMin - m.lastEmittedObb.zMin);
        const float dEmitYaw = swat4mover::ShortestAngleDeltaDeg(curObb.yawDeg, m.lastEmittedObb.yawDeg);
        const float dEmitDim = std::max(std::fabs(curObb.w - m.lastEmittedObb.w), std::fabs(curObb.d - m.lastEmittedObb.d));
        const float yawEmitThresh = m.isContinuousSpin ? 3.0f : 1.5f;
        const bool justStarted = (!m.prevInterp && curInterp) ||
                                 (!m.prevInterp && (dEmitXY >= 1.5f || dEmitZ >= 1.5f || dEmitYaw >= yawEmitThresh));
        const bool justStopped = (m.prevInterp && !curInterp);

        const bool shouldEmitSample =
            (dEmitXY >= 1.5f) || (dEmitZ >= 1.5f) || (dEmitYaw >= yawEmitThresh) || (dEmitDim >= 2.0f) ||
            (curKey != m.lastEmittedKey) || (curFlags != m.lastEmittedFlags) ||
            (justStopped && (dEmitXY >= 0.2f || dEmitZ >= 0.2f || dEmitYaw >= 0.2f));

        if (shouldEmitSample) {
            // Emit resting anchor right before movement starts so linear interpolation stays stationary until trigger!
            if (justStarted && (tMs - m.lastEmittedMs) >= 60) {
                FrameMoverSample anc{};
                anc.id = m.id;
                anc.cx = m.lastEmittedObb.cx;
                anc.cy = m.lastEmittedObb.cy;
                anc.zMin = m.lastEmittedObb.zMin;
                anc.zMax = m.lastEmittedObb.zMax;
                anc.yawDeg = m.lastEmittedObb.yawDeg;
                anc.w = m.lastEmittedObb.w;
                anc.d = m.lastEmittedObb.d;
                anc.hasCustomDims = (std::fabs(anc.w - m.initialObb.w) > 2.0f || std::fabs(anc.d - m.initialObb.d) > 2.0f);
                anc.keyNum = m.lastEmittedKey;
                anc.flags = m.lastEmittedFlags & static_cast<uint8_t>(~1u);
                anchorSamples.push_back(std::move(anc));
            }
            FrameMoverSample fs{};
            fs.id = m.id;
            fs.cx = curObb.cx;
            fs.cy = curObb.cy;
            fs.zMin = curObb.zMin;
            fs.zMax = curObb.zMax;
            fs.yawDeg = curObb.yawDeg;
            fs.w = curObb.w;
            fs.d = curObb.d;
            fs.hasCustomDims = (std::fabs(fs.w - m.initialObb.w) > 2.0f || std::fabs(fs.d - m.initialObb.d) > 2.0f);
            fs.keyNum = curKey;
            fs.flags = curFlags;
            outFrameMovers.push_back(std::move(fs));

            m.lastEmittedObb = curObb;
            m.lastEmittedKey = curKey;
            m.lastEmittedFlags = curFlags;
            m.lastEmittedMs = tMs;
        }

        // Tactical event emission (skip continuously spinning bridges; 120ms reversal debounce, 600ms same-dir debounce)
        if (!m.isContinuousSpin) {
            const bool startedMove = (!m.prevInterp && curInterp);
            const bool keyFlipped = (curKey != m.prevKeyNum);
            const bool openFlipped = (curOpen != m.prevOpen);
            if (startedMove || keyFlipped || openFlipped) {
                bool targetOpen = curOpen;
                if (co.offMoverOpening >= 0 && co.maskMoverOpening && curInterp) {
                    targetOpen = ReadBoolProp(m.actorPtr, co.offMoverOpening, co.maskMoverOpening);
                } else if (keyFlipped) {
                    targetOpen = (curKey > 0);
                } else if (startedMove) {
                    targetOpen = !m.prevOpen;
                }
                const int32_t minDebounceMs = (m.hasLastEvent && targetOpen != m.lastEventOpen) ? 120 : 600;
                if ((tMs - m.lastEventMs) >= minDebounceMs &&
                    (!m.hasLastEvent || targetOpen != m.lastEventOpen || (tMs - m.lastEventMs) >= 2000)) {
                    ReplayEvent mev{};
                    mev.tMs = tMs;
                    mev.targetId = m.id;
                    mev.gadget = swat4mover::MoverKindName(m.kind);
                    mev.actorId = FindMoverInteractorId(m, m.actorPtr, co, curObb);
                    mev.x = curObb.cx;
                    mev.y = curObb.cy;
                    mev.z = curObb.zMin;
                    const size_t destIdx = (targetOpen && curKey > 0 && curKey < m.keyObbs.size())
                        ? static_cast<size_t>(curKey)
                        : ((targetOpen && m.keyObbs.size() >= 2) ? 1u : 0u);
                    if (m.kind == swat4mover::MoverKind::Elevator) {
                        mev.type = "mover_move";
                        const float destZ = (destIdx < m.keyObbs.size()) ? m.keyObbs[destIdx].zMin : curObb.zMin;
                        mev.text = (destZ >= curObb.zMin) ? "up" : "down";
                        mev.hasEnd = true;
                        mev.tx = curObb.cx;
                        mev.ty = curObb.cy;
                        mev.tz = destZ;
                    } else if (m.kind == swat4mover::MoverKind::Bridge) {
                        mev.type = "mover_move";
                        mev.text = targetOpen ? "open" : "close";
                        if (destIdx < m.keyObbs.size()) {
                            const auto& dst = m.keyObbs[destIdx];
                            mev.hasEnd = true;
                            mev.tx = dst.cx;
                            mev.ty = dst.cy;
                            mev.tz = dst.zMin;
                        }
                    } else {
                        mev.type = targetOpen ? "mover_open" : "mover_close";
                        mev.text = m.name;
                    }
                    g_sess.arch->events.push_back(std::move(mev));
                    m.lastEventMs = tMs;
                    m.lastEventOpen = targetOpen;
                    m.hasLastEvent = true;
                }
            }
        }

        m.prevLoc = loc;
        m.prevRot = rot;
        m.prevKeyNum = curKey;
        m.prevInterp = curInterp;
        m.prevOpen = curOpen;
        m.prevHidden = curHidden;
    }

    if (!anchorSamples.empty()) {
        if (!g_sess.arch->frames.empty() && (tMs - g_sess.arch->frames.back().tMs) <= 80 &&
            g_sess.arch->frames.back().tMs < tMs) {
            auto& prevM = g_sess.arch->frames.back().movers;
            for (auto& anc : anchorSamples) {
                bool dup = false;
                for (const auto& ex : prevM) { if (ex.id == anc.id) { dup = true; break; } }
                if (!dup) prevM.push_back(std::move(anc));
            }
        } else {
            const int32_t ancT = std::max(0, tMs - 31);
            if (g_sess.arch->frames.empty() || g_sess.arch->frames.back().tMs < ancT) {
                ReplayFrame ancFr{};
                ancFr.tMs = ancT;
                ancFr.movers = std::move(anchorSamples);
                g_sess.arch->frames.push_back(std::move(ancFr));
            }
        }
    }
}

static std::string FindNearestLiveSwatId(float x, float y, float z, float maxDistXY) {
    if (!g_sess.arch) return {};
    std::string bestId;
    float bestD = maxDistXY;
    for (const auto& u : g_sess.arch->units) {
        if (u.team != "swat" || (u.role != "player" && u.role != "ai_officer")) continue;
        auto it = g_sess.unitLast.find(u.id);
        if (it == g_sess.unitLast.end() || !it->second.hasSample) continue;
        if ((it->second.flags & 1u) == 0) continue; // dead
        if (std::fabs(it->second.z - z) > 150.0f) continue;
        const float d = std::hypot(it->second.x - x, it->second.y - y);
        if (d < bestD) { bestD = d; bestId = u.id; }
    }
    return bestId;
}

static bool ResolveEvidencePos(AActor* a, const ClassOffsets& co, FVector& outLoc) {
    if (co.isEquipModel && co.offAtRestNotified >= 0 && co.maskAtRestNotified && co.offAtRestLoc >= 0 &&
        ReadBoolProp(a, co.offAtRestNotified, co.maskAtRestNotified)) {
        const FVector ar = ReadVec(a, co.offAtRestLoc);
        if (std::isfinite(ar.X) && std::isfinite(ar.Y) && std::isfinite(ar.Z) &&
            (std::fabs(ar.X) > 0.1f || std::fabs(ar.Y) > 0.1f)) {
            outLoc = ar;
            return true;
        }
    }
    const FVector loc = ReadVec(a, co.offLoc);
    if (std::isfinite(loc.X) && std::isfinite(loc.Y) && std::isfinite(loc.Z)) {
        outLoc = loc;
        return true;
    }
    if (co.offOwner >= 0 && g_fnGetClass) {
        AActor* ow = static_cast<AActor*>(ReadPtr(a, co.offOwner));
        if (IsValidPtr(ow)) {
            UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(ow));
            if (IsValidPtr(ocls)) {
                const FVector ol = ReadVec(ow, GetClassOffsets(ocls).offLoc);
                if (std::isfinite(ol.X) && std::isfinite(ol.Y) && std::isfinite(ol.Z)) {
                    outLoc = ol;
                    return true;
                }
            }
        }
    }
    return false;
}

static bool ResolveEvidenceOwner(AActor* a, const ClassOffsets& co,
                                 AActor*& outOwnerPawn, std::string& outOwnerId,
                                 FVector& outOwnerLoc, FVector& outOwnerFirstLoc, bool& outHasFirst) {
    outOwnerPawn = nullptr;
    outOwnerId.clear();
    outHasFirst = false;
    if (!IsValidPtr(a) || !g_fnGetClass) return false;

    auto tryPawn = [&](AActor* cand) -> bool {
        if (!IsValidPtr(cand)) return false;
        const std::string uid = LookupActorUnitId(cand);
        if (uid.empty()) return false;
        UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(cand));
        FVector ol{};
        bool haveLoc = false;
        if (IsValidPtr(ocls)) {
            const auto& oco = GetClassOffsets(ocls);
            ol = ReadVec(cand, oco.offLoc);
            if (std::isfinite(ol.X) && std::isfinite(ol.Y) && std::isfinite(ol.Z)) haveLoc = true;
        }
        auto ulsIt = g_sess.unitLast.find(uid);
        if (ulsIt != g_sess.unitLast.end()) {
            if (!haveLoc && ulsIt->second.hasSample) {
                ol = {ulsIt->second.x, ulsIt->second.y, ulsIt->second.z};
                haveLoc = true;
            }
            if (ulsIt->second.hasFirstSample) {
                outOwnerFirstLoc = {ulsIt->second.firstX, ulsIt->second.firstY, ulsIt->second.firstZ};
                outHasFirst = true;
            }
        }
        if (!haveLoc) return false;
        outOwnerPawn = cand;
        outOwnerId = uid;
        outOwnerLoc = ol;
        return true;
    };

    if (co.offOwner >= 0) {
        AActor* ow = static_cast<AActor*>(ReadPtr(a, co.offOwner));
        if (tryPawn(ow)) return true;
    }
    if (co.offHandheldEquip >= 0) {
        AActor* hhe = static_cast<AActor*>(ReadPtr(a, co.offHandheldEquip));
        if (IsValidPtr(hhe)) {
            UClass* hcls = g_fnGetClass(reinterpret_cast<const UObject*>(hhe));
            if (IsValidPtr(hcls)) {
                const auto& hco = GetClassOffsets(hcls);
                if (hco.offOwner >= 0) {
                    AActor* ow = static_cast<AActor*>(ReadPtr(hhe, hco.offOwner));
                    if (tryPawn(ow)) return true;
                }
            }
        }
    }
    return false;
}

static float ResolveEvidenceFloorZ(AActor* ignoreActor, float x, float y, float startZ) {
    if (g_fnSingleLineCheck && IsValidPtr(g_sess.level) && std::isfinite(x) && std::isfinite(y) && std::isfinite(startZ)) {
        const FVector start{x, y, startZ};
        const FVector end{x, y, startZ - 140.0f};
        const FVector zeroExt{0.0f, 0.0f, 0.0f};
        FCheckResult hit{};
        hit.Time = 1.0f;
        if (g_fnSingleLineCheck(g_sess.level, &hit, ignoreActor, &end, &start, kTraceFlagsStaticWorld, zeroExt) == 0 &&
            hit.Time > 0.001f && hit.Time <= 1.0f && std::isfinite(hit.Location.Z)) {
            return hit.Location.Z + 4.0f;
        }
    }
    return startZ - 62.0f;
}

static bool IsEvidenceStepClear(AActor* ignoreActor, float ox, float oy, float oz, float tx, float ty, float tz) {
    if (!g_fnSingleLineCheck || !IsValidPtr(g_sess.level)) return true;
    const FVector start{ox, oy, oz + 12.0f};
    const FVector end{tx, ty, tz + 12.0f};
    const FVector zeroExt{0.0f, 0.0f, 0.0f};
    FCheckResult hit{};
    hit.Time = 1.0f;
    // Returns 1 when clear (no static wall between dropOwner and offset target)
    return g_fnSingleLineCheck(g_sess.level, &hit, ignoreActor, &end, &start, kTraceFlagsStaticWorld, zeroExt) != 0;
}

static void AppendEvidencePathSample(std::vector<EvSample>& path, int32_t tMs,
                                     float x, float y, float z,
                                     float minStepXY = 8.0f, float minStepZ = 10.0f) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return;
    if (path.size() >= 96) return;
    if (path.empty()) {
        path.push_back({tMs, x, y, z});
        return;
    }
    const EvSample& last = path.back();
    if (std::hypot(x - last.x, y - last.y) < minStepXY && std::fabs(z - last.z) < minStepZ) {
        return;
    }
    // Insert a pre-move stationary anchor if the evidence sat idle > 250ms before getting blasted/kicked,
    // so playback keeps the icon stationary right up to the moment the force actually hits it!
    if ((tMs - last.tMs) > 250 && path.size() < 95) {
        path.push_back({std::max(last.tMs + 1, tMs - 32), last.x, last.y, last.z});
    }
    path.push_back({tMs, x, y, z});
}

static inline bool IsEvidenceBindingStale(const EvidenceSnapshot& ev, AActor* a, UClass* cls, int32_t curNameIdx) noexcept {
    if (ev.actorPtr != a) return true;
    if (ev.actorClass && cls && cls != ev.actorClass) return true;
    if (ev.actorNameIdx >= 0 && curNameIdx >= 0 && curNameIdx != ev.actorNameIdx) return true;
    return false;
}

static size_t EnsureEvidenceRegistered(AActor* a, const ClassOffsets& co, int32_t tMs, bool isInitial) {
    if (!g_sess.arch || !IsValidPtr(a)) return static_cast<size_t>(-1);
    UClass* cls = g_fnGetClass ? g_fnGetClass(reinterpret_cast<const UObject*>(a)) : nullptr;
    const int32_t curNameIdx = ReadInt32(a, 0x20);
    auto it = g_sess.evidenceByPtr.find(a);
    if (it != g_sess.evidenceByPtr.end()) {
        if (it->second < g_sess.arch->evidence.size()) {
            EvidenceSnapshot& prev = g_sess.arch->evidence[it->second];
            const bool stale = IsEvidenceBindingStale(prev, a, cls, curNameIdx);
            const bool redroppedAfterReclaim = (!prev.active && prev.reclaimMs >= 0);
            if (!stale && !redroppedAfterReclaim) {
                return it->second;
            }
            prev.actorPtr = nullptr;
        }
        g_sess.evidenceByPtr.erase(it);
    }

    FVector loc{};
    if (!ResolveEvidencePos(a, co, loc)) return static_cast<size_t>(-1);

    EvidenceSnapshot ev{};
    ev.id = "EV" + std::to_string(g_sess.nextEvidenceSeq++);
    if (co.isEquipModel) {
        ev.kind = "weapon";
        ev.isEquipModel = true;
    } else if (co.isWieldEvidence) {
        ev.kind = "wield";
        ev.isWieldEv = true;
    } else {
        ev.kind = "world";
    }
    ev.spawnMs = (!ev.isEquipModel && !ev.isWieldEv && (isInitial || tMs < 1500)) ? 0 : tMs;
    ev.x = loc.X; ev.y = loc.Y; ev.z = loc.Z;

    // Dedicated-server stale AttachToBone fix (Vanilla/TSS/SEF/FR/FRTE1):
    // Headless NM_DedicatedServer does not tick skeletal bone transforms, so HandheldEquipmentModel / WieldableEvidenceEquipment
    // retains its pre-movement spawn/equip Location when SwatEnemy::DropWeapon() / Drop() runs, whereas clients render and
    // drop the weapon right beside Owner's real-time death/drop Location.
    if (ev.isEquipModel || ev.isWieldEv) {
        AActor* ownerPawn = nullptr;
        std::string ownerId;
        FVector ownerLoc{}, ownerFirstLoc{};
        bool hasFirst = false;
        if (ResolveEvidenceOwner(a, co, ownerPawn, ownerId, ownerLoc, ownerFirstLoc, hasFirst)) {
            ev.ownerUnitId = ownerId;
            // Always store authoritative drop-owner anchor so dedicated-server Havok impulse/slide desync
            // (where server Havok flings a dropped weapon 200+ UU away while clients drop it next to the suspect!)
            // can be bounded during polling AND reconciled upon MarkEvidenceSecured!
            const float floorZ = ResolveEvidenceFloorZ(ownerPawn, ownerLoc.X, ownerLoc.Y, ownerLoc.Z);
            ev.dropOwnerX = ownerLoc.X;
            ev.dropOwnerY = ownerLoc.Y;
            ev.dropOwnerZ = floorZ;
            ev.hasDropOwner = true;

            const float dModelToOwnerXY = std::hypot(loc.X - ownerLoc.X, loc.Y - ownerLoc.Y);
            const float dModelToOwnerZ = std::fabs(loc.Z - ownerLoc.Z);
            bool staleDropPos = (dModelToOwnerXY > 48.0f || dModelToOwnerZ > 95.0f);
            if (!staleDropPos && g_sess.lastNetMode == 1 && hasFirst) {
                const float ownerMovedXY = std::hypot(ownerLoc.X - ownerFirstLoc.X, ownerLoc.Y - ownerFirstLoc.Y);
                const float dModelToFirstXY = std::hypot(loc.X - ownerFirstLoc.X, loc.Y - ownerFirstLoc.Y);
                if (ownerMovedXY >= 24.0f && (dModelToFirstXY + 12.0f) < dModelToOwnerXY) {
                    staleDropPos = true;
                }
            }
            if (staleDropPos) {
                ev.useOwnerDropPos = true;
                ev.dropModelOrigX = loc.X;
                ev.dropModelOrigY = loc.Y;
                ev.dropModelOrigZ = loc.Z;
                ev.hasDropModelOrig = true;

                // Slight wall-checked separation if the same suspect drops primary + backup weapons on the same tick
                int sameOwnerRecent = 0;
                for (const auto& prevEv : g_sess.arch->evidence) {
                    if (prevEv.ownerUnitId == ownerId && std::abs(tMs - prevEv.spawnMs) <= 300) {
                        ++sameOwnerRecent;
                    }
                }
                float placeX = ownerLoc.X;
                float placeY = ownerLoc.Y;
                if (sameOwnerRecent > 0) {
                    const float ang = static_cast<float>(sameOwnerRecent) * 2.2f;
                    const float candX = ownerLoc.X + std::cos(ang) * 14.0f;
                    const float candY = ownerLoc.Y + std::sin(ang) * 14.0f;
                    if (IsEvidenceStepClear(ownerPawn, ownerLoc.X, ownerLoc.Y, floorZ, candX, candY, floorZ)) {
                        placeX = candX;
                        placeY = candY;
                    }
                }
                ev.x = placeX;
                ev.y = placeY;
                ev.z = floorZ;
            }
        }
    }

    ev.active = true;
    ev.actorPtr = a;
    ev.actorClass = cls;
    ev.actorNameIdx = curNameIdx;
    if (co.isEquipModel && co.offAtRestNotified >= 0 && co.maskAtRestNotified &&
        ReadBoolProp(a, co.offAtRestNotified, co.maskAtRestNotified)) {
        ev.atRestSynced = true;
    }
    ev.path.push_back({ev.spawnMs, ev.x, ev.y, ev.z});
    if (!ev.useOwnerDropPos && (ev.isEquipModel || ev.isWieldEv)) {
        ev.rawX = loc.X; ev.rawY = loc.Y; ev.rawZ = loc.Z;
        ev.hasRawPos = true;
        ev.rawPath.push_back({ev.spawnMs, loc.X, loc.Y, loc.Z});
    }
    const size_t idx = g_sess.arch->evidence.size();
    g_sess.arch->evidence.push_back(std::move(ev));
    g_sess.evidenceByPtr[a] = idx;
    return idx;
}

static void MarkEvidenceSecured(size_t idx, const std::string& securerId, int32_t tMs) {
    if (!g_sess.arch || idx >= g_sess.arch->evidence.size()) return;
    EvidenceSnapshot& ev = g_sess.arch->evidence[idx];
    if (ev.secureMs >= 0 || ev.destroyMs >= 0 || ev.reclaimMs >= 0) return;
    ev.active = false;
    ev.secureMs = tMs;

    // Dual-track securer lookup: compare live SWAT proximity against BOTH the real uncapped physics endpoint
    // (`rawX/Y/Z`, e.g. rolled downstairs or blasted across the room by C2) AND the bounded/dropOwner anchors!
    ev.securerId = securerId;
    if (ev.securerId.empty()) {
        struct SecCand { float x, y, z; float maxD; };
        SecCand cands[3];
        int nCands = 0;
        if (ev.hasRawPos) cands[nCands++] = {ev.rawX, ev.rawY, ev.rawZ, 260.0f};
        cands[nCands++] = {ev.x, ev.y, ev.z, 260.0f};
        if ((ev.isEquipModel || ev.isWieldEv) && ev.hasDropOwner) {
            cands[nCands++] = {ev.dropOwnerX, ev.dropOwnerY, ev.dropOwnerZ, 260.0f};
        }
        std::string bestUid;
        float bestDist = 1e9f;
        for (int ci = 0; ci < nCands; ++ci) {
            const std::string candUid = FindNearestLiveSwatId(cands[ci].x, cands[ci].y, cands[ci].z, cands[ci].maxD);
            if (candUid.empty()) continue;
            auto uit = g_sess.unitLast.find(candUid);
            if (uit == g_sess.unitLast.end() || !uit->second.hasSample) continue;
            const float d = std::hypot(uit->second.x - cands[ci].x, uit->second.y - cands[ci].y) +
                            std::fabs(uit->second.z - cands[ci].z) * 0.5f;
            if (d < bestDist) {
                bestDist = d;
                bestUid = candUid;
            }
        }
        ev.securerId = bestUid;
    }

    // Dual-track reconciliation against the securing officer's TRUE 3D location:
    // Official SWAT4 PlayerInterface_Use.ini [Evidence] Range=150 (+ ~25 UU collision radius => ~175 UU center-to-center;
    // [SecureSocketWeapon] Range=200). Keep <= 180 UU pickups completely untouched!
    // 1) If officer collected it right beside `rawX/Y/Z` (proving genuine long roll / stair fall / C2 blast!),
    //    promote the full real-time `rawPath` so the replay animates the true displacement cleanly!
    // 2) Else if `ev.x/y/z` exceeds realistic pickup reach (> 180 UU XY or > 150 UU Z, proving dedicated-server Havok
    //    drop desync vs client): NEVER append a collection-instant teleport at `tMs`! Instead settle cleanly at `dropOwner`
    //    (if within 180 UU) or rewrite drop-time resting pose to a wall-checked point ~40 UU in front of the securer!
    if ((ev.isEquipModel || ev.isWieldEv) && !ev.securerId.empty()) {
        auto sit = g_sess.unitLast.find(ev.securerId);
        if (sit != g_sess.unitLast.end() && sit->second.hasSample) {
            const auto& sul = sit->second;
            const float sx = sul.x, sy = sul.y, sz = sul.z;
            const float dCur = std::hypot(ev.x - sx, ev.y - sy);
            const float dzCur = std::fabs(ev.z - sz);
            const float dRaw = ev.hasRawPos ? std::hypot(ev.rawX - sx, ev.rawY - sy) : 1e9f;
            const float dzRaw = ev.hasRawPos ? std::fabs(ev.rawZ - sz) : 1e9f;
            const float dOwn = ev.hasDropOwner ? std::hypot(ev.dropOwnerX - sx, ev.dropOwnerY - sy) : 1e9f;
            const float dzOwn = ev.hasDropOwner ? std::fabs(ev.dropOwnerZ - sz) : 1e9f;

            const bool rawMatchesSecurer = ev.hasRawPos && dRaw <= 180.0f && dzRaw <= 150.0f &&
                                           ((dRaw + 20.0f < dCur) || (dzCur > 140.0f && dzRaw <= 140.0f));
            if (rawMatchesSecurer) {
                ev.x = ev.rawX;
                ev.y = ev.rawY;
                ev.z = ev.rawZ;
                if (!ev.rawPath.empty()) {
                    ev.path = ev.rawPath;
                }
            } else if (dCur > 180.0f || dzCur > 150.0f) {
                if (ev.hasDropOwner && dOwn <= 180.0f && dzOwn <= 150.0f) {
                    ev.x = ev.dropOwnerX;
                    ev.y = ev.dropOwnerY;
                    ev.z = ev.dropOwnerZ;
                    ev.path.clear();
                    ev.path.push_back({ev.spawnMs, ev.x, ev.y, ev.z});
                } else {
                    // Client-server Havok drop desync: place at wall-checked spot ~40 UU in front of securer along aim yaw
                    // and rewrite path back at drop time (spawnMs -> spawnMs+900 if LOS clear, else static at spawnMs)
                    // so replay shows ZERO collection-instant teleport AND ZERO impossible distant pickup!
                    const float footOff = ((sul.flags & 2u) != 0u) ? 56.0f : 72.0f;
                    const float aimZ = ResolveEvidenceFloorZ(nullptr, sx, sy, sz);
                    const float finalZ = (std::fabs(aimZ - sz) <= 130.0f) ? aimZ : (sz - footOff + 4.5f);
                    constexpr float kDeg2Rad = 3.14159265358979323846f / 180.0f;
                    const float yawRad = sul.yawDeg * kDeg2Rad;
                    const float candX = sx + std::cos(yawRad) * 40.0f;
                    const float candY = sy + std::sin(yawRad) * 40.0f;
                    float aimX = sx, aimY = sy;
                    if (IsEvidenceStepClear(nullptr, sx, sy, finalZ, candX, candY, finalZ)) {
                        aimX = candX;
                        aimY = candY;
                    }
                    ev.x = aimX;
                    ev.y = aimY;
                    ev.z = finalZ;
                    ev.path.clear();
                    const bool canSlideFromOwner =
                        ev.hasDropOwner &&
                        (tMs - ev.spawnMs) >= 250 &&
                        std::fabs(ev.dropOwnerZ - finalZ) <= 120.0f &&
                        std::hypot(aimX - ev.dropOwnerX, aimY - ev.dropOwnerY) >= 12.0f &&
                        IsEvidenceStepClear(nullptr, ev.dropOwnerX, ev.dropOwnerY, ev.dropOwnerZ, aimX, aimY, finalZ);
                    if (canSlideFromOwner) {
                        const int32_t settleMs = std::min(ev.spawnMs + 900, tMs - 50);
                        ev.path.push_back({ev.spawnMs, ev.dropOwnerX, ev.dropOwnerY, ev.dropOwnerZ});
                        ev.path.push_back({settleMs, aimX, aimY, finalZ});
                    } else {
                        ev.path.push_back({ev.spawnMs, aimX, aimY, finalZ});
                    }
                }
            }
        }
    }

    ReplayEvent rev{};
    rev.tMs = tMs;
    rev.type = "evidence_secure";
    rev.actorId = ev.securerId;
    rev.targetId = ev.id;
    rev.gadget = ev.kind;
    rev.x = ev.x; rev.y = ev.y; rev.z = ev.z;
    g_sess.arch->events.push_back(std::move(rev));
}

static void MarkEvidenceDestroyed(size_t idx, int32_t tMs) {
    if (!g_sess.arch || idx >= g_sess.arch->evidence.size()) return;
    EvidenceSnapshot& ev = g_sess.arch->evidence[idx];
    if (ev.secureMs >= 0 || ev.destroyMs >= 0 || ev.reclaimMs >= 0) return;
    ev.active = false;
    ev.destroyMs = tMs;

    ReplayEvent rev{};
    rev.tMs = tMs;
    rev.type = "evidence_destroy";
    rev.targetId = ev.id;
    rev.gadget = ev.kind;
    rev.x = ev.x; rev.y = ev.y; rev.z = ev.z;
    g_sess.arch->events.push_back(std::move(rev));
}

static void MarkEvidenceReclaimed(size_t idx, const std::string& reclaimerId, int32_t tMs) {
    if (!g_sess.arch || idx >= g_sess.arch->evidence.size()) return;
    EvidenceSnapshot& ev = g_sess.arch->evidence[idx];
    if (ev.secureMs >= 0 || ev.destroyMs >= 0 || ev.reclaimMs >= 0) return;
    ev.active = false;
    ev.reclaimMs = tMs;
    ev.reclaimerId = reclaimerId;

    // Enrich the reclaiming suspect's recent revolt event with gadget="rearm" (and weapon if available)
    if (!reclaimerId.empty()) {
        auto uIt = g_sess.unitLast.find(reclaimerId);
        if (uIt != g_sess.unitLast.end()) {
            auto& uls = uIt->second;
            if (uls.lastRevoltEventIdx < g_sess.arch->events.size() &&
                (tMs - uls.lastRevoltMs) <= 18000) {
                auto& rev = g_sess.arch->events[uls.lastRevoltEventIdx];
                if (rev.type == "revolt" && rev.actorId == reclaimerId) {
                    rev.gadget = "rearm";
                    if (rev.weapon.empty() && !uls.weapon.empty()) rev.weapon = uls.weapon;
                }
            }
        }
    }
}

static void EmitTocReportOnce(const std::string& targetId, const std::string& reporterId,
                              const std::string& stateTag, float x, float y, float z, int32_t tMs) {
    if (!g_sess.arch || targetId.empty()) return;
    if (g_sess.reportedUnits.find(targetId) != g_sess.reportedUnits.end()) return;
    g_sess.reportedUnits.insert(targetId);

    ReplayEvent rev{};
    rev.tMs = tMs;
    rev.type = "report_toc";
    rev.actorId = !reporterId.empty() ? reporterId : FindNearestLiveSwatId(x, y, z, 360.0f);
    rev.targetId = targetId;
    rev.text = stateTag;
    rev.x = x; rev.y = y; rev.z = z;
    g_sess.arch->events.push_back(std::move(rev));
}

static bool IsSwatUnitById(const std::string& uid);
static void EmitOfficerShout(AActor* officer, AActor* targetPawn, bool gunHint, int32_t tMs);
static void EmitRoeViolation(
    const std::string& actorId, const std::string& targetId,
    const std::string& code, const std::string& weaponName, bool isMelee,
    float ax, float ay, float az, float tx, float ty, float tz, bool hasTargetLoc,
    int32_t tMs);
static void PollSwatProceduresRoe(AActor* levelInfo, const ClassOffsets& lco, int32_t tMs, bool seedOnly);

static inline bool IsCurrentLevelChanging() noexcept {
    if (g_sess.levelUnloaded) return true;
    if (!IsValidPtr(g_sess.lastLevelInfo) || g_sess.lastLevelChangeOff < 0 || !g_sess.lastLevelChangeMask) return false;
    const uint8_t* flagAddr = reinterpret_cast<const uint8_t*>(g_sess.lastLevelInfo) + g_sess.lastLevelChangeOff;
    if (!IsReadableRange(flagAddr, sizeof(uint32_t))) {
        // Old LevelInfo page was unmapped during UE2 map teardown/GC -> latch levelUnloaded until next live ULevel::Tick!
        g_sess.lastLevelInfo = nullptr;
        g_sess.lastLevelChangeOff = -1;
        g_sess.lastLevelChangeMask = 0;
        g_sess.levelUnloaded = true;
        return true;
    }
    return ReadBoolProp(g_sess.lastLevelInfo, g_sess.lastLevelChangeOff, g_sess.lastLevelChangeMask);
}

static inline bool IsSampleLoopInterestingClass(const ClassOffsets& co) noexcept {
    return co.isDoor || co.isBomb || co.isBoobyTrap || co.isWorldEvidence || co.isWieldEvidence ||
           co.isEquipModel || co.isReactiveWorldObj || co.isTriggerVolume || co.isVipGoal ||
           co.isItemGoal || co.isBriefcase || co.isProjectile || co.isEmtRecord ||
           co.isSwatPlayer || co.isSwatEnemy || co.isSwatHostage || co.isSwatOfficer || co.isSniperPawn;
}

static void FlushAndLatchLevelTeardown(const char* reason, bool syncSpWrite) {
    if (g_sess.arch && g_sess.clockAnchored) {
        const int32_t durMs = CurRoundMs();
        g_sess.arch->durationMs = durMs;
        if (g_sess.mpEndTailStartQpc != 0 || g_sess.spEndTriggeredByProcEv) {
            AppendRoundEndEventIfMissing(*g_sess.arch, durMs);
        }
        RecLog("Round #%d flushing early on %s (map='%s' dur=%.1fs units=%zu frames=%zu)",
               g_sess.roundCounter, reason ? reason : "level_change",
               g_sess.mapName.c_str(), durMs * 0.001f,
               g_sess.arch->units.size(), g_sess.arch->frames.size());
        if (syncSpWrite && g_sess.lastNetMode == 0) {
            if (durMs >= static_cast<int32_t>(g_cfg.minRoundDurationSec * 1000.0f) &&
                !g_sess.arch->units.empty() && g_sess.arch->frames.size() >= 2) {
                WriteRoundJsonToDisk(*g_sess.arch);
            }
            g_sess.arch.reset();
        } else {
            EnqueueRoundArchive(std::move(g_sess.arch));
        }
    } else {
        g_sess.arch.reset();
    }
    ResetRoundEndTailState();
    g_sess.level = nullptr;
    g_sess.lastLevelInfo = nullptr;
    g_sess.lastLevelChangeOff = -1;
    g_sess.lastLevelChangeMask = 0;
    g_sess.levelUnloaded = true;
    g_sess.endedStandaloneLevel = nullptr;
    g_sess.endedStandaloneGame = nullptr;
    g_sess.endedStandaloneTs = -1.0f;
    g_sess.initialSnapshotDone = false;
    g_sess.hasHumanPlayer = false;
    g_sess.clockAnchored = false;
    g_sess.mpPostRoundBlock = false;
    g_sess.lastMpGameState = 0;
    g_sess.lastGameModePtr = nullptr;
    g_sess.lastGameModeNameIdx = -1;
    g_sess.retiredPlayerPawns.clear();
    g_sess.lastSampleQpc = QpcNow();
}

static void SampleWorldTick(ULevel* level) {
    if (!IsValidPtr(level)) return;
    // Cache VirtualQuery readable VM regions for the duration of this tick (~70-120 syscalls eliminated per tick!)
    ScopedReadableRegionCache readCacheGuard;
    ActorArrayView actors = DiscoverLevelActors(level, g_sess.actorsArrayOff);
    if (!actors.data || actors.count < 2) return;
    g_sess.actorsArrayOff = actors.offset;

    AActor* levelInfo = actors.data[0];
    if (!IsValidPtr(levelInfo) || !g_fnGetClass) return;
    // Value copy (NOT const auto&!) because BeginNewRound() below calls ClearAllReflectionCaches()!
    const ClassOffsets lco = GetClassOffsets(g_fnGetClass(reinterpret_cast<const UObject*>(levelInfo)));

    // FRTE2 SwatRepo::PreLevelChangeCleanup runs Destroy(Timer) + "obj garbage" + Destroy(Pawn) while LevelInfo.bLevelChange == true.
    // Bail out immediately (and flush any active round safely) before dereferencing any half-GC'd pawns, timers, or controllers!
    if (lco.offLevelChange >= 0 && lco.maskLevelChange &&
        ReadBoolProp(levelInfo, lco.offLevelChange, lco.maskLevelChange)) {
        FlushAndLatchLevelTeardown("LevelInfo.bLevelChange", true);
        return;
    }
    // Check NetMode: 0=Standalone, 1=DedicatedServer, 2=ListenServer, 3=Client
    const uint8_t netMode = (lco.offNetMode >= 0) ? ReadByte(levelInfo, lco.offNetMode) : 1;
    g_sess.lastNetMode = netMode;
    if (netMode == 3 || ((netMode == 0 || netMode == 2) && !g_cfg.allowListenServer)) {
        g_sess.lastSampleQpc = QpcNow();
        return; // Pure MP client or disallowed local mode -> stay dormant without poisoning reused ULevel addresses!
    }

    const std::string mapName = ResolveMapPackageName(level, levelInfo);
    if (IsEntryLevelName(mapName)) {
        // UE2 persistent GEntry ticks every frame alongside the real GLevel in Swat4.exe / Swat4X.exe!
        // Remember its ULevel* and ignore it permanently WITHOUT ever disrupting the live mission!
        g_sess.entryLevel = level;
        return;
    }
    if (IsGuiMenuMap(mapName)) {
        FlushAndLatchLevelTeardown("gui_menu_map", true);
        return;
    }

    // Only latch lastLevelInfo / clear levelUnloaded after confirming this is the real playable GLevel (never GEntry or GUI menu!)
    g_sess.lastLevelInfo = levelInfo;
    g_sess.lastLevelChangeOff = lco.offLevelChange;
    g_sess.lastLevelChangeMask = lco.maskLevelChange;
    g_sess.levelUnloaded = false;
    const float prevLevelTimeSec = g_sess.lastLevelTimeSec;
    if (lco.offTimeSeconds >= 0) {
        const float ts = ReadFloat(levelInfo, lco.offTimeSeconds);
        if (ts > 0.0f) g_sess.lastLevelTimeSec = ts;
    }

    // Pre-read current Standalone GameInfo / SwatGameState / TimeSeconds BEFORE checking endedStandaloneLevel!
    // CRITICAL: When clicking "Restart Mission" on the same map (e.g. SP-Hotel -> SP-Hotel), UE2 frees and immediately
    // reallocates ULevel at the EXACT SAME pointer address! Checking bAlreadyEnded / SwatGameState / GameInfo* / TimeSeconds
    // guarantees we stay dormant ONLY on the post-game debrief screen and ALWAYS record restarted missions!
    UObject* curGameObj = (lco.offGame >= 0) ? static_cast<UObject*>(ReadPtr(levelInfo, lco.offGame)) : nullptr;
    if (IsValidPtr(curGameObj)) g_sess.lastGameInfo = curGameObj;
    const float curLevelTsNow = (lco.offTimeSeconds >= 0) ? ReadFloat(levelInfo, lco.offTimeSeconds) : -1.0f;
    bool spEndedNow = false;
    uint8_t spGameStateNow = 0;
    if (netMode == 0 && IsValidPtr(curGameObj) && g_fnGetClass) {
        UClass* gcls = g_fnGetClass(curGameObj);
        if (IsValidPtr(gcls)) {
            const auto& gico = GetClassOffsets(gcls);
            if (gico.offAlreadyEnded >= 0 && gico.maskAlreadyEnded &&
                ReadBoolProp(curGameObj, gico.offAlreadyEnded, gico.maskAlreadyEnded)) {
                spEndedNow = true;
            }
            if (gico.offRepo >= 0) {
                UObject* repo = static_cast<UObject*>(ReadPtr(curGameObj, gico.offRepo));
                if (IsValidPtr(repo)) {
                    const auto& rco = GetClassOffsets(g_fnGetClass(repo));
                    if (rco.offGuiConfig >= 0) {
                        UObject* gc = static_cast<UObject*>(ReadPtr(repo, rco.offGuiConfig));
                        if (IsValidPtr(gc)) {
                            const auto& gcco = GetClassOffsets(g_fnGetClass(gc));
                            if (gcco.offSwatGameState >= 0) {
                                spGameStateNow = ReadByte(gc, gcco.offSwatGameState);
                                if (spGameStateNow == 5u) spEndedNow = true; // GAMESTATE_PostGame
                            }
                        }
                    }
                }
            }
        }
    }

    if (netMode == 0 && g_sess.endedStandaloneLevel != nullptr) {
        const bool sameLevelPtr = (level == g_sess.endedStandaloneLevel);
        const bool sameGamePtr = (!IsValidPtr(g_sess.endedStandaloneGame) || curGameObj == g_sess.endedStandaloneGame);
        const bool tsReset = (curLevelTsNow >= 0.0f && g_sess.endedStandaloneTs > 2.0f &&
                              curLevelTsNow + 1.5f < g_sess.endedStandaloneTs);
        if (spEndedNow || (sameLevelPtr && sameGamePtr && !tsReset)) {
            g_sess.lastSampleQpc = QpcNow();
            return; // Still on Single-Player debriefing screen / unloading previous mission
        }
        // New or restarted Single-Player mission detected (even at the exact same ULevel* heap address!)
        g_sess.endedStandaloneLevel = nullptr;
        g_sess.endedStandaloneGame = nullptr;
        g_sess.endedStandaloneTs = -1.0f;
    }

    // Detect map change or same-map SP restart (reset MP post-round latch across map loads!)
    const bool levelOrMapChanged = (g_sess.level != level || g_sess.mapName != mapName);
    if (levelOrMapChanged) {
        g_sess.mpPostRoundBlock = false;
        g_sess.lastMpGameState = 0;
        g_sess.lastNetRoundInProg = false;
        g_sess.lastGameModePtr = nullptr;
        g_sess.lastGameModeNameIdx = -1;
    }
    if (levelOrMapChanged ||
        (netMode == 0 && (!g_sess.arch || (curLevelTsNow >= 0.0f && prevLevelTimeSec > 4.0f && curLevelTsNow + 2.5f < prevLevelTimeSec)))) {
        BeginNewRound(level, levelInfo, mapName, "map_change");
    }

    // Check SwatRepo.NetRoundInProgress & SwatGUIConfig.SwatGameState (both MP & SP) + SwatGameInfo.bAlreadyEnded
    bool mpHasNetRoundInProg = false;
    bool mpNetRoundInProg = true;
    uint8_t curGameState = 0;
    bool curAlreadyEnded = false;
    bool mpWaitingForPlayers = false;
    bool finalizeMpRoundAfterSample = false;
    const char* mpFinalizeReason = nullptr;
    bool finalizeSpRoundAfterSample = false;
    UObject* spEndGameObj = nullptr;
    if (UObject* gri = ResolveLiveGRI(levelInfo, lco)) {
        UClass* griCls = g_fnGetClass(gri);
        if (IsValidPtr(griCls)) {
            const auto& gco = GetClassOffsets(griCls);
            if (gco.offWaiting >= 0 && gco.maskWaiting && ReadBoolProp(gri, gco.offWaiting, gco.maskWaiting)) {
                mpWaitingForPlayers = true;
            }
        }
    }
    if (lco.offGame >= 0) {
        UObject* game = static_cast<UObject*>(ReadPtr(levelInfo, lco.offGame));
        if (IsValidPtr(game)) {
            const auto& gico = GetClassOffsets(g_fnGetClass(game));
            if (gico.offAlreadyEnded >= 0 && gico.maskAlreadyEnded &&
                ReadBoolProp(game, gico.offAlreadyEnded, gico.maskAlreadyEnded)) {
                curAlreadyEnded = true;
            }
            if (gico.offRepo >= 0) {
                UObject* repo = static_cast<UObject*>(ReadPtr(game, gico.offRepo));
                if (IsValidPtr(repo)) {
                    const auto& rco = GetClassOffsets(g_fnGetClass(repo));
                    if (rco.offGuiConfig >= 0) {
                        UObject* gc = static_cast<UObject*>(ReadPtr(repo, rco.offGuiConfig));
                        if (IsValidPtr(gc)) {
                            const auto& gcco = GetClassOffsets(g_fnGetClass(gc));
                            if (gcco.offSwatGameState >= 0) {
                                curGameState = ReadByte(gc, gcco.offSwatGameState);
                            }
                        }
                    }
                    if (rco.offNetRoundInProg >= 0 && rco.maskNetRoundInProg) {
                        mpHasNetRoundInProg = true;
                        mpNetRoundInProg = ReadBoolProp(repo, rco.offNetRoundInProg, rco.maskNetRoundInProg);
                    }
                }
            }

            if (netMode != 0) {
                UObject* curGameModePtr = (gico.offGameMode >= 0) ? static_cast<UObject*>(ReadPtr(game, gico.offGameMode)) : nullptr;
                const int32_t curGmNameIdx = IsValidPtr(curGameModePtr) ? ReadInt32(curGameModePtr, 0x20) : -1;
                // Detect MP NetQuickStartNextRound() / PerformQuickRoundReset() (SwatGameInfo::InitializeGameMode spawns a new GameMode!)
                // Checks BOTH pointer AND UObject::Name.Index to catch same-address heap reuse after obj garbage!
                const bool gmChanged = IsValidPtr(curGameModePtr) && IsValidPtr(g_sess.lastGameModePtr) &&
                    (curGameModePtr != g_sess.lastGameModePtr ||
                     (g_sess.lastGameModeNameIdx >= 0 && curGmNameIdx >= 0 && curGmNameIdx != g_sess.lastGameModeNameIdx));
                if (gmChanged) {
                    if (g_sess.arch && g_sess.clockAnchored) {
                        const int32_t endMs = CurRoundMs();
                        RecLog("Round #%d ended on MP GameMode reset (dur=%.1fs units=%zu frames=%zu)",
                               g_sess.arch->roundNumber, endMs * 0.001f, g_sess.arch->units.size(), g_sess.arch->frames.size());
                        AppendRoundEndEventIfMissing(*g_sess.arch, endMs);
                        g_sess.arch->durationMs = endMs;
                        EnqueueRoundArchive(std::move(g_sess.arch));
                    } else {
                        g_sess.arch.reset();
                    }
                    ResetRoundEndTailState();
                    g_sess.mpPostRoundBlock = false;
                    g_sess.initialSnapshotDone = false;
                    g_sess.hasHumanPlayer = false;
                    g_sess.clockAnchored = false;
                    BeginNewRound(level, levelInfo, mapName, "gamemode_reset");
                }
                if (IsValidPtr(curGameModePtr)) {
                    g_sess.lastGameModePtr = curGameModePtr;
                    g_sess.lastGameModeNameIdx = curGmNameIdx;
                    // Pure-memory Smash & Grab extraction detector (belt-and-suspenders with ItemGoalBase::Touch!)
                    if (!g_sess.briefcaseGoalEmitted && g_sess.arch && g_sess.clockAnchored) {
                        UClass* gmCls = g_fnGetClass(curGameModePtr);
                        if (IsValidPtr(gmCls)) {
                            const auto& gmco = GetClassOffsets(gmCls);
                            if (gmco.offSgGoalAchieved >= 0 && gmco.maskSgGoalAchieved &&
                                ReadBoolProp(curGameModePtr, gmco.offSgGoalAchieved, gmco.maskSgGoalAchieved)) {
                                g_sess.briefcaseGoalEmitted = true;
                                ReplayEvent bev{};
                                bev.tMs = CurRoundMs();
                                bev.type = "briefcase_goal";
                                bev.actorId = g_sess.briefcaseHolderId;
                                bev.x = g_sess.briefcaseX; bev.y = g_sess.briefcaseY; bev.z = g_sess.briefcaseZ;
                                for (const auto& p : g_sess.arch->pois) {
                                    if (p.kind == "item_goal") { bev.x = p.x; bev.y = p.y; bev.z = p.z; break; }
                                }
                                g_sess.arch->events.push_back(std::move(bev));
                            }
                        }
                    }
                }

                // Unlock post-round block ONLY when a new MP round genuinely begins
                if (g_sess.mpPostRoundBlock) {
                    const bool netProgRising = (mpHasNetRoundInProg && !g_sess.lastNetRoundInProg && mpNetRoundInProg);
                    const bool stateEnteredMid = (curGameState == 4u && g_sess.lastMpGameState != 0 && g_sess.lastMpGameState != 4u);
                    if (netProgRising || stateEnteredMid) {
                        g_sess.mpPostRoundBlock = false;
                    }
                }

                const bool tailActiveNow = (g_sess.mpEndTailStartQpc != 0);
                const bool needTailQpc = tailActiveNow || curAlreadyEnded || g_sess.mpEndTailTriggeredByProcEv;
                const int64_t evalQpc = needTailQpc ? QpcNow() : 0;
                MpEndEvalInput evalIn{};
                evalIn.hasNetRoundInProg = mpHasNetRoundInProg;
                evalIn.lastNetRoundInProg = g_sess.lastNetRoundInProg;
                evalIn.curNetRoundInProg = mpNetRoundInProg;
                evalIn.curGameState = curGameState;
                evalIn.curAlreadyEnded = curAlreadyEnded;
                evalIn.tailActive = tailActiveNow;
                evalIn.tailSawAlreadyEnded = g_sess.mpEndTailSawAlreadyEnded;
                evalIn.tailTriggeredByProcEv = g_sess.mpEndTailTriggeredByProcEv;
                evalIn.tailElapsedUs = tailActiveNow ? QpcUs(evalQpc - g_sess.mpEndTailStartQpc) : 0;
                evalIn.tailMaxUs = kMpPostEndTailUs;
                const MpEndDecision mpDecision = (g_sess.arch && g_sess.clockAnchored)
                    ? EvaluateMpRoundEndTick(evalIn)
                    : MpEndDecision::Continue;

                if (mpDecision == MpEndDecision::EnterOrContinueTail) {
                    if (g_sess.mpEndTailStartQpc == 0) {
                        g_sess.mpEndTailStartQpc = evalQpc;
                        RecLog("Round #%d entered MP post-end tail (NetInProg=%d SwatGameState=%u bAlreadyEnded=%d tail=%.1fs dur=%.1fs)",
                               g_sess.arch->roundNumber, mpNetRoundInProg ? 1 : 0,
                               static_cast<unsigned>(curGameState), curAlreadyEnded ? 1 : 0,
                               kMpPostEndTailUs * 1e-6f, CurRoundMs() * 0.001f);
                    }
                    if (curAlreadyEnded) g_sess.mpEndTailSawAlreadyEnded = true;
                } else if (mpDecision == MpEndDecision::FinalizeAfterSample) {
                    finalizeMpRoundAfterSample = true;
                    mpFinalizeReason = (tailActiveNow && evalIn.tailElapsedUs >= evalIn.tailMaxUs &&
                                        curGameState == 4u && (!mpHasNetRoundInProg || mpNetRoundInProg))
                        ? "tail_elapsed"
                        : "state_or_net_end";
                } else if (mpDecision == MpEndDecision::FinalizeBeforeSample) {
                    const int32_t endMs = CurRoundMs();
                    RecLog("Round #%d ended on MP bAlreadyEnded reset during tail (dur=%.1fs units=%zu frames=%zu)",
                           g_sess.arch->roundNumber, endMs * 0.001f, g_sess.arch->units.size(), g_sess.arch->frames.size());
                    AppendRoundEndEventIfMissing(*g_sess.arch, endMs);
                    g_sess.arch->durationMs = endMs;
                    EnqueueRoundArchive(std::move(g_sess.arch));
                    ResetRoundEndTailState();
                    g_sess.mpPostRoundBlock = false;
                    g_sess.initialSnapshotDone = false;
                    g_sess.hasHumanPlayer = false;
                    g_sess.clockAnchored = false;
                    g_sess.lastRoundEndWallMs = GetTickCount64();
                    BeginNewRound(level, levelInfo, mapName, "already_ended_reset");
                } else if (!g_sess.lastNetRoundInProg && mpHasNetRoundInProg && mpNetRoundInProg) {
                    g_sess.mpPostRoundBlock = false;
                    if (!g_sess.arch || !g_sess.clockAnchored) {
                        BeginNewRound(level, levelInfo, mapName, "net_round_start");
                    } else {
                        const int32_t endMs = CurRoundMs();
                        g_sess.arch->durationMs = endMs;
                        EnqueueRoundArchive(std::move(g_sess.arch));
                        BeginNewRound(level, levelInfo, mapName, "net_round_start");
                    }
                }
                if (mpHasNetRoundInProg) g_sess.lastNetRoundInProg = mpNetRoundInProg;
                if (curGameState != 0) g_sess.lastMpGameState = curGameState;
            } else {
                const bool spEnded = (curAlreadyEnded || curGameState == 5u || g_sess.spEndTriggeredByProcEv);
                if (spEnded && g_sess.arch && g_sess.clockAnchored) {
                    // Defer finalization until AFTER this tick's full unit/weapon/death/objective sampling completes!
                    finalizeSpRoundAfterSample = true;
                    spEndGameObj = game;
                }
            }
        }
    }

    // Check GRI.RoundTime jump (MP quick round restart without map reload!)
    // CRITICAL: Never treat PostGameTimeLimit / MPMissionReadyTime countdowns (e.g. RoundTime jumping 0->30 when
    // entering GAMESTATE_PostGame or PreGame) as a live round restart, or it would cancel finalizeMpRoundAfterSample
    // on MPPostMissionTime<5s servers and spuriously unlock mpPostRoundBlock during PostGame!
    if (UObject* gri = ResolveLiveGRI(levelInfo, lco)) {
        UClass* griCls = g_fnGetClass(gri);
        if (IsValidPtr(griCls)) {
            const auto& gco = GetClassOffsets(griCls);
            if (gco.offRoundTime >= 0) {
                const int32_t rt = ReadInt32(gri, gco.offRoundTime);
                const bool allowRoundTimerReset =
                    !finalizeMpRoundAfterSample &&
                    !finalizeSpRoundAfterSample &&
                    !curAlreadyEnded &&
                    !(curGameState != 0 && curGameState != 4u) &&
                    !(mpHasNetRoundInProg && !mpNetRoundInProg);
                if (allowRoundTimerReset &&
                    g_sess.lastRoundTimeSec >= 0 && rt > g_sess.lastRoundTimeSec + 15 &&
                    (!g_sess.arch || CurRoundMs() > 5000)) {
                    if (g_sess.arch && g_sess.clockAnchored && g_sess.mpEndTailStartQpc != 0) {
                        AppendRoundEndEventIfMissing(*g_sess.arch, CurRoundMs());
                    }
                    g_sess.mpPostRoundBlock = false;
                    BeginNewRound(level, levelInfo, mapName, "round_timer_reset");
                }
                g_sess.lastRoundTimeSec = rt;
            }
        }
    }

    // In MP, do NOT create a new standby archive or anchor while in PreGame / PostGame / WaitingForPlayers / post-round cooldown!
    // Prevents abnormal round ends (e.g. player disconnects mid-round leaving a corpse) from starting a bogus 2nd round.
    if (netMode != 0 && !g_sess.clockAnchored) {
        const bool mpRoundReady =
            !g_sess.mpPostRoundBlock &&
            !curAlreadyEnded &&
            !mpWaitingForPlayers &&
            !(curGameState != 0 && curGameState != 4u) && // Must be GAMESTATE_MidGame (4) when known
            !(mpHasNetRoundInProg && !mpNetRoundInProg);
        if (!mpRoundReady) {
            g_sess.lastSampleQpc = QpcNow();
            return;
        }
    }

    if (!g_sess.arch) {
        BeginNewRound(level, levelInfo, mapName, "standby");
    }

    const uint64_t nowMs = GetTickCount64();
    const int64_t nowQpc = QpcNow();
    g_sess.lastSampleQpc = nowQpc;
    g_sess.lastFastPollQpc = nowQpc;

    // Single-Player (NetMode==0) ESC-pause freeze: stop replay timeline while paused so replays never contain dead pause gaps!
    // Skip pause return when finalizing the SP round so UE2's PostGame pause never swallows the final authoritative frame!
    if (netMode == 0 && !finalizeSpRoundAfterSample) {
        bool pausedNow = false;
        if (lco.offPauser >= 0 && IsValidPtr(ReadPtr(levelInfo, lco.offPauser))) {
            pausedNow = true;
        }
        if (!pausedNow && lco.offPlayersOnly >= 0 && lco.maskPlayersOnly &&
            ReadBoolProp(levelInfo, lco.offPlayersOnly, lco.maskPlayersOnly)) {
            pausedNow = true;
        }
        if (lco.offTimeSeconds >= 0) {
            const float curTs = ReadFloat(levelInfo, lco.offTimeSeconds);
            if (g_sess.pauseCheckLastTs >= 0.0f) {
                if (curTs > g_sess.pauseCheckLastTs + 0.0005f) {
                    g_sess.pauseCheckLastTs = curTs;
                    g_sess.pauseCheckLastQpc = nowQpc;
                } else if (!pausedNow && g_sess.pauseCheckLastQpc > 0 && QpcUs(nowQpc - g_sess.pauseCheckLastQpc) >= 180000) {
                    pausedNow = true;
                }
            } else {
                g_sess.pauseCheckLastTs = curTs;
                g_sess.pauseCheckLastQpc = nowQpc;
            }
        }
        if (pausedNow) {
            if (!g_sess.clockAnchored) {
                g_sess.roundStartQpc = nowQpc;
            } else if (!g_sess.isPaused) {
                g_sess.isPaused = true;
                g_sess.pauseStartQpc = nowQpc;
            }
            return;
        } else if (g_sess.isPaused) {
            if (g_sess.pauseStartQpc > 0 && nowQpc > g_sess.pauseStartQpc) {
                g_sess.pausedTotalQpc += (nowQpc - g_sess.pauseStartQpc);
            }
            g_sess.pauseStartQpc = 0;
            g_sess.isPaused = false;
        }
    } else if (g_sess.isPaused) {
        g_sess.pauseStartQpc = 0;
        g_sess.isPaused = false;
    }

    // Quick pre-scan: distinguish ALIVE controlled human players (required to anchor a new round)
    // vs CONNECTED human players (still have a live Controller, even if dead in combat).
    // Also record every live controlled human Pawn's identity so lingering dead corpses from prior
    // lives are immediately superseded even if they appear earlier in Level.Actors than the respawn Pawn!
    struct LiveHumanInfo {
        AActor* pawn = nullptr;
        int32_t swatPlayerId = 0;
        int32_t priPlayerId = -1;
        std::string name;
        std::string team;
    };
    struct ConnectedPcInfo {
        int32_t swatPlayerId = 0;
        int32_t priPlayerId = -1;
        std::string name;
        std::string cleanName;
        std::string team;
        std::string squad;
        bool hasTeam = false;
        bool hasLeaderProp = false;
        bool isLeader = false;
        bool isSpectator = false;
        bool onlySpectator = false;
        bool hasLivePawn = false;
        bool effectiveSpectator = false;
    };
    std::vector<LiveHumanInfo> liveHumanInfos;
    std::vector<ConnectedPcInfo> connectedPcs;
    auto& interestingActors = g_sess.scratchInterestingActors;
    interestingActors.clear();
    if (interestingActors.capacity() < 256) interestingActors.reserve(256);
    int32_t curAliveHumanPlayers = 0;
    int32_t curConnectedHumanPlayers = 0;
    for (int32_t i = 1; i < actors.count; ++i) {
        AActor* a = actors.data[i];
        if (!IsValidPtr(a)) continue;
        UClass* cls = g_fnGetClass(reinterpret_cast<const UObject*>(a));
        if (!IsValidPtr(cls)) continue;
        const auto& co = GetClassOffsets(cls);
        if (!IsActorLive(a, co)) continue;
        if (IsSampleLoopInterestingClass(co)) {
            interestingActors.push_back({a, cls, &co});
        }

        if (co.isPlayerController && co.offPRI >= 0) {
            AActor* pri = static_cast<AActor*>(ReadPtr(a, co.offPRI));
            if (IsValidPtr(pri) && g_fnGetClass) {
                UClass* pcls = g_fnGetClass(reinterpret_cast<const UObject*>(pri));
                if (IsValidPtr(pcls)) {
                    const auto& pco = GetClassOffsets(pcls);
                    if (IsActorLive(pri, pco)) {
                        ConnectedPcInfo pc{};
                        if (pco.offSwatPlayerId >= 0) {
                            const int32_t spid = ReadInt32(pri, pco.offSwatPlayerId);
                            if (spid > 0 && spid < 1000000) pc.swatPlayerId = spid;
                        }
                        if (pco.offPlayerId >= 0) {
                            const int32_t pid = ReadInt32(pri, pco.offPlayerId);
                            if (pid >= 0 && pid < 1000000) pc.priPlayerId = pid;
                        }
                        if (pco.offPlayerName >= 0) {
                            pc.name = ReadFStringProp(pri, pco.offPlayerName);
                            pc.cleanName = StripSpecNameSuffix(pc.name);
                        }
                        if (pco.offPriLeader >= 0 && pco.maskPriLeader) {
                            pc.hasLeaderProp = true;
                            pc.isLeader = ReadBoolProp(pri, pco.offPriLeader, pco.maskPriLeader);
                        }
                        if (pco.offPriSpec >= 0 && pco.maskPriSpec) {
                            pc.isSpectator = ReadBoolProp(pri, pco.offPriSpec, pco.maskPriSpec);
                        }
                        if (pco.offPriOnlySpec >= 0 && pco.maskPriOnlySpec) {
                            pc.onlySpectator = ReadBoolProp(pri, pco.offPriOnlySpec, pco.maskPriOnlySpec);
                        }
                        if (pco.offTeamObj >= 0) {
                            UObject* tmObj = static_cast<UObject*>(ReadPtr(pri, pco.offTeamObj));
                            if (IsValidPtr(tmObj)) {
                                bool tmAuth = false;
                                int32_t tmNum = -1;
                                const bool coopSess = (g_sess.arch && g_sess.arch->isCoop);
                                if (ResolveTeamFromTeamInfo(tmObj, coopSess, pc.team, pc.squad, tmAuth, tmNum)) {
                                    pc.hasTeam = true;
                                }
                            }
                        }
                        if (co.offControllerPawn >= 0) {
                            AActor* cp = static_cast<AActor*>(ReadPtr(a, co.offControllerPawn));
                            if (IsValidPtr(cp) && g_fnGetClass) {
                                UClass* cpCls = g_fnGetClass(reinterpret_cast<const UObject*>(cp));
                                if (IsValidPtr(cpCls)) {
                                    const auto& cpCo = GetClassOffsets(cpCls);
                                    if (cpCo.isSwatPlayer && IsActorLive(cp, cpCo)) {
                                        const int32_t cpHp = (cpCo.offHealth >= 0) ? ReadInt32(cp, cpCo.offHealth) : 100;
                                        if (cpHp > 0) pc.hasLivePawn = true;
                                    }
                                }
                            }
                        }
                        if (pc.swatPlayerId > 0 || pc.priPlayerId >= 0 || !pc.name.empty()) {
                            connectedPcs.push_back(std::move(pc));
                        }
                    }
                }
            }
            continue;
        }
        if (!co.isSwatPlayer) continue;

        bool hasLiveCtrl = (co.offController < 0);
        if (co.offController >= 0) {
            AActor* ctrl = static_cast<AActor*>(ReadPtr(a, co.offController));
            if (IsValidPtr(ctrl) && g_fnGetClass) {
                UClass* ccls = g_fnGetClass(reinterpret_cast<const UObject*>(ctrl));
                if (IsValidPtr(ccls) && IsActorLive(ctrl, GetClassOffsets(ccls))) {
                    hasLiveCtrl = true;
                }
            }
        }
        const int32_t hp = (co.offHealth >= 0) ? ReadInt32(a, co.offHealth) : 100;
        const bool isIncap = (co.offIsIncapacitated >= 0 && co.maskIsIncapacitated &&
                              ReadBoolProp(a, co.offIsIncapacitated, co.maskIsIncapacitated));
        if (hasLiveCtrl) {
            ++curConnectedHumanPlayers;
            const ResolvedPlayerId rid = ResolvePlayerIdentity(a, co, true);
            const std::string cleanNm = StripSpecNameSuffix(rid.name);
            const bool aliveNow = (hp > 0 && !isIncap);
            if (aliveNow) {
                ++curAliveHumanPlayers;
                liveHumanInfos.push_back({a, rid.swatPlayerId, rid.priPlayerId, rid.name, rid.team});
            }
            // Merge into existing PlayerController entry (preserving authoritative PRI spectator flags!) or append fallback
            bool mergedPc = false;
            for (auto& pc : connectedPcs) {
                if (SameHumanPlayer(pc.swatPlayerId, pc.priPlayerId, pc.cleanName,
                                    rid.swatPlayerId, rid.priPlayerId, cleanNm)) {
                    if (aliveNow) pc.hasLivePawn = true;
                    mergedPc = true;
                    break;
                }
            }
            if (!mergedPc) {
                ConnectedPcInfo fb{};
                fb.swatPlayerId = rid.swatPlayerId;
                fb.priPlayerId = rid.priPlayerId;
                fb.name = rid.name;
                fb.cleanName = cleanNm;
                fb.hasLivePawn = aliveNow;
                connectedPcs.push_back(std::move(fb));
            }
        }
    }
    int32_t curConnectedNonSpecPcs = 0;
    for (auto& pc : connectedPcs) {
        if (!pc.hasLivePawn) {
            for (const auto& lh : liveHumanInfos) {
                if (SameHumanPlayer(pc.swatPlayerId, pc.priPlayerId, pc.cleanName,
                                    lh.swatPlayerId, lh.priPlayerId, StripSpecNameSuffix(lh.name))) {
                    pc.hasLivePawn = true;
                    break;
                }
            }
        }
        // Authoritative spectator check matching LiveActor.uc + MarkMod/AMMod (never misclassifies alive combat pawns!)
        pc.effectiveSpectator = !pc.hasLivePawn &&
                                (pc.onlySpectator || pc.isSpectator || HasSpecNameSuffix(pc.name));
        if (!pc.effectiveSpectator) ++curConnectedNonSpecPcs;
    }
    if (curConnectedHumanPlayers == 0 && curConnectedNonSpecPcs > 0) {
        // Dead combat players waiting for PVP respawn wave or CO-OP round finish still have a live non-spectator PlayerController
        curConnectedHumanPlayers = curConnectedNonSpecPcs;
    }

    if (!g_sess.clockAnchored) {
        if (curAliveHumanPlayers == 0) {
            // Dedicated server idle/briefing/corpses before live players spawn: hold timeline at t=0
            g_sess.roundStartQpc = nowQpc;
            return;
        }
        // First ALIVE human player just spawned! Anchor t=0 right here and take fresh door/POI snapshot
        g_sess.clockAnchored = true;
        g_sess.hasHumanPlayer = true;
        g_sess.humanEmptySinceMs = 0;
        g_sess.roundCounter++;
        g_sess.arch->roundNumber = g_sess.roundCounter;
        {
            WinLockGuard lk(g_healthLock);
            g_health.roundNumber = g_sess.roundCounter;
            g_health.recording = true;
        }
        SignalHealthWrite();
        g_sess.roundStartQpc = nowQpc;
        g_sess.pausedTotalQpc = 0;
        g_sess.pauseStartQpc = 0;
        g_sess.isPaused = false;
        g_sess.initialSnapshotDone = false;
        g_sess.doorByPtr.clear();
        g_sess.liveDoors.clear();
        g_sess.liveMovers.clear();
        g_sess.moverButtons.clear();
        g_sess.trapIdByPtr.clear();
        g_sess.liveTraps.clear();
        g_sess.propIdByPtr.clear();
        g_sess.nonExplosiveRwoChecked.clear();
        g_sess.liveProps.clear();
        g_sess.zoneIdByPtr.clear();
        g_sess.liveZones.clear();
        g_sess.liveObjectives.clear();
        g_sess.poiByPtr.clear();
        g_sess.briefcasePtr = nullptr;
        g_sess.briefcaseHolderId.clear();
        g_sess.briefcaseKnown = false;
        g_sess.vipExtractEmitted = false;
        g_sess.briefcaseGoalEmitted = false;
        g_sess.procSeenVictims.clear();
        g_sess.procPrevInfCount.clear();
        g_sess.procPrevFlag.clear();
        g_sess.pureSpectators.clear();
        g_sess.nextSpectatorSeq = 1;
        g_sess.nextDoorSeq = 1;
        g_sess.nextTrapSeq = 1;
        g_sess.nextPropSeq = 1;
        g_sess.nextZoneSeq = 1;
        g_sess.lastObjPollMs = -999999;
        g_sess.lastTimedObjSec = -1;
        g_sess.arch->initialDoors.clear();
        g_sess.arch->initialMovers.clear();
        g_sess.arch->initialTraps.clear();
        g_sess.arch->initialProps.clear();
        g_sess.arch->initialZones.clear();
        g_sess.arch->initialObjectives.clear();
        g_sess.arch->pois.clear();
        g_sess.arch->profTicks = 0;
        g_sess.arch->profSamples = 0;
        g_sess.arch->profTotalUs = 0;
        g_sess.arch->profMaxUs = 0;
        g_sess.arch->profOver500Us = 0;
        g_sess.arch->profOver1000Us = 0;
        // Refresh real in-game server name & timestamp to actual round kickoff
        {
            std::string liveSrvName = ResolveLiveServerName(levelInfo, lco, netMode);
            if (!liveSrvName.empty()) {
                g_sess.arch->serverName = liveSrvName;
                WinLockGuard lk(g_healthLock);
                g_health.serverName = liveSrvName;
            }
        }
        SYSTEMTIME st{};
        GetLocalTime(&st);
        char isoBuf[64] = {}, stampBuf[32] = {};
        std::snprintf(isoBuf, sizeof(isoBuf), "%04u-%02u-%02uT%02u:%02u:%02u",
                      st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        std::snprintf(stampBuf, sizeof(stampBuf), "%04u%02u%02u_%02u%02u%02u",
                      st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        g_sess.arch->startedIso = isoBuf;
        g_sess.arch->fileStamp = stampBuf;
        RecLog("Round #%d live gameplay anchored (aliveHumans=%d, map='%s', mode='%s', serverName='%s')",
               g_sess.arch->roundNumber, curAliveHumanPlayers, mapName.c_str(), g_sess.arch->mode.c_str(),
               g_sess.arch->serverName.c_str());
    } else if (curConnectedHumanPlayers == 0) {
        if (finalizeSpRoundAfterSample || finalizeMpRoundAfterSample) {
            // Already scheduled to finalize right after sampling this tick!
        } else if (g_sess.mpEndTailStartQpc != 0) {
            // Round already ended and all human players left during the 5.0s tail -> finish sampling this tick and close immediately!
            finalizeMpRoundAfterSample = true;
            mpFinalizeReason = "all_humans_left_in_tail";
        } else if (g_sess.humanEmptySinceMs == 0) {
            // All human players disconnected (Controller gone; lingering dead corpses do NOT count) -> auto-save after 3s grace
            g_sess.humanEmptySinceMs = nowMs;
        } else if ((nowMs - g_sess.humanEmptySinceMs) >= 3000) {
            const int32_t dur = CurRoundMs();
            RecLog("All human players left map='%s' (dur=%.1fs units=%zu frames=%zu) -> finalizing replay",
                   mapName.c_str(), dur * 0.001f, g_sess.arch->units.size(), g_sess.arch->frames.size());
            g_sess.arch->durationMs = dur;
            EnqueueRoundArchive(std::move(g_sess.arch));
            ResetRoundEndTailState();
            g_sess.initialSnapshotDone = false;
            g_sess.hasHumanPlayer = false;
            g_sess.clockAnchored = false;
            g_sess.humanEmptySinceMs = 0;
            return;
        }
    } else {
        g_sess.humanEmptySinceMs = 0;
    }

    const int32_t tMs = CurRoundMs();
    ReplayFrame frame{};
    frame.tMs = tMs;

    const bool doInitialSnap = (!g_sess.initialSnapshotDone);
    const bool invRefreshThisTick = g_sess.forceInvRefresh;
    g_sess.forceInvRefresh = false;

    // Track which projectiles, units & CO-OP collectible evidence are still alive this sample
    // Reuse session-scoped scratch sets (eliminates ~115,000 heap alloc/free cycles/hour & avoids VEH longjmp leaks!)
    auto& seenProjs = g_sess.scratchSeenProjs;
    auto& seenEvidence = g_sess.scratchSeenEvidence;
    auto& seenUnitPtrs = g_sess.scratchSeenUnitPtrs;
    auto& sampledUnitIdsThisTick = g_sess.scratchSampledUnitIds;
    seenProjs.clear();
    seenEvidence.clear();
    seenUnitPtrs.clear();
    sampledUnitIdsThisTick.clear();
    AActor* foundBriefcaseActor = nullptr;
    const ClassOffsets* foundBriefcaseCo = nullptr;
    const bool trackCoopEvidence = (g_sess.arch && g_sess.arch->isCoop);
    struct PostStunFixItem {
        std::string unitId;
        int32_t frameIdx = -1;
        FVector loc{};
        float yawDeg = 0.0f;
        int32_t hp = 0;
        uint32_t flags = 0;
        std::string activeWeapon;
        std::string activeAmmo;
        std::string invStr;
        bool checkStung = false;
        bool checkGas = false;
        bool checkPepper = false;
        bool stungGoalChecked = false;
        bool stungGoalHasGrenade = false;
        bool stungRefreshed = false;
        bool deferredStungRefresh = false;
        bool gasRefreshed = false;
        bool isEnemy = false;
        bool isHostage = false;
        bool isOfficerOrPlayer = false;
        bool isSwatVictim = false;
    };
    std::vector<PostStunFixItem> postStunFixes;

    for (const auto& ia : interestingActors) {
        AActor* a = ia.actor;
        UClass* cls = ia.cls;
        const auto& co = *ia.co;

        // 1. Dynamic Doors: initial per-round snapshot (diff pass runs below via liveDoors)
        if (co.isDoor) {
            auto dit = g_sess.doorByPtr.find(a);
            if (dit == g_sess.doorByPtr.end()) {
                if (doInitialSnap || g_sess.initialSnapshotDone) {
                    DoorSnapshot d{};
                    ReadDoorState(a, co, d);
                    if (d.interactive) {
                        d.id = "D" + std::to_string(g_sess.nextDoorSeq++);
                        if (d.trapped && IsValidPtr(d.trapPtr) && g_fnGetClass) {
                            UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(d.trapPtr));
                            if (IsValidPtr(tcls)) {
                                d.trapId = RegisterTrapOrBomb(d.trapPtr, GetClassOffsets(tcls), d.id);
                            }
                        }
                        const size_t idx = g_sess.arch->initialDoors.size();
                        g_sess.arch->initialDoors.push_back(d);
                        g_sess.doorByPtr[a] = idx;
                        g_sess.liveDoors[d.id] = d;
                    }
                }
            }
            continue;
        }

        // 2. Interactive Bombs, BoobyTraps, TriggerVolumes & POIs
        if (co.isBomb || co.isBoobyTrap) {
            if (g_sess.trapIdByPtr.find(a) == g_sess.trapIdByPtr.end()) {
                std::string linkedDoor;
                if (co.isBoobyTrap && co.offTrapDoor >= 0) {
                    AActor* td = static_cast<AActor*>(ReadPtr(a, co.offTrapDoor));
                    auto dpit = g_sess.doorByPtr.find(td);
                    if (dpit != g_sess.doorByPtr.end() && dpit->second < g_sess.arch->initialDoors.size()) {
                        linkedDoor = g_sess.arch->initialDoors[dpit->second].id;
                    }
                }
                RegisterTrapOrBomb(a, co, linkedDoor);
            }
            if (doInitialSnap && co.isBomb) {
                const FVector loc = ReadVec(a, co.offLoc);
                if (std::isfinite(loc.X) && std::isfinite(loc.Y)) {
                    PoiSnapshot p{};
                    p.kind = "bomb";
                    p.label = GetObjNameUtf8(reinterpret_cast<const UObject*>(a));
                    p.x = loc.X; p.y = loc.Y; p.z = loc.Z;
                    g_sess.arch->pois.push_back(std::move(p));
                }
            }
            continue;
        }
        // 2b. CO-OP Collectible Evidence (Static/Animated/Karma/Reactive Drugs & Objects + Suspect-Dropped Weapons & Wieldable Evidence)
        if (trackCoopEvidence && (co.isWorldEvidence || co.isWieldEvidence || co.isEquipModel)) {
            if (co.isEquipModel) {
                // Ultra-fast hot-path reject for held/holstered weapons (99% of models)
                const bool dropped = (co.offIsDropped >= 0 && co.maskIsDropped &&
                                      ReadBoolProp(a, co.offIsDropped, co.maskIsDropped));
                if (!dropped) continue;
            }
            const bool hidden = (co.offHidden >= 0 && co.maskHidden && ReadBoolProp(a, co.offHidden, co.maskHidden));
            const bool secured = (co.offEvSecured >= 0 && co.maskEvSecured && ReadBoolProp(a, co.offEvSecured, co.maskEvSecured));
            const bool destroyed = (co.offEvDestroyed >= 0 && co.maskEvDestroyed && ReadBoolProp(a, co.offEvDestroyed, co.maskEvDestroyed));
            const int32_t evNameIdx = ReadInt32(a, 0x20);
            auto eit = g_sess.evidenceByPtr.find(a);
            if (eit != g_sess.evidenceByPtr.end()) {
                bool detachOld = (eit->second >= g_sess.arch->evidence.size());
                if (!detachOld) {
                    EvidenceSnapshot& oldEv = g_sess.arch->evidence[eit->second];
                    const bool recycled = IsEvidenceBindingStale(oldEv, a, cls, evNameIdx);
                    const bool redroppedAfterReclaim = (!oldEv.active && oldEv.reclaimMs >= 0 && !hidden && !secured && !destroyed);
                    if (recycled || redroppedAfterReclaim) {
                        // Detach old entry (if recycled while active, seenEvidence won't contain old identity so cleanup finalizes it!)
                        if (!oldEv.active) oldEv.actorPtr = nullptr;
                        detachOld = true;
                    }
                }
                if (detachOld) {
                    g_sess.evidenceByPtr.erase(eit);
                    eit = g_sess.evidenceByPtr.end();
                }
            }
            if (eit != g_sess.evidenceByPtr.end()) {
                seenEvidence.insert(PackActorIdentity(a, evNameIdx));
                EvidenceSnapshot& ev = g_sess.arch->evidence[eit->second];
                if (ev.active) {
                    if (secured || (co.isEquipModel && hidden) || (co.isWorldEvidence && hidden)) {
                        MarkEvidenceSecured(eit->second, "", tMs);
                    } else if (destroyed) {
                        MarkEvidenceDestroyed(eit->second, tMs);
                    } else {
                        FVector curLoc{};
                        if (ResolveEvidencePos(a, co, curLoc)) {
                            const bool atRestNow = (co.isEquipModel && co.offAtRestNotified >= 0 && co.maskAtRestNotified &&
                                                    ReadBoolProp(a, co.offAtRestNotified, co.maskAtRestNotified));
                            if (atRestNow) ev.atRestSynced = true;
                            // Skip expensive IsEvidenceStepClear 3D raytraces on stationary resting evidence (~1,000 raytraces/sec saved!)
                            const bool evMovedSincePoll =
                                !ev.hasLastPolledLoc ||
                                std::hypot(curLoc.X - ev.lastPolledX, curLoc.Y - ev.lastPolledY) >= 2.0f ||
                                std::fabs(curLoc.Z - ev.lastPolledZ) >= 2.0f;
                            if (evMovedSincePoll) {
                                ev.lastPolledX = curLoc.X;
                                ev.lastPolledY = curLoc.Y;
                                ev.lastPolledZ = curLoc.Z;
                                ev.hasLastPolledLoc = true;
                            }

                            if (!evMovedSincePoll) {
                                // Resting stationary evidence: no path/LOS recomputation needed
                            } else if (ev.useOwnerDropPos) {
                                // Keep anchored to real-time Owner drop spot; apply only a small wall-checked relative
                                // Havok roll offset (<=42 UU) so primary & backup guns settle naturally beside the body
                                // without ever jumping back to the stale pre-movement spawn location!
                                if (ev.hasDropModelOrig) {
                                    float dx = curLoc.X - ev.dropModelOrigX;
                                    float dy = curLoc.Y - ev.dropModelOrigY;
                                    const float dxy = std::hypot(dx, dy);
                                    if (dxy > 1.0f) {
                                        if (dxy > 42.0f) {
                                            const float sc = 42.0f / dxy;
                                            dx *= sc; dy *= sc;
                                        }
                                        const float candX = ev.dropOwnerX + dx;
                                        const float candY = ev.dropOwnerY + dy;
                                        if (IsEvidenceStepClear(a, ev.dropOwnerX, ev.dropOwnerY, ev.dropOwnerZ,
                                                                candX, candY, ev.dropOwnerZ)) {
                                            ev.x = candX;
                                            ev.y = candY;
                                            AppendEvidencePathSample(ev.path, tMs, ev.x, ev.y, ev.z);
                                        }
                                    }
                                }
                            } else {
                                // Always record the full uncapped real server physics track (`rawPath`) for dropped weapons
                                // (filtering only single-tick >220 UU teleports) so stair rolls / balcony falls / C2 blasts
                                // are preserved for dual-track reconciliation and FRTE2 server-synced AtRest playback!
                                const float rawStepXY = ev.hasRawPos ? std::hypot(curLoc.X - ev.rawX, curLoc.Y - ev.rawY) : 0.0f;
                                if ((ev.isEquipModel || ev.isWieldEv) && rawStepXY <= 220.0f) {
                                    ev.rawX = curLoc.X; ev.rawY = curLoc.Y; ev.rawZ = curLoc.Z;
                                    ev.hasRawPos = true;
                                    AppendEvidencePathSample(ev.rawPath, tMs, curLoc.X, curLoc.Y, curLoc.Z);
                                }

                                const float stepJumpXY = std::hypot(curLoc.X - ev.x, curLoc.Y - ev.y);
                                bool acceptPos = !(ev.isEquipModel && stepJumpXY > 220.0f);
                                // On FRTE2 (atRestSynced == true) or Standalone/Listen (netMode != 1), server Havok IS
                                // authoritative across all players. On older dedicated servers (netMode == 1 && !atRestSynced),
                                // bound the default uncollected display within 90 UU / wall-clear while `rawPath` retains
                                // the full real displacement in case a player collects it down stairs or across the room!
                                if (acceptPos && (ev.isEquipModel || ev.isWieldEv) && ev.hasDropOwner &&
                                    g_sess.lastNetMode == 1 && !ev.atRestSynced) {
                                    const float driftXY = std::hypot(curLoc.X - ev.dropOwnerX, curLoc.Y - ev.dropOwnerY);
                                    const float driftZ = std::fabs(curLoc.Z - ev.dropOwnerZ);
                                    if (driftXY > 90.0f || driftZ > 110.0f) {
                                        acceptPos = false;
                                    } else if (driftXY > 30.0f &&
                                               !IsEvidenceStepClear(a, ev.dropOwnerX, ev.dropOwnerY, ev.dropOwnerZ,
                                                                    curLoc.X, curLoc.Y, curLoc.Z)) {
                                        acceptPos = false;
                                    }
                                }
                                if (acceptPos) {
                                    ev.x = curLoc.X; ev.y = curLoc.Y; ev.z = curLoc.Z;
                                    AppendEvidencePathSample(ev.path, tMs, ev.x, ev.y, ev.z);
                                }
                            }
                        }
                    }
                }
            } else if (!hidden && !secured && !destroyed) {
                bool usable = true;
                if (co.fnCanBeUsedNow) {
                    bool canUse = false;
                    if (CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnCanBeUsedNow, canUse)) {
                        usable = canUse;
                    }
                }
                if (usable) {
                    const size_t eidx = EnsureEvidenceRegistered(a, co, tMs, doInitialSnap);
                    if (eidx != static_cast<size_t>(-1)) seenEvidence.insert(PackActorIdentity(a, evNameIdx));
                }
            }
            continue;
        }
        if (co.isReactiveWorldObj && !co.isDeployedWedge && !co.isDeployedC2 && !co.isWorldEvidence) {
            if (!RegisterExplosiveProp(a, co, doInitialSnap).empty()) continue;
        }
        if (co.isTriggerVolume) {
            if (doInitialSnap && g_sess.zoneIdByPtr.find(a) == g_sess.zoneIdByPtr.end()) {
                const FVector loc = ReadVec(a, co.offLoc);
                FVector center = (co.offOctreeCenter >= 0) ? ReadVec(a, co.offOctreeCenter) : loc;
                if (!std::isfinite(center.X) || !std::isfinite(center.Y) ||
                    (std::fabs(center.X) < 0.1f && std::fabs(center.Y) < 0.1f)) {
                    center = loc;
                }
                FVector radii = (co.offOctreeRadii >= 0) ? ReadVec(a, co.offOctreeRadii) : FVector{0.0f, 0.0f, 0.0f};
                float rx = (std::isfinite(radii.X) && radii.X >= 6.0f && radii.X <= 2500.0f) ? radii.X : 0.0f;
                float ry = (std::isfinite(radii.Y) && radii.Y >= 6.0f && radii.Y <= 2500.0f) ? radii.Y : 0.0f;
                if (rx < 6.0f || ry < 6.0f) {
                    const float cr = (co.offColRadius >= 0) ? ReadFloat(a, co.offColRadius) : 0.0f;
                    if (cr >= 6.0f && cr <= 2500.0f) { rx = cr; ry = cr; }
                    else { rx = 72.0f; ry = 72.0f; }
                }
                if (std::isfinite(center.X) && std::isfinite(center.Y)) {
                    ZoneSnapshot z{};
                    z.id = "Z" + std::to_string(g_sess.nextZoneSeq++);
                    z.label = GetObjNameUtf8(reinterpret_cast<const UObject*>(a));
                    z.actorLabel = ReadFNameProp(a, co.offLabel);
                    if (z.actorLabel.empty() || _stricmp(z.actorLabel.c_str(), "None") == 0) {
                        z.actorLabel = z.label;
                    }
                    z.x = center.X; z.y = center.Y; z.z = center.Z;
                    z.rx = rx; z.ry = ry;
                    const bool dis = (co.offTvDisabled >= 0 && co.maskTvDisabled)
                        ? ReadBoolProp(a, co.offTvDisabled, co.maskTvDisabled) : false;
                    const bool trig = (co.offTvAlreadyEntered >= 0 && co.maskTvAlreadyEntered)
                        ? ReadBoolProp(a, co.offTvAlreadyEntered, co.maskTvAlreadyEntered) : false;
                    z.active = !dis;
                    z.triggered = trig;
                    z.isHazard = false;
                    z.actorPtr = a;
                    z.actorClass = cls;
                    z.actorNameIdx = ReadInt32(a, 0x20);
                    g_sess.zoneIdByPtr[a] = z.id;
                    g_sess.liveZones[z.id] = z;
                }
            }
            continue;
        }
        // 2c. Dynamic VIP / Smash&Grab Extraction Goals (may spawn AFTER initial snapshot via MPRoster!)
        if (co.isVipGoal || co.isItemGoal) {
            const bool isHidden = (co.offHidden >= 0 && co.maskHidden && ReadBoolProp(a, co.offHidden, co.maskHidden));
            if (!isHidden) {
                const FVector loc = ReadVec(a, co.offLoc);
                if (std::isfinite(loc.X) && std::isfinite(loc.Y)) {
                    float rad = (co.offColRadius >= 0) ? ReadFloat(a, co.offColRadius) : 0.0f;
                    if (rad < 10.0f || rad > 1200.0f) {
                        if (co.offOctreeRadii >= 0) {
                            const FVector orad = ReadVec(a, co.offOctreeRadii);
                            const float mr = std::max(orad.X, orad.Y);
                            if (std::isfinite(mr) && mr >= 10.0f && mr <= 1200.0f) rad = mr;
                        }
                    }
                    if (rad < 10.0f || rad > 1200.0f) rad = 48.0f;
                    auto pit = g_sess.poiByPtr.find(a);
                    if (pit == g_sess.poiByPtr.end()) {
                        PoiSnapshot p{};
                        p.kind = co.isVipGoal ? "vip_goal" : "item_goal";
                        p.label = GetObjNameUtf8(reinterpret_cast<const UObject*>(a));
                        p.x = loc.X; p.y = loc.Y; p.z = loc.Z;
                        p.radius = rad;
                        const size_t pidx = g_sess.arch->pois.size();
                        g_sess.arch->pois.push_back(std::move(p));
                        g_sess.poiByPtr[a] = pidx;
                    } else if (pit->second < g_sess.arch->pois.size()) {
                        auto& p = g_sess.arch->pois[pit->second];
                        p.x = loc.X; p.y = loc.Y; p.z = loc.Z;
                        if (rad > p.radius) p.radius = rad;
                    }
                }
            }
            continue;
        }
        // 2d. Smash & Grab Briefcase (SmashAndGrabItemBase) — deferred until end of actor loop so carrier unitId is always resolved!
        if (co.isBriefcase) {
            foundBriefcaseActor = a;
            foundBriefcaseCo = &co;
            continue;
        }

        // 3. Thrown Projectiles / Gadgets flight tracking
        if (g_cfg.recordGadgets && co.isProjectile && !co.gadgetKind.empty()) {
            if (co.gadgetKind == "pepper_ball") {
                // CSBallBase enters state Hit (Physics=PHYS_None, DrawType=DT_None) for CloudDuration (2.0s) after impact!
                TrackPepperBallImpact(a, co, tMs, false);
                continue;
            }
            const int32_t projNameIdx = ReadInt32(a, 0x20);
            seenProjs.insert(PackActorIdentity(a, projNameIdx));
            const FVector loc = ReadVec(a, co.offLoc);
            if (!std::isfinite(loc.X) || !std::isfinite(loc.Y)) continue;

            auto pit = g_sess.projByPtr.find(a);
            if (pit != g_sess.projByPtr.end() &&
                (pit->second >= g_sess.arch->projectiles.size() ||
                 IsRecycledProjectilePtr(g_sess.arch->projectiles[pit->second], a, co, loc, tMs))) {
                // UE2 recycled a freed grenade's heap address for a brand-new projectile!
                // Old projectile's (actorPtr, actorNameIdx) is NOT in seenProjs so post-loop cleanup finalizes it cleanly;
                // detach already-inactive entries right away so they never alias onto the new projectile.
                if (pit->second < g_sess.arch->projectiles.size()) {
                    auto& oldPr = g_sess.arch->projectiles[pit->second];
                    if (!oldPr.active) oldPr.actorPtr = nullptr;
                }
                g_sess.projByPtr.erase(pit);
                pit = g_sess.projByPtr.end();
            }
            if (pit == g_sess.projByPtr.end()) {
                // Skip already-detonated spent grenades lingering in Level.Actors during Sleep(3.0) / LifeSpan(30..180)
                const bool isStandardGrenade =
                    (co.gadgetKind == "sting" || co.gadgetKind == "frag" || co.gadgetKind == "flash" ||
                     co.gadgetKind == "ninebang" || co.gadgetKind == "gas" || co.gadgetKind == "smoke");
                if (isStandardGrenade) {
                    const bool preHidden = (co.offHidden >= 0 && co.maskHidden && ReadBoolProp(a, co.offHidden, co.maskHidden));
                    const bool preDetTime = (co.offDetonatedTime >= 0 && ReadFloat(a, co.offDetonatedTime) > 0.01f);
                    const bool preSpentFuse = (co.offTimeThrown >= 0 && co.offFuseTime >= 0 && g_sess.lastLevelTimeSec > 0.01f &&
                        ReadFloat(a, co.offTimeThrown) > 0.01f && ReadFloat(a, co.offFuseTime) > 0.05f &&
                        g_sess.lastLevelTimeSec >= (ReadFloat(a, co.offTimeThrown) + ReadFloat(a, co.offFuseTime) + 0.05f));
                    if (preHidden && (preDetTime || preSpentFuse)) {
                        continue;
                    }
                }
                ProjectileTrack pt{};
                pt.id = "G" + std::to_string(g_sess.nextProjSeq++);
                pt.startMs = tMs;
                pt.actorPtr = a;
                pt.actorNameIdx = ReadInt32(a, 0x20);
                AActor* inst = (co.offInstigator >= 0) ? static_cast<AActor*>(ReadPtr(a, co.offInstigator)) : nullptr;
                if (!IsValidPtr(inst) && co.offOwner >= 0) {
                    inst = static_cast<AActor*>(ReadPtr(a, co.offOwner));
                }
                pt.throwerId = LookupActorUnitId(inst);
                ProjectileSourceKind srcKind = ProjectileSourceKind::HandThrow;
                ResolveProjectileKindAndSource(a, co, inst, pt.throwerId, tMs, pt.kind, srcKind);
                ReadProjectileSpecs(a, co, pt);

                // Reconstruct exact throw launch origin from thrower Pawn (or LocationThrown)
                // so projectile trajectories always start right from the operator!
                // EXCEPTION: TripleBatonProjectile split children spawned on bounce (bSpawnedOnBounce=true)
                // MUST start at the exact 3D bounce/split point instead of snapping back to the shooter!
                const bool isBatonSplitChild = (pt.kind == "baton" && co.offSpawnedOnBounce >= 0 && co.maskSpawnedOnBounce &&
                                                ReadBoolProp(a, co.offSpawnedOnBounce, co.maskSpawnedOnBounce));
                FVector origin = loc;
                bool hasOrigin = false;
                if (!isBatonSplitChild && IsValidPtr(inst) && g_fnGetClass) {
                    UClass* icls = g_fnGetClass(reinterpret_cast<const UObject*>(inst));
                    if (IsValidPtr(icls)) {
                        const auto& ico = GetClassOffsets(icls);
                        if (ico.offLoc >= 0) {
                            const FVector ploc = ReadVec(inst, ico.offLoc);
                            if (std::isfinite(ploc.X) && std::isfinite(ploc.Y) && std::isfinite(ploc.Z) &&
                                std::hypot(loc.X - ploc.X, loc.Y - ploc.Y) <= 600.0f) {
                                origin = ploc;
                                hasOrigin = true;
                            }
                        }
                    }
                }
                if (!isBatonSplitChild && !hasOrigin && co.offLocationThrown >= 0) {
                    const FVector lt = ReadVec(a, co.offLocationThrown);
                    if (std::isfinite(lt.X) && std::isfinite(lt.Y) && std::isfinite(lt.Z) &&
                        (std::fabs(lt.X) > 0.1f || std::fabs(lt.Y) > 0.1f) &&
                        std::hypot(loc.X - lt.X, loc.Y - lt.Y) <= 600.0f) {
                        origin = lt;
                        hasOrigin = true;
                    }
                }

                const float gap = std::hypot(loc.X - origin.X, loc.Y - origin.Y);
                if (srcKind != ProjectileSourceKind::SuicideVest && hasOrigin && gap >= 6.0f) {
                    const int32_t maxEstDt = std::max(32, std::min(125, static_cast<int32_t>(std::lround(1000.0f / std::max(2.0f, g_cfg.sampleHz)))));
                    int32_t estDtMs = std::max(16, maxEstDt / 2);
                    if (co.offVel >= 0) {
                        const FVector vel = ReadVec(a, co.offVel);
                        const float spd = (std::isfinite(vel.X) && std::isfinite(vel.Y)) ? std::hypot(vel.X, vel.Y) : 0.0f;
                        if (spd >= 80.0f) {
                            estDtMs = static_cast<int32_t>(std::lround(1000.0f * gap / spd));
                            if (estDtMs < 12) estDtMs = 12;
                            if (estDtMs > maxEstDt) estDtMs = maxEstDt;
                        }
                    }
                    const int32_t launchMs = std::max(0, tMs - estDtMs);
                    pt.startMs = launchMs;
                    pt.path.push_back({launchMs, origin.X, origin.Y, origin.Z});
                    pt.path.push_back({tMs, loc.X, loc.Y, loc.Z});
                } else {
                    pt.path.push_back({tMs, loc.X, loc.Y, loc.Z});
                }

                {
                    int32_t pleaf = -2; uint8_t pzn = 0u;
                    if (ReadActorRegion(a, co, pleaf, pzn)) {
                        pt.regionLeaf = pleaf;
                        if (pleaf >= 0 && pzn > 0) pt.regionZone = pzn;
                    }
                }
                const int32_t evMs = (!g_sess.arch->events.empty() && pt.startMs < g_sess.arch->events.back().tMs)
                    ? g_sess.arch->events.back().tMs : pt.startMs;
                const std::string throwerCopy = pt.throwerId;
                const std::string kindCopy = pt.kind;
                const size_t idx = g_sess.arch->projectiles.size();
                g_sess.arch->projectiles.push_back(std::move(pt));
                g_sess.projByPtr[a] = idx;
                g_sess.forceInvRefresh = true;

                // Only emit gadget_throw for genuine hand-thrown tactical gadgets!
                // Suicide Vest -> suicide_trigger, RPG -> rpg_fire, Grenade Launcher -> gl_fire (never generic throw!).
                if (srcKind == ProjectileSourceKind::HandThrow) {
                    // Close active pre-throw windup cleanly upon actual projectile release so badge flips "Cooking" -> "Threw"!
                    if (!throwerCopy.empty()) {
                        auto ulsIt = g_sess.unitLast.find(throwerCopy);
                        if (ulsIt != g_sess.unitLast.end()) {
                            auto& uls = ulsIt->second;
                            if (uls.throwWindupActive) {
                                uls.throwWindupActive = false;
                                ReplayEvent wev{};
                                wev.tMs = evMs;
                                wev.type = "throw_windup_end";
                                wev.actorId = throwerCopy;
                                wev.gadget = uls.throwWindupGadget.empty() ? kindCopy : uls.throwWindupGadget;
                                wev.x = origin.X; wev.y = origin.Y; wev.z = origin.Z;
                                g_sess.arch->events.push_back(std::move(wev));
                                uls.throwWindupGadget.clear();
                            }
                            uls.throwWindupReleased = true;
                        }
                    }
                    if (!HasRecentActorEvent(throwerCopy, "gadget_throw", evMs, 450)) {
                        ReplayEvent ev{};
                        ev.tMs = evMs;
                        ev.type = "gadget_throw";
                        ev.actorId = throwerCopy;
                        ev.gadget = kindCopy;
                        ev.x = origin.X; ev.y = origin.Y; ev.z = origin.Z;
                        g_sess.arch->events.push_back(std::move(ev));
                    }
                } else if (srcKind == ProjectileSourceKind::SuicideVest) {
                    if (!HasRecentActorEvent(throwerCopy, "suicide_trigger", evMs, 450)) {
                        ReplayEvent ev{};
                        ev.tMs = evMs;
                        ev.type = "suicide_trigger";
                        ev.actorId = throwerCopy;
                        ev.gadget = "suicide_vest";
                        ev.weapon = "Suicide Vest";
                        ev.x = origin.X; ev.y = origin.Y; ev.z = origin.Z;
                        ev.radius = 250.0f;
                        g_sess.arch->events.push_back(std::move(ev));
                    }
                } else if (srcKind == ProjectileSourceKind::RpgLaunch) {
                    if (!HasRecentActorEvent(throwerCopy, "rpg_fire", evMs, 450)) {
                        ReplayEvent ev{};
                        ev.tMs = evMs;
                        ev.type = "rpg_fire";
                        ev.actorId = throwerCopy;
                        ev.gadget = "rpg";
                        ev.weapon = "RPG Launcher";
                        ev.x = origin.X; ev.y = origin.Y; ev.z = origin.Z;
                        g_sess.arch->events.push_back(std::move(ev));
                    }
                } else if (srcKind == ProjectileSourceKind::GlLaunch) {
                    // Bounce-split TripleBaton child projectiles (bSpawnedOnBounce=true) are NOT a new GL shot!
                    if (!isBatonSplitChild && !HasRecentActorEvent(throwerCopy, "gl_fire", evMs, 450)) {
                        ReplayEvent ev{};
                        ev.tMs = evMs;
                        ev.type = "gl_fire";
                        ev.actorId = throwerCopy;
                        ev.gadget = "gl";
                        ev.weapon = "Grenade Launcher";
                        ev.x = origin.X; ev.y = origin.Y; ev.z = origin.Z;
                        g_sess.arch->events.push_back(std::move(ev));
                    }
                }
            } else {
                ProjectileTrack& pt = g_sess.arch->projectiles[pit->second];
                if (pt.active && pt.detonateMs < 0) {
                    {
                        int32_t pleaf = -2; uint8_t pzn = 0u;
                        if (ReadActorRegion(a, co, pleaf, pzn)) {
                            if (pleaf >= 0 || pt.regionLeaf == -2) pt.regionLeaf = pleaf;
                            if (pleaf >= 0 && pzn > 0) pt.regionZone = pzn;
                        }
                    }
                    if (pt.path.empty() ||
                        std::hypot(pt.path.back().x - loc.X, pt.path.back().y - loc.Y) >= 4.0f ||
                        std::fabs(pt.path.back().z - loc.Z) >= 4.0f) {
                        pt.path.push_back({tMs, loc.X, loc.Y, loc.Z});
                    }
                    if (pt.kind == "lightstick") {
                        TrySettleLightstick(pt, a, co, loc, tMs);
                    } else if (pt.kind == "baton") {
                        TrySettleBaton(pt, a, co, loc, tMs);
                    } else if (HasProjectileDetonatedNow(pt, a, co, tMs)) {
                        EmitProjectileDetonation(pt, level, a, loc, tMs);
                    }
                } else if (pt.active && pt.kind == "lightstick" && pt.detonateMs >= 0) {
                    // Track real post-landing displacement (e.g. kicked by an officer or pushed by C2) without Karma micro-jitter
                    if (!pt.path.empty()) {
                        const auto& last = pt.path.back();
                        if (std::hypot(last.x - loc.X, last.y - loc.Y) >= 10.0f || std::fabs(last.z - loc.Z) >= 10.0f) {
                            if (tMs - last.tMs > 250) {
                                // Insert pre-move anchor so playback keeps the icon stationary right until the kick!
                                pt.path.push_back({std::max(last.tMs + 1, tMs - 32), last.x, last.y, last.z});
                            }
                            pt.path.push_back({tMs, loc.X, loc.Y, loc.Z});
                            pt.detX = loc.X; pt.detY = loc.Y; pt.detZ = loc.Z;
                        }
                    }
                }
            }
            continue;
        }

        // 3b. FRTE2 FRTEEMTRecord (EMT evacuation terminal state: 20s after TOC report hides Pawn visuals)
        if (co.isEmtRecord) {
            if (co.offEmtEvacuated >= 0 && co.maskEmtEvacuated &&
                ReadBoolProp(a, co.offEmtEvacuated, co.maskEmtEvacuated) &&
                co.offEmtTargetPawn >= 0) {
                AActor* targetPawn = static_cast<AActor*>(ReadPtr(a, co.offEmtTargetPawn));
                if (IsValidPtr(targetPawn) && IsReadableRange(targetPawn, 0x28)) {
                    const uint64_t evacKey = PackActorIdentity(targetPawn, ReadInt32(targetPawn, 0x20));
                    if (g_sess.evacuatedPawns.insert(evacKey).second) {
                        const std::string tid = LookupActorUnitId(targetPawn);
                        if (!tid.empty()) {
                            ReplayEvent eev{};
                            eev.tMs = tMs;
                            eev.type = "emt_evac";
                            eev.targetId = tid;
                            const uint8_t mode = (co.offEmtCleanupMode >= 0) ? ReadByte(a, co.offEmtCleanupMode) : 0;
                            if (mode == 1) eev.gadget = "suspect";
                            else if (mode == 2) eev.gadget = "civilian";
                            else if (mode == 3 || mode == 4) eev.gadget = "officer";
                            auto lit = g_sess.unitLast.find(tid);
                            if (lit != g_sess.unitLast.end() && lit->second.hasSample) {
                                eev.x = lit->second.x; eev.y = lit->second.y; eev.z = lit->second.z;
                            }
                            if (co.offEmtEventName >= 0) {
                                eev.text = ReadFNameProp(a, co.offEmtEventName);
                            }
                            g_sess.arch->events.push_back(std::move(eev));
                        }
                    }
                }
            }
            continue;
        }

        // 4. Units: Players + Coop AI Suspects + Friendly NPCs + Hostages + AI Officers + SniperPawns (Sierra 1/2)
        const bool wantUnit =
            co.isSwatPlayer ||
            (co.isFriendlyEnemyNpc && (g_cfg.recordOfficers || g_cfg.recordSuspects)) ||
            (co.isSwatEnemy && g_cfg.recordSuspects) ||
            (co.isSwatHostage && g_cfg.recordHostages) ||
            (co.isSwatOfficer && g_cfg.recordOfficers) ||
            co.isSniperPawn;
        if (!wantUnit) continue;

        // Skip unspawned/hidden placeholder AI pawns before they ever become visible
        if ((co.isSwatEnemy || co.isSwatHostage) && g_sess.unitByPtr.find(a) == g_sess.unitByPtr.end()) {
            if (co.offHidden >= 0 && co.maskHidden && ReadBoolProp(a, co.offHidden, co.maskHidden)) {
                continue;
            }
            if (!g_sess.arch->isCoop &&
                !ContainsAsciiI(g_sess.arch->mode, "BS") &&
                !ContainsAsciiI(g_sess.arch->mode, "VIP") &&
                !ContainsAsciiI(g_sess.arch->mode, "RD") &&
                !ContainsAsciiI(g_sess.arch->mode, "SmashAndGrab") &&
                !ContainsAsciiI(g_sess.arch->mode, "SAG")) {
                g_sess.arch->isCoop = true;
            }
        }

        // Skip retired/superseded/unregistered dead human player corpses (prevents dual-pawn aliasing & 500x death spam!)
        if (co.isSwatPlayer) {
            const int32_t curNameIdx = ReadInt32(a, 0x20);
            const int32_t preHp = (co.offHealth >= 0) ? ReadInt32(a, co.offHealth) : 100;
            bool preHasLiveCtrl = (co.offController < 0);
            if (co.offController >= 0) {
                AActor* preCtrl = static_cast<AActor*>(ReadPtr(a, co.offController));
                if (IsValidPtr(preCtrl) && g_fnGetClass) {
                    UClass* pccls = g_fnGetClass(reinterpret_cast<const UObject*>(preCtrl));
                    if (IsValidPtr(pccls) && IsActorLive(preCtrl, GetClassOffsets(pccls))) {
                        preHasLiveCtrl = true;
                    }
                }
            }
            auto rpit = g_sess.retiredPlayerPawns.find(a);
            if (rpit != g_sess.retiredPlayerPawns.end()) {
                if (rpit->second.cls == cls && rpit->second.nameIdx == curNameIdx && (!preHasLiveCtrl || preHp <= 0)) {
                    seenUnitPtrs.insert(a);
                    continue;
                }
                g_sess.retiredPlayerPawns.erase(rpit);
            }
            if (!preHasLiveCtrl && preHp <= 0) {
                // Check if this dead uncontrolled corpse was never registered or has already been superseded by a live Pawn!
                auto upit = g_sess.unitByPtr.find(a);
                if (upit == g_sess.unitByPtr.end()) {
                    seenUnitPtrs.insert(a);
                    continue;
                }
                bool supersededByLive = false;
                if (upit->second < g_sess.arch->units.size()) {
                    const UnitMeta& candUm = g_sess.arch->units[upit->second];
                    if (candUm.actorPtr != a || candUm.hasLeftServer || candUm.isSpectating) {
                        supersededByLive = true;
                    } else {
                        for (const auto& lh : liveHumanInfos) {
                            if (lh.pawn == a || lh.team != candUm.team) continue;
                            if (SameHumanPlayer(lh.swatPlayerId, lh.priPlayerId, lh.name,
                                                candUm.swatPlayerId, candUm.priPlayerId, candUm.name)) {
                                supersededByLive = true;
                                break;
                            }
                        }
                    }
                }
                if (supersededByLive) {
                    g_sess.unitByPtr.erase(upit);
                    g_sess.retiredPlayerPawns[a] = {cls, curNameIdx};
                    seenUnitPtrs.insert(a);
                    continue;
                }
            }
        }

        const size_t uidx = EnsureUnitRegistered(a, co);
        seenUnitPtrs.insert(a);
        UnitMeta& um = g_sess.arch->units[uidx];
        if (um.actorPtr != a || !sampledUnitIdsThisTick.insert(um.id).second) {
            continue;
        }
        UnitLastSample& ls = g_sess.unitLast[um.id];

        const FVector loc = ReadVec(a, co.offLoc);
        if (!std::isfinite(loc.X) || !std::isfinite(loc.Y) || !std::isfinite(loc.Z)) continue;
        if (!ls.hasFirstSample) {
            ls.firstX = loc.X; ls.firstY = loc.Y; ls.firstZ = loc.Z;
            ls.hasFirstSample = true;
        }
        const FRotator rot = ReadRot(a, co.offRot);
        const float pawnYawDeg = static_cast<float>(rot.Yaw & 65535) * (360.0f / 65536.0f);
        float yawDeg = pawnYawDeg;
        float viewYawDeg = pawnYawDeg;
        if (co.offController >= 0) {
            AActor* ctrl = static_cast<AActor*>(ReadPtr(a, co.offController));
            if (IsValidPtr(ctrl) && g_fnGetClass) {
                UClass* ccls = g_fnGetClass(reinterpret_cast<const UObject*>(ctrl));
                if (IsValidPtr(ccls)) {
                    const auto& cco = GetClassOffsets(ccls);
                    if (cco.offRot >= 0) {
                        const FRotator crot = ReadRot(ctrl, cco.offRot);
                        viewYawDeg = static_cast<float>(crot.Yaw & 65535) * (360.0f / 65536.0f);
                    }
                }
            }
        }

        int32_t hp = co.isSniperPawn ? 100 : ((co.offHealth >= 0) ? ReadInt32(a, co.offHealth) : 100);
        bool isDead = co.isSniperPawn ? false : (hp <= 0);
        bool isIncap = co.isSniperPawn ? false : (co.offIsIncapacitated >= 0 && co.maskIsIncapacitated &&
                        ReadBoolProp(a, co.offIsIncapacitated, co.maskIsIncapacitated));
        bool tmpB = false;
        if (!co.isSniperPawn && CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsDead, tmpB)) isDead = tmpB;
        if (!co.isSniperPawn && !isIncap && co.offIsIncapacitated < 0 && co.fnIsIncapacitated &&
            CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsIncapacitated, tmpB) && tmpB) isIncap = true;
        // Capture authoritative maxHp ONCE from initial spawn HP so mid-round SWAT4 negative-damage overheal bugs
        // (e.g. Reaction_DamageRadius DropOff_Linear at Distance > Radius healing Pawn.Health to 228/315!) never poison maxHp!
        if (!um.maxHpCaptured && !isDead && hp > 0 && hp <= 2000) {
            um.maxHp = hp;
            um.maxHpCaptured = true;
        }

        const bool crouched = (co.offCrouched >= 0 && co.maskCrouched && ReadBoolProp(a, co.offCrouched, co.maskCrouched));
        const bool isWalkingFlag = (co.offIsWalking >= 0 && co.maskIsWalking && ReadBoolProp(a, co.offIsWalking, co.maskIsWalking));
        float horizSpd = 0.0f;
        if (co.offVel >= 0) {
            const FVector vel = ReadVec(a, co.offVel);
            if (std::isfinite(vel.X) && std::isfinite(vel.Y)) {
                horizSpd = std::hypot(vel.X, vel.Y);
            }
        }
        const bool hasBriefcase = (co.offHasItem >= 0 && co.maskHasItem && ReadBoolProp(a, co.offHasItem, co.maskHasItem)) ||
                                  (!g_sess.briefcaseHolderId.empty() && g_sess.briefcaseHolderId == um.id);
        bool arrested = (co.offArrested >= 0 && co.maskArrested && ReadBoolProp(a, co.offArrested, co.maskArrested));
        if (!arrested && co.offArrestedOnFloor >= 0 && co.maskArrestedOnFloor &&
            ReadBoolProp(a, co.offArrestedOnFloor, co.maskArrestedOnFloor)) {
            arrested = true;
        }
        if (!arrested && co.offArrested < 0 && co.fnIsArrested &&
            CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsArrested, tmpB) && tmpB) {
            arrested = true;
        }
        const bool beingArr = (co.offBeingArrested >= 0 && co.maskBeingArrested && ReadBoolProp(a, co.offBeingArrested, co.maskBeingArrested));
        // Verified across ALL 6 versions (Vanilla 1.1 ~ FRTE2): SwatAI.bIsCompliant is the true compliance bool
        // (CurrentState==2 on SwatEnemy is EnemyState_Aware, NOT compliant!).
        const bool compliant = ((co.isSwatEnemy || co.isSwatHostage) && co.offIsCompliant >= 0 && co.maskIsCompliant &&
                                ReadBoolProp(a, co.offIsCompliant, co.maskIsCompliant));
        const bool reported = (!um.noReport && co.offReportedToTOC >= 0 && co.maskReportedToTOC &&
                               ReadBoolProp(a, co.offReportedToTOC, co.maskReportedToTOC));

        const bool evacuated = (g_sess.evacuatedPawns.find(PackActorIdentity(a, ReadInt32(a, 0x20))) != g_sess.evacuatedPawns.end());
        const bool canBeStunned = (!co.isSniperPawn && !isDead && !isIncap && !evacuated);
        // Koujing 1 (100% faithful to in-game SWAT4/Tyrion stun lock state + pure recorder bug fixes):
        //  1) Dead / incapacitated / EMT-evacuated units NEVER keep stale SwatPawn.bIs* stun rings (Bug #1 fix).
        //  2) Living AI units are reported stunned whenever either:
        //     (a) CommanderAction.Current*Goal has a live achievingAction (StunnedAction != None), which genuinely
        //         locks RU_ARMS|RU_LEGS at priority 95 + LockAim() + DisableSenses() in-game — including real Tyrion
        //         preemption-restarts after kneeling/cuffing/flinch (where bGoalFailed may still be true from the
        //         earlier preemption; see Tyrion AI_Goal.uc:197); OR
        //     (b) SwatAICharacter.LastTime* + *Duration > Level.TimeSeconds (covers tick-0 before Tyrion matches and
        //         active weapon timers during brief preemption, while naturally expiring during 3s cuffing when
        //         achievingAction == None — Bug #2 fix for lingering 1.5s melee stuns during cuffing!).
        //  3) When StunnedAction restarts after a preemption gap for the same LastTime*, preserve the original
        //     non-lethal subtype (melee/beanbag/baton/melee_taser/pepper_ball) and suppress phantom duplicate hit events.
        const bool hasAiFlashTimer  = (!co.isSwatPlayer && co.offLastTimeFlash  >= 0 && co.offFlashDur  >= 0);
        const bool hasAiGasTimer    = (!co.isSwatPlayer && co.offLastTimeGas    >= 0 && co.offGasDur    >= 0);
        const bool hasAiPepperTimer = (!co.isSwatPlayer && co.offLastTimePepper >= 0 && co.offPepperDur >= 0);
        const bool hasAiStungTimer  = (!co.isSwatPlayer && co.offLastTimeStung  >= 0 && co.offStungDur  >= 0);
        const bool hasAiTasedTimer  = (!co.isSwatPlayer && co.offLastTimeTased  >= 0 && co.offTasedDur  >= 0);
        const bool hasAiC2Timer     = (!co.isSwatPlayer && co.offLastTimeC2     >= 0 && co.offC2Dur     >= 0);

        uint32_t stunMask = 0;
        bool stungGoalChecked = false;
        bool stungGoalHasGrenade = false;
        bool stungGoalIsMeleeFlag = false;
        int32_t playerStingWeaponEnum = -1;
        if (canBeStunned && co.offFlash >= 0 && co.maskFlash && ReadBoolProp(a, co.offFlash, co.maskFlash)) stunMask |= 1u;
        if (canBeStunned && co.offGas >= 0 && co.maskGas && ReadBoolProp(a, co.offGas, co.maskGas)) stunMask |= 2u;
        if (canBeStunned && co.offPepper >= 0 && co.maskPepper && ReadBoolProp(a, co.offPepper, co.maskPepper)) stunMask |= 4u;
        if (canBeStunned && co.offStung >= 0 && co.maskStung && ReadBoolProp(a, co.offStung, co.maskStung)) {
            // SwatPlayer.LastStingWeapon: 0=StingGrenade, 1=LessLethalShotgun(Beanbag/Rubber/Training), 2=TripleBatonRound, 3=DirectGrenadeHit, 4=MeleeAttack
            if (co.offLastStingWeapon >= 0) {
                playerStingWeaponEnum = static_cast<int32_t>(ReadByte(a, co.offLastStingWeapon));
                if (playerStingWeaponEnum == 4) {
                    stunMask |= 64u;
                    stungGoalIsMeleeFlag = true;
                } else if (playerStingWeaponEnum == 1) {
                    stunMask |= 256u;
                } else if (playerStingWeaponEnum == 2 || playerStingWeaponEnum == 3) {
                    stunMask |= 512u;
                } else {
                    stunMask |= 8u;
                }
            } else {
                stunMask |= 8u;
            }
        }
        if (canBeStunned && co.offTased >= 0 && co.maskTased && ReadBoolProp(a, co.offTased, co.maskTased)) stunMask |= 16u;
        if (canBeStunned && co.offStunC2 >= 0 && co.maskStunC2 && ReadBoolProp(a, co.offStunC2, co.maskStunC2)) stunMask |= 32u;
        // Also check SwatPlayer / NetPlayer float stun timers as belt-and-suspenders across SP, MP PVE, and MP PVP!
        // NOTE: In FR/SEF_FR/FRTE/FRTE2, SwatPlayer::ApplyHitEffect() (gunshot aim-punch, shield hit,
        // flashbang/C2 camera shake) reuses LastStungTime/LastStungDuration with HitEvent=true while
        // deliberately leaving bIsStung=false! Since every real sting/beanbag/baton/melee hit across
        // ALL SWAT4 versions (Vanilla 1.1 ~ FRTE2) sets SwatPawn.bIsStung=true synchronously via
        // SetIsStung(true), NEVER promote LastStungTime on SwatPlayer when bIsStung exists (or HitEvent is true).
        const bool playerHitEvent = (co.isSwatPlayer && co.offHitEvent >= 0 && co.maskHitEvent &&
                                     ReadBoolProp(a, co.offHitEvent, co.maskHitEvent));
        if (co.isSwatPlayer && canBeStunned && g_sess.lastLevelTimeSec > 0.01f) {
            const float nowTsP = g_sess.lastLevelTimeSec;
            auto pTimerAct = [&](int32_t offL, int32_t offD) -> bool {
                if (offL < 0 || offD < 0) return false;
                const float lt = ReadFloat(a, offL);
                const float dur = ReadFloat(a, offD);
                if (lt <= 0.01f || dur <= 0.01f || dur > 60.0f) return false;
                const float dt = nowTsP - lt;
                return (dt >= -0.05f && dt < dur);
            };
            if ((stunMask & 2u) == 0 && pTimerAct(co.offLastTimeGas, co.offGasDur)) stunMask |= 2u;
            if ((stunMask & 4u) == 0 && pTimerAct(co.offLastTimePepper, co.offPepperDur)) stunMask |= 4u;
            if ((co.offStung < 0 || co.maskStung == 0) && !playerHitEvent &&
                (stunMask & (8u | 64u | 256u | 512u)) == 0 && pTimerAct(co.offLastTimeStung, co.offStungDur)) {
                const int32_t lsw = (co.offLastStingWeapon >= 0) ? static_cast<int32_t>(ReadByte(a, co.offLastStingWeapon)) : 0;
                playerStingWeaponEnum = lsw;
                if (lsw == 4) { stunMask |= 64u; stungGoalIsMeleeFlag = true; }
                else if (lsw == 1) stunMask |= 256u;
                else if (lsw == 2 || lsw == 3) stunMask |= 512u;
                else stunMask |= 8u;
            }
            if ((stunMask & 16u) == 0 && pTimerAct(co.offLastTimeTased, co.offTasedDur)) stunMask |= 16u;
        }
        // Pre-compute LastTime* refresh & same-impact signals before AI stun goal inspection so:
        //  - Fresh post-hit refreshes aren't hijacked by an older StungGoal's StingGrenade metadata, and
        //  - Preemption-restarts of the same LastTime* preserve subtype without emitting duplicate hit events!
        const float curLastStungSec = (co.offLastTimeStung >= 0) ? ReadFloat(a, co.offLastTimeStung) : -1.0f;
        const float curLastTasedSec = (co.offLastTimeTased >= 0) ? ReadFloat(a, co.offLastTimeTased) : -1.0f;
        const float curLastGasSec = (co.offLastTimeGas >= 0) ? ReadFloat(a, co.offLastTimeGas) : -1.0f;
        const float curLastPepperSec = (co.offLastTimePepper >= 0) ? ReadFloat(a, co.offLastTimePepper) : -1.0f;
        const bool stungRefreshed = (!playerHitEvent && curLastStungSec > 0.01f && ls.lastStungTimeSec > 0.01f && curLastStungSec > ls.lastStungTimeSec + 0.05f);
        const bool tasedRefreshed = (curLastTasedSec > 0.01f && ls.lastTasedTimeSec > 0.01f && curLastTasedSec > ls.lastTasedTimeSec + 0.05f);
        const bool gasRefreshed = (curLastGasSec > 0.01f && ls.lastGasTimeSec > 0.01f && curLastGasSec > ls.lastGasTimeSec + 0.05f);
        const bool pepperRefreshed = (curLastPepperSec > 0.01f && ls.lastPepperTimeSec > 0.01f && curLastPepperSec > ls.lastPepperTimeSec + 0.05f);
        const bool sameStungImpact = (!co.isSwatPlayer && curLastStungSec > 0.01f && ls.lastStungTimeSec > 0.01f && std::fabs(curLastStungSec - ls.lastStungTimeSec) <= 0.05f);
        const bool sameTasedImpact = (!co.isSwatPlayer && curLastTasedSec > 0.01f && ls.lastTasedTimeSec > 0.01f && std::fabs(curLastTasedSec - ls.lastTasedTimeSec) <= 0.05f);
        const bool sameGasImpact = (!co.isSwatPlayer && curLastGasSec > 0.01f && ls.lastGasTimeSec > 0.01f && std::fabs(curLastGasSec - ls.lastGasTimeSec) <= 0.05f);
        const bool samePepperImpact = (!co.isSwatPlayer && curLastPepperSec > 0.01f && ls.lastPepperTimeSec > 0.01f && std::fabs(curLastPepperSec - ls.lastPepperTimeSec) <= 0.05f);

        // Authoritative O(1) pure-memory AI stun detection across ALL SWAT4 versions (Vanilla 1.1 ~ TSS ~ SEF ~ FR ~ FRTE):
        // 1) SwatAI.Commander (CommanderGoal) -> achievingAction (CommanderAction) -> Current*Goal with a live
        //    achievingAction (StunnedAction != None) — works identically for SwatOfficer, SwatEnemy, and SwatHostage!
        //    Parked/preempted goals (achievingAction == None, e.g. during 3s cuffing) do NOT fabricate stun.
        // 2) SwatAICharacter (SwatEnemy & SwatHostage) (LastTime* + *Duration > Level.TimeSeconds) float timers.
        if (!co.isSwatPlayer && canBeStunned) {
            if (g_fnGetClass) {
                UObject* cmdAct = nullptr;
                if (co.offAiCommander >= 0) {
                    UObject* cmdGoal = static_cast<UObject*>(ReadPtr(a, co.offAiCommander));
                    if (IsValidPtr(cmdGoal)) {
                        UClass* cgCls = g_fnGetClass(cmdGoal);
                        if (IsValidPtr(cgCls)) {
                            const auto& cgCo = GetClassOffsets(cgCls);
                            if (cgCo.offGoalAction >= 0) {
                                cmdAct = static_cast<UObject*>(ReadPtr(cmdGoal, cgCo.offGoalAction));
                            }
                        }
                    }
                }
                if (!IsValidPtr(cmdAct) && co.fnGetCommanderAction) {
                    void* caPtr = nullptr;
                    if (CallPtrUFunc(reinterpret_cast<UObject*>(a), co.fnGetCommanderAction, caPtr) && IsValidPtr(caPtr)) {
                        cmdAct = static_cast<UObject*>(caPtr);
                    }
                }
                if (IsValidPtr(cmdAct)) {
                    UClass* caCls = g_fnGetClass(cmdAct);
                    if (IsValidPtr(caCls)) {
                        const auto& caCo = GetClassOffsets(caCls);
                        auto inspectGoal = [&](int32_t goalOff, bool hasAiTimer, bool& outIsActive) -> UObject* {
                            outIsActive = false;
                            if (goalOff < 0) return nullptr;
                            UObject* g = static_cast<UObject*>(ReadPtr(cmdAct, goalOff));
                            if (!IsValidPtr(g)) return nullptr;
                            UClass* gCls = g_fnGetClass(g);
                            if (!IsValidPtr(gCls)) return nullptr;
                            const auto& gCo = GetClassOffsets(gCls);
                            if (gCo.offGoalDeleted >= 0 && gCo.maskGoalDeleted &&
                                ReadBoolProp(g, gCo.offGoalDeleted, gCo.maskGoalDeleted)) return nullptr;
                            if (gCo.offGoalAchieved >= 0 && gCo.maskGoalAchieved &&
                                ReadBoolProp(g, gCo.offGoalAchieved, gCo.maskGoalAchieved)) return nullptr;
                            const bool gFailed = (gCo.offGoalFailed >= 0 && gCo.maskGoalFailed &&
                                                  ReadBoolProp(g, gCo.offGoalFailed, gCo.maskGoalFailed));
                            if (gCo.offGoalAction >= 0) {
                                UObject* gAct = static_cast<UObject*>(ReadPtr(g, gCo.offGoalAction));
                                if (IsValidPtr(gAct) && IsReadableRange(gAct, 0x28)) {
                                    outIsActive = true;
                                    return g;
                                }
                                // achievingAction == None: parked/preempted goal (e.g. during 3s cuffing) must NOT
                                // keep expired stuns active on SwatAICharacter (where LastTime*+*Duration covers tick 0).
                                // On SwatOfficer (!hasAiTimer, never cuffed), allow tick-0 unmatched !gFailed goals.
                                if (!hasAiTimer && !beingArr && !arrested && !gFailed) {
                                    outIsActive = true;
                                }
                                return g;
                            }
                            if (!gFailed) {
                                if (gCo.offGoalAchieved < 0 && gCo.fnGoalHasCompleted) {
                                    bool done = false;
                                    if (CallBoolUFunc(g, gCo.fnGoalHasCompleted, done) && done) return nullptr;
                                }
                                outIsActive = true;
                            }
                            return g;
                        };
                        bool gActFlag = false;
                        if (inspectGoal(caCo.offCmdFlashGoal, hasAiFlashTimer, gActFlag) && gActFlag) stunMask |= 1u;
                        if (inspectGoal(caCo.offCmdGasGoal, hasAiGasTimer, gActFlag) && gActFlag) stunMask |= 2u;
                        if (inspectGoal(caCo.offCmdPepperGoal, hasAiPepperTimer, gActFlag) && gActFlag) stunMask |= 4u;
                        if (UObject* sgRaw = inspectGoal(caCo.offCmdStungGoal, hasAiStungTimer, gActFlag)) {
                            const auto& sgCo = GetClassOffsets(g_fnGetClass(sgRaw));
                            const bool sgIsMelee = (sgCo.offStungIsMelee >= 0 && sgCo.maskStungIsMelee &&
                                                    ReadBoolProp(sgRaw, sgCo.offStungIsMelee, sgCo.maskStungIsMelee));
                            const bool sgHasGren = (sgCo.offStungGrenade >= 0 && IsValidPtr(ReadPtr(sgRaw, sgCo.offStungGrenade)));
                            if (gActFlag || !stungRefreshed) {
                                stungGoalChecked = true;
                                if (sgHasGren) stungGoalHasGrenade = true;
                                if (sgIsMelee) stungGoalIsMeleeFlag = true;
                            }
                            if (gActFlag) {
                                if (sgIsMelee) {
                                    stunMask = (stunMask & ~8u) | 64u;
                                } else {
                                    stunMask |= 8u;
                                }
                            }
                        }
                        if (inspectGoal(caCo.offCmdTasedGoal, hasAiTasedTimer, gActFlag) && gActFlag) stunMask |= 16u;
                        if (inspectGoal(caCo.offCmdC2Goal, hasAiC2Timer, gActFlag) && gActFlag) stunMask |= 32u;
                    }
                }
            }
            const float nowTs = g_sess.lastLevelTimeSec;
            if (nowTs > 0.01f) {
                auto timerActive = [&](int32_t offLast, int32_t offDur) -> bool {
                    if (offLast < 0 || offDur < 0) return false;
                    const float lt = ReadFloat(a, offLast);
                    const float dur = ReadFloat(a, offDur);
                    if (lt <= 0.01f || dur <= 0.01f || dur > 60.0f) return false;
                    const float dt = nowTs - lt;
                    return (dt >= -0.05f && dt < dur);
                };
                if ((stunMask & 1u) == 0 && timerActive(co.offLastTimeFlash, co.offFlashDur)) stunMask |= 1u;
                if ((stunMask & 2u) == 0 && timerActive(co.offLastTimeGas, co.offGasDur)) stunMask |= 2u;
                if ((stunMask & 4u) == 0 && timerActive(co.offLastTimePepper, co.offPepperDur)) stunMask |= 4u;
                if ((stunMask & (8u | 64u | 256u | 512u)) == 0 && timerActive(co.offLastTimeStung, co.offStungDur)) {
                    if (stungGoalIsMeleeFlag) stunMask |= 64u;
                    else stunMask |= 8u;
                }
                if ((stunMask & 16u) == 0 && timerActive(co.offLastTimeTased, co.offTasedDur)) stunMask |= 16u;
                if ((stunMask & 32u) == 0 && timerActive(co.offLastTimeC2, co.offC2Dur)) stunMask |= 32u;
            }
            // Fallback for any custom AI subclass without CommanderGoal / LastTime* properties
            if (stunMask == 0 && co.offAiCommander < 0 && co.offLastTimeFlash < 0) {
                bool anyAiStun = true;
                if (co.fnIsStunned && CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsStunned, tmpB)) {
                    anyAiStun = tmpB;
                }
                if (anyAiStun) {
                    if (co.fnIsFlashbanged && CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsFlashbanged, tmpB) && tmpB) stunMask |= 1u;
                    if (co.fnIsGassed && CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsGassed, tmpB) && tmpB) stunMask |= 2u;
                    if (co.fnIsPepperSprayed && CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsPepperSprayed, tmpB) && tmpB) stunMask |= 4u;
                    if (co.fnIsStung && CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsStung, tmpB) && tmpB) stunMask |= 8u;
                    if (co.fnIsTased && CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsTased, tmpB) && tmpB) stunMask |= 16u;
                    if (co.fnIsStunnedByC2 && CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsStunnedByC2, tmpB) && tmpB) stunMask |= 32u;
                    if (stunMask == 0 && co.fnIsStunned) stunMask |= 8u;
                }
            }
        }

        // Correlate Melee Attack (bit 64), Beanbag/Less-Lethal (bit 256), Triple Baton/Direct Hit (bit 512),
        // Melee Contact Taser (bit 128), Pepper-Ball (bit 1024), and Pepper Spray (bit 4) across ALL modes (SP/PVE/PVP)!

        auto findNearbyMelee = [&](bool wantTaser) -> const RecentMeleeSwing* {
            const RecentMeleeSwing* best = nullptr;
            float bestDist = 230.0f;
            for (auto rit = g_sess.recentMelees.rbegin(); rit != g_sess.recentMelees.rend(); ++rit) {
                const int32_t age = tMs - rit->tMs;
                if (age < -50) continue;
                if (age > 950) break;
                if (rit->attackerId == um.id) continue;
                if (rit->isMeleeTaser != wantTaser) continue;
                if (wantTaser) {
                    auto tfit = g_sess.lastTaserFireMs.find(rit->attackerId);
                    if (tfit != g_sess.lastTaserFireMs.end() && std::abs(tMs - tfit->second) < 250) continue;
                }
                const float d3 = std::sqrt(
                    (loc.X - rit->x) * (loc.X - rit->x) +
                    (loc.Y - rit->y) * (loc.Y - rit->y) +
                    (loc.Z - rit->z) * (loc.Z - rit->z));
                if (d3 <= bestDist) {
                    bestDist = d3;
                    best = &(*rit);
                }
            }
            return best;
        };

        auto emitNonLethalHit = [&](const char* kind, const std::string& atkId, const std::string& wepName,
                                    float ax, float ay, float az, bool hasALoc, int32_t& lastEvMs, int32_t minGapMs) {
            if (lastEvMs > 0 && (tMs - lastEvMs) < minGapMs) return;
            lastEvMs = tMs;
            ReplayEvent nev{};
            nev.tMs = tMs;
            nev.type = "nonlethal_hit";
            nev.gadget = kind;
            nev.actorId = atkId;
            nev.targetId = um.id;
            nev.weapon = wepName;
            if (hasALoc && std::isfinite(ax) && std::isfinite(ay)) {
                nev.x = ax; nev.y = ay; nev.z = std::isfinite(az) ? az : loc.Z;
                nev.tx = loc.X; nev.ty = loc.Y; nev.tz = loc.Z;
                nev.hasEnd = true;
            } else {
                nev.x = loc.X; nev.y = loc.Y; nev.z = loc.Z;
            }
            g_sess.arch->events.push_back(std::move(nev));
        };

        // 1) Stung/Dazed disambiguation: Stinger(8) vs Melee(64) vs Beanbag/Less-Lethal(256) vs TripleBaton/DirectHit(512)
        const bool anyStungNow = ((stunMask & (8u | 64u | 256u | 512u)) != 0);
        bool deferredStungRefresh = false;
        bool isStungRestart = false;
        if (!anyStungNow) {
            ls.stungIsMelee = false;
            ls.activeStingKind = 0;
        } else {
            const bool wasAnyStung = ((ls.stunMask & (8u | 64u | 256u | 512u)) != 0);
            if (!wasAnyStung || stungRefreshed) {
                ls.stunStartMs = tMs;
            }
            const bool freshPendingSting = (ls.pendingStingMs > ls.appliedStingMs && (tMs - ls.pendingStingMs) <= 700);
            isStungRestart = (!wasAnyStung && sameStungImpact && !stungRefreshed && !freshPendingSting);
            const RecentMeleeSwing* mHit = nullptr;

            if (isStungRestart) {
                ls.activeStingKind = ls.lastImpactStingKind;
                ls.stungIsMelee = (ls.activeStingKind == 4u);
            } else {
                if (freshPendingSting) {
                    ls.activeStingKind = ls.pendingStingKind;
                    ls.appliedStingMs = ls.pendingStingMs;
                    ls.stungIsMelee = (ls.activeStingKind == 4u);
                }
                if (playerStingWeaponEnum >= 0) {
                    if (playerStingWeaponEnum == 4) { ls.activeStingKind = 4u; ls.stungIsMelee = true; }
                    else if (playerStingWeaponEnum == 1) { ls.activeStingKind = 1u; ls.stungIsMelee = false; }
                    else if (playerStingWeaponEnum == 2 || playerStingWeaponEnum == 3) { ls.activeStingKind = 2u; ls.stungIsMelee = false; }
                    else if (!freshPendingSting) { ls.activeStingKind = 0u; ls.stungIsMelee = false; }
                } else if (stungGoalIsMeleeFlag) {
                    ls.activeStingKind = 4u;
                    ls.stungIsMelee = true;
                    mHit = findNearbyMelee(false);
                } else if (stungGoalHasGrenade && !freshPendingSting && !stungRefreshed) {
                    ls.activeStingKind = 0u;
                    ls.stungIsMelee = false;
                } else if (!freshPendingSting && ls.activeStingKind != 1u && ls.activeStingKind != 2u &&
                           (!wasAnyStung || stungRefreshed || ls.stungIsMelee)) {
                    mHit = findNearbyMelee(false);
                    if (mHit != nullptr) {
                        ls.activeStingKind = 4u;
                        ls.stungIsMelee = true;
                    }
                }
            }
            ls.lastImpactStingKind = ls.activeStingKind;

            stunMask &= ~(8u | 64u | 256u | 512u);
            if (ls.activeStingKind == 4u || ls.stungIsMelee) {
                stunMask |= 64u;
                const bool prevMelee = ((ls.stunMask & 64u) != 0);
                if ((!prevMelee && !isStungRestart) || stungRefreshed) {
                    if (!mHit) mHit = findNearbyMelee(false);
                    ReplayEvent mev{};
                    mev.tMs = tMs;
                    mev.type = "melee_hit";
                    mev.gadget = "melee";
                    mev.targetId = um.id;
                    if (mHit) {
                        mev.actorId = mHit->attackerId;
                        mev.weapon = mHit->weapon;
                        mev.x = mHit->x; mev.y = mHit->y; mev.z = mHit->z;
                        mev.tx = loc.X; mev.ty = loc.Y; mev.tz = loc.Z;
                        mev.hasEnd = true;
                    } else {
                        mev.x = loc.X; mev.y = loc.Y; mev.z = loc.Z;
                    }
                    g_sess.arch->events.push_back(std::move(mev));
                    // Direct CO-OP Melee ROE check (hostages -> hj, teammates -> oj; suspects only trigger uof on incapacitation!)
                    if (g_sess.arch->isCoop && mHit && IsSwatUnitById(mHit->attackerId) && mHit->attackerId != um.id) {
                        std::string meleeRoe;
                        if (co.isSwatHostage) meleeRoe = "hj";
                        else if (co.isSwatOfficer || (co.isSwatPlayer && IsSwatUnitById(um.id))) meleeRoe = "oj";
                        if (!meleeRoe.empty()) {
                            EmitRoeViolation(mHit->attackerId, um.id, meleeRoe, mHit->weapon, true,
                                             mHit->x, mHit->y, mHit->z, loc.X, loc.Y, loc.Z, true, tMs);
                        }
                    }
                }
            } else if (ls.activeStingKind == 1u) {
                stunMask |= 256u;
                const bool prevBb = ((ls.stunMask & 256u) != 0);
                if ((!prevBb && !isStungRestart) || stungRefreshed || freshPendingSting) {
                    const bool useP = ((tMs - ls.pendingStingMs) <= 800 && ls.pendingStingKind == 1u);
                    if (useP && !ls.pendingStingActor.empty()) {
                        ls.lastStingActor = ls.pendingStingActor;
                        if (!ls.pendingStingWeapon.empty()) ls.lastStingWeapon = ls.pendingStingWeapon;
                        emitNonLethalHit("beanbag",
                                         ls.pendingStingActor,
                                         !ls.pendingStingWeapon.empty() ? ls.pendingStingWeapon : "Less Lethal Shotgun",
                                         ls.pendingStingAx, ls.pendingStingAy, ls.pendingStingAz,
                                         ls.pendingStingHasActorLoc,
                                         ls.lastNlEventBeanbagMs, 450);
                    } else if (playerStingWeaponEnum == 1) {
                        // SwatPlayer.LastStingWeapon == LessLethalShotgun: defer to postStunFixes to resolve real shooter/weapon!
                        deferredStungRefresh = true;
                    } else {
                        // Follow-up hit while already stunned (e.g. actor visited before shooter in Level.Actors):
                        // defer to postStunFixes so real shooter & weapon name are matched instead of blank-actor "Less Lethal Shotgun"!
                        deferredStungRefresh = true;
                    }
                }
            } else if (ls.activeStingKind == 2u) {
                stunMask |= 512u;
                const bool prevBt = ((ls.stunMask & 512u) != 0);
                if ((!prevBt && !isStungRestart) || stungRefreshed || freshPendingSting) {
                    const bool useP = ((tMs - ls.pendingStingMs) <= 800 && ls.pendingStingKind == 2u);
                    if (useP && !ls.pendingStingActor.empty()) {
                        ls.lastStingActor = ls.pendingStingActor;
                        if (!ls.pendingStingWeapon.empty()) ls.lastStingWeapon = ls.pendingStingWeapon;
                        emitNonLethalHit("baton",
                                         ls.pendingStingActor,
                                         !ls.pendingStingWeapon.empty() ? ls.pendingStingWeapon : "Triple Baton",
                                         ls.pendingStingAx, ls.pendingStingAy, ls.pendingStingAz,
                                         ls.pendingStingHasActorLoc,
                                         ls.lastNlEventBatonMs, 450);
                    } else {
                        deferredStungRefresh = true;
                    }
                }
            } else {
                stunMask |= 8u;
            }
        }

        // 2) Melee Contact Taser (bit 128): Stingray / X12SG TriggerMeleeReaction -> ReactToBeingTased!
        const bool anyTasedNow = ((stunMask & 16u) != 0);
        if (!anyTasedNow) {
            ls.tasedIsMelee = false;
        } else {
            const bool wasAnyTased = ((ls.stunMask & (16u | 128u)) != 0);
            const bool isTasedRestart = (!wasAnyTased && sameTasedImpact && !tasedRefreshed);
            const RecentMeleeSwing* mtHit = nullptr;
            if (isTasedRestart) {
                ls.tasedIsMelee = ls.lastImpactTasedIsMelee;
            } else if (!wasAnyTased || tasedRefreshed) {
                mtHit = findNearbyMelee(true);
                if (mtHit != nullptr) {
                    ls.tasedIsMelee = true;
                } else {
                    ls.tasedIsMelee = false;
                }
            }
            ls.lastImpactTasedIsMelee = ls.tasedIsMelee;
            if (ls.tasedIsMelee) {
                stunMask = (stunMask & ~16u) | 128u;
                const bool prevMt = ((ls.stunMask & 128u) != 0);
                if ((!prevMt && !isTasedRestart) || tasedRefreshed) {
                    ReplayEvent tev{};
                    tev.tMs = tMs;
                    tev.type = "melee_taser";
                    tev.gadget = "melee_taser";
                    tev.targetId = um.id;
                    if (mtHit) {
                        tev.actorId = mtHit->attackerId;
                        tev.weapon = mtHit->weapon;
                        tev.x = mtHit->x; tev.y = mtHit->y; tev.z = mtHit->z;
                        tev.tx = loc.X; tev.ty = loc.Y; tev.tz = loc.Z;
                        tev.hasEnd = true;
                    } else {
                        tev.x = loc.X; tev.y = loc.Y; tev.z = loc.Z;
                    }
                    g_sess.arch->events.push_back(std::move(tev));
                }
            }
        }

        // 3) CS Gas (bit 2) vs Pepper-Ball / CSBallBase (bit 1024): CSBallBase calls ReactToCSGas(Self)!
        const bool anyGasNow = ((stunMask & 2u) != 0);
        bool isGasRestart = false;
        if (!anyGasNow) {
            ls.activeGasIsPepperBall = false;
        } else {
            const bool wasAnyGas = ((ls.stunMask & (2u | 1024u)) != 0);
            const bool freshPendingGas = (ls.pendingGasMs > ls.appliedGasMs && (tMs - ls.pendingGasMs) <= 800);
            isGasRestart = (!wasAnyGas && sameGasImpact && !gasRefreshed && !freshPendingGas);
            if (isGasRestart) {
                ls.activeGasIsPepperBall = ls.lastImpactGasIsPepperBall;
            } else if (freshPendingGas) {
                ls.activeGasIsPepperBall = ls.pendingGasIsPepperBall;
                ls.appliedGasMs = ls.pendingGasMs;
            } else if (gasRefreshed) {
                ls.activeGasIsPepperBall = false;
            }
            ls.lastImpactGasIsPepperBall = ls.activeGasIsPepperBall;
            if (ls.activeGasIsPepperBall) {
                stunMask = (stunMask & ~2u) | 1024u;
                const bool prevPb = ((ls.stunMask & 1024u) != 0);
                if ((!prevPb && !isGasRestart) || gasRefreshed || freshPendingGas) {
                    const bool useP = ((tMs - ls.pendingGasMs) <= 1000 && ls.pendingGasIsPepperBall);
                    emitNonLethalHit("pepper_ball",
                                     useP ? ls.pendingGasActor : "",
                                     useP && !ls.pendingGasWeapon.empty() ? ls.pendingGasWeapon : "Pepper-ball",
                                     ls.pendingGasAx, ls.pendingGasAy, ls.pendingGasAz,
                                     useP && ls.pendingGasHasActorLoc,
                                     ls.lastNlEventPballMs, 1400);
                }
            }
        }

        // 4) Pepper Spray / Fire Extinguisher (bit 4) hit event (works identically across SP, MP PVE, MP PVP!)
        bool needPepperPostFix = false;
        if ((stunMask & 4u) != 0) {
            const bool prevPep = ((ls.stunMask & 4u) != 0);
            const bool isPepperRestart = (!prevPep && samePepperImpact && !pepperRefreshed);
            if ((!prevPep && !isPepperRestart) || pepperRefreshed) {
                const bool useP = ((tMs - ls.pendingPepperMs) <= 1000 && !ls.pendingPepperActor.empty());
                if (useP) {
                    emitNonLethalHit("pepper_spray",
                                     ls.pendingPepperActor,
                                     !ls.pendingPepperWeapon.empty() ? ls.pendingPepperWeapon : "Pepper Spray",
                                     ls.pendingPepperAx, ls.pendingPepperAy, ls.pendingPepperAz,
                                     ls.pendingPepperHasActorLoc,
                                     ls.lastNlEventPsprayMs, 1400);
                } else {
                    needPepperPostFix = true;
                }
            }
        }

        if (curLastStungSec > 0.01f) ls.lastStungTimeSec = curLastStungSec;
        if (curLastTasedSec > 0.01f) ls.lastTasedTimeSec = curLastTasedSec;
        if (curLastGasSec > 0.01f) ls.lastGasTimeSec = curLastGasSec;
        if (curLastPepperSec > 0.01f) ls.lastPepperTimeSec = curLastPepperSec;

        // Speed-independent, 100% authoritative walk/run detection matching SwatPawn::GetMovementAnimSet()
        // across ALL armor classes (No/Light/Heavy), SEF/FR/FRTE weight/bulk, ADS, briefcase, stairs, strafe, and leg injuries!
        // Velocity is ONLY used to distinguish stationary (0) vs actually moving (>= 6 UU/s).
        const bool isMoving = (!co.isSniperPawn && !isDead && !isIncap && !arrested && horizSpd >= 6.0f);
        // Verified in SwatGame.dll :: ASwatPawn::execIsLowerBodyInjured:
        // Base SwatPawn::IsLowerBodyInjured() forwards to APawn::eventIsInjured() (ANY Health < MaxHealth!),
        // NOT a real leg injury! Only SwatPlayer overrides IsLowerBodyInjured() to check CurrentLimp >= LimpThreshold.
        // Restrict limping strictly to SwatPlayer so injured AI officers/suspects never falsely lose running status!
        bool limping = false;
        if (co.isSwatPlayer && !isDead && !isIncap && !arrested && co.fnIsLowerBodyInjured &&
            CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsLowerBodyInjured, tmpB)) {
            limping = tmpB;
        }
        bool walkingAnim = isWalkingFlag || hasBriefcase;
        if (isMoving && !crouched && co.fnShouldPlayWalking &&
            CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnShouldPlayWalking, tmpB)) {
            walkingAnim = tmpB || hasBriefcase;
        }
        bool forcedSlowAnim = limping || (um.role != "player" && stunMask != 0);
        if (isMoving && !crouched && !walkingAnim && !forcedSlowAnim && co.fnCanBeArrestedNow &&
            CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnCanBeArrestedNow, tmpB) && tmpB) {
            forcedSlowAnim = true;
        }
        const bool isRunning = (isMoving && !crouched && !walkingAnim && !forcedSlowAnim);

        // 3 lean / head-look mechanics verified across Vanilla 1.1 ~ TSS ~ FR ~ SEF_FR ~ SEF-FRTE2:
        // 1) Pawn.LeanState (1=Left, 2=Right): standard Q/E lean (Vanilla/TSS) or CTRL+A/D big lean (FRTE)
        // 2) SwatPlayer.LWS (1=Lean_Left, 2=Lean_Right): Q/E mobile small lean/tilt (FR/SEF/FRTE)
        // 3) Pawn.bShoulderLook: free-look head turn (FRTE), body yaw locked while view yaw turns freely
        uint8_t leanState = 0;
        if (!isDead && !isIncap && !arrested && co.offLeanState >= 0) {
            const uint8_t rawLean = ReadByte(a, co.offLeanState);
            const float la = (co.offLeanAlpha >= 0) ? ReadFloat(a, co.offLeanAlpha) : 1.0f;
            if ((rawLean == 1u || rawLean == 2u) && (!std::isfinite(la) || la > 0.08f)) {
                leanState = rawLean;
            }
        }
        uint8_t tiltState = 0;
        if (!isDead && !isIncap && !arrested && co.offLWS >= 0) {
            const uint8_t rawLws = ReadByte(a, co.offLWS);
            if (rawLws == 1u || rawLws == 2u) {
                tiltState = rawLws;
            }
        }
        // 4. Pure-memory CO-OP Officer Compliance Shout polling (immune to UE2 UScript-to-UScript VM ProcessEvent bypass!)
        //    - AI Officers (SwatOfficer extends SwatAI): SwatAI.CurrentEffectEventName / CurrentSeed / bEffectEventStillPlaying
        //    - Human Players (SwatPlayer -> SwatGamePlayerController.ComplianceTimer -> Engine.Timer.LastStartTime)
        if (g_sess.arch->isCoop && !isDead && !isIncap && !arrested) {
            if (co.isSwatOfficer && co.offCurEffectEventName >= 0 && g_fnFNameSafeString) {
                const int32_t evIdx = ReadInt32(a, co.offCurEffectEventName);
                const int32_t seed = (co.offCurEffectSeed >= 0) ? ReadInt32(a, co.offCurEffectSeed) : 0;
                const bool playing = (co.offEffectStillPlaying >= 0 && co.maskEffectStillPlaying)
                    ? ReadBoolProp(a, co.offEffectStillPlaying, co.maskEffectStillPlaying) : true;
                if (evIdx > 0 && (seed != ls.lastShoutSeed || evIdx != ls.lastShoutEffectIdx)) {
                    ls.lastShoutSeed = seed;
                    ls.lastShoutEffectIdx = evIdx;
                    if (playing && (!g_fnFNameGetMaxNames || evIdx < g_fnFNameGetMaxNames())) {
                        const wchar_t* evW = g_fnFNameSafeString(evIdx);
                        if (IsValidPtr(evW) && (evW[0] == L'A' || evW[0] == L'a')) {
                            const bool isComply = (_wcsicmp(evW, L"AnnouncedComply") == 0);
                            const bool isComplyGun = !isComply && (_wcsicmp(evW, L"AnnouncedComplyWithGun") == 0);
                            if (isComply || isComplyGun) {
                                EmitOfficerShout(a, nullptr, isComplyGun, tMs);
                            }
                        }
                    }
                }
            } else if (co.isSwatPlayer && IsSwatUnitById(um.id) && co.offController >= 0) {
                AActor* ctrl = static_cast<AActor*>(ReadPtr(a, co.offController));
                if (IsValidPtr(ctrl) && g_fnGetClass) {
                    UClass* ccls = g_fnGetClass(reinterpret_cast<const UObject*>(ctrl));
                    if (IsValidPtr(ccls)) {
                        const auto& cco = GetClassOffsets(ccls);
                        if (cco.offComplianceTimer >= 0) {
                            AActor* ctimer = static_cast<AActor*>(ReadPtr(ctrl, cco.offComplianceTimer));
                            if (IsValidPtr(ctimer)) {
                                UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(ctimer));
                                if (IsValidPtr(tcls)) {
                                    const auto& tco = GetClassOffsets(tcls);
                                    if (tco.offTimerLastStart >= 0) {
                                        const float startSec = ReadFloat(ctimer, tco.offTimerLastStart);
                                        if (startSec > 0.01f &&
                                            std::fabs(startSec - ls.lastComplyTimerStart) > 0.02f &&
                                            g_sess.lastLevelTimeSec > 0.01f &&
                                            std::fabs(g_sess.lastLevelTimeSec - startSec) < 0.75f) {
                                            ls.lastComplyTimerStart = startSec;
                                            if (tMs >= ls.lastComplySuppressUntilMs) {
                                                EmitOfficerShout(a, nullptr, false, tMs);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        const bool shoulderLook = (!isDead && !isIncap && !arrested &&
                                   co.offShoulderLook >= 0 && co.maskShoulderLook &&
                                   ReadBoolProp(a, co.offShoulderLook, co.maskShoulderLook));
        // True aim yaw: human players aim via Controller->Rotation.Yaw (ServerMove ViewYaw), while AI units rotate Pawn.Rotation.Yaw.
        const float aimYawDeg = co.isSwatPlayer ? viewYawDeg : pawnYawDeg;
        const bool hasAimDelta = (shoulderLook || leanState != 0u);
        int32_t headDeltaDeg = 0;
        if (leanState != 0u) {
            // Verified in Engine.dll APawn::UpdateLeaning / ApplyLeanAlphaDelta:
            // During big lean (LeanState != None), the leaning body axis stays locked on Pawn.LeanLockedYaw
            // (even on dedicated servers where ServerMove overwrites Pawn.Rotation.Yaw to ViewYaw), while only
            // weapon/view aim rotates in-place at the leaned-out position (including simultaneous bShoulderLook!).
            yawDeg = (co.offLeanLockedYaw >= 0)
                ? (static_cast<float>(ReadInt32(a, co.offLeanLockedYaw) & 65535) * (360.0f / 65536.0f))
                : pawnYawDeg;
            float dAim = aimYawDeg - yawDeg;
            while (dAim > 180.0f) dAim -= 360.0f;
            while (dAim < -180.0f) dAim += 360.0f;
            headDeltaDeg = static_cast<int32_t>(std::lround(dAim * 0.5f)) * 2;
            if (headDeltaDeg <= -180) headDeltaDeg = 180; // Keep encoded value in [2, 360] (never 0) for legacy replay compatibility!
            if (headDeltaDeg > 180) headDeltaDeg = 180;
        } else if (shoulderLook) {
            // Trust authentic engine Pawn.Rotation.Yaw (body) vs Controller.Rotation.Yaw (head/view):
            // - FRTE 12.24+ MP & Single-Player: ServerMove preserves Pawn.Rotation.Yaw while ViewYaw turns freely (<= +/-137.3 deg).
            // - Pre-12.24 FRTE MP: ServerMove rotates Pawn.Rotation.Yaw with ViewYaw (body & view turn together),
            //   so diff is ~0 deg -> body keeps its true live yaw and viewer displays "自由转头" instead of a fabricated 180 deg neck twist!
            yawDeg = pawnYawDeg;
            float dHead = viewYawDeg - pawnYawDeg;
            while (dHead > 180.0f) dHead -= 360.0f;
            while (dHead < -180.0f) dHead += 360.0f;
            headDeltaDeg = static_cast<int32_t>(std::lround(dHead * 0.5f)) * 2;
            if (headDeltaDeg <= -180) headDeltaDeg = 180;
            if (headDeltaDeg > 180) headDeltaDeg = 180;
        }

        uint32_t flags = 0;
        if (!isDead) flags |= 1u;
        if (crouched) flags |= 2u;
        if (arrested) flags |= 4u;
        if (isIncap) flags |= 8u;
        if (beingArr) flags |= 16u;
        if (compliant) flags |= 32u;
        if (um.vip) flags |= 64u;
        if (um.team == "swat" && um.squad == "red") flags |= 128u;
        if (um.leader) flags |= 256u;
        if (reported || evacuated) flags |= 512u;
        if (isMoving && !evacuated) flags |= 1024u;
        if (isRunning && !evacuated) flags |= 2048u;
        if (hasBriefcase) flags |= 4096u;
        if (limping) flags |= 8192u;
        if (leanState == 1u) flags |= 16384u;
        if (leanState == 2u) flags |= 32768u;
        if (tiltState == 1u) flags |= 65536u;
        if (tiltState == 2u) flags |= 131072u;
        if (shoulderLook) flags |= 262144u;
        if (hasAimDelta) {
            const uint32_t encHead = static_cast<uint32_t>(headDeltaDeg + 180) & 0x1FFu;
            flags |= (encHead << 19u);
        }
        if (evacuated) flags |= (1u << 28u); // Bit 28 (268435456): FRTE2 EMT evacuated state

        std::string activeWeapon;
        std::string activeAmmo;
        std::string invStr;
        void* activeItemPtr = nullptr;
        UClass* activeItemCls = nullptr;
        int32_t activeItemNameIdx = -1;
        int32_t activeInMagRounds = -1;
        bool hasActiveInMag = false;
        if (co.isSniperPawn) {
            if (co.offSniperRifle >= 0) {
                activeItemPtr = ReadPtr(a, co.offSniperRifle);
                if (!IsValidPtr(activeItemPtr)) activeItemPtr = nullptr;
            }
            if (!activeItemPtr && co.fnGetActiveItem) {
                if (!CallPtrUFunc(reinterpret_cast<UObject*>(a), co.fnGetActiveItem, activeItemPtr) || !IsValidPtr(activeItemPtr)) {
                    activeItemPtr = nullptr;
                }
            }
            if (IsValidPtr(activeItemPtr)) {
                UObject* actObj = static_cast<UObject*>(activeItemPtr);
                activeItemCls = g_fnGetClass ? g_fnGetClass(actObj) : nullptr;
                activeItemNameIdx = ReadInt32(activeItemPtr, 0x20);
                if (SameUe2ObjIdentity(activeItemPtr, activeItemCls, activeItemNameIdx,
                                       ls.lastWeaponPtr, ls.lastWeaponClass, ls.lastWeaponNameIdx) &&
                    !ls.weapon.empty()) {
                    activeWeapon = ls.weapon;
                } else {
                    activeWeapon = FriendlyEquipmentName(actObj);
                    if (activeWeapon.empty()) activeWeapon = "Remington 700 Sniper rifle";
                }
                activeAmmo = ReadWeaponAmmoString(actObj, nullptr, &activeInMagRounds, &hasActiveInMag);
            }
        } else if (g_cfg.recordLoadouts && !isDead && co.fnGetActiveItem) {
            if (CallPtrUFunc(reinterpret_cast<UObject*>(a), co.fnGetActiveItem, activeItemPtr) && IsValidPtr(activeItemPtr)) {
                UObject* actObj = static_cast<UObject*>(activeItemPtr);
                activeItemCls = g_fnGetClass ? g_fnGetClass(actObj) : nullptr;
                activeItemNameIdx = ReadInt32(activeItemPtr, 0x20);
                // Reuse cached weapon friendly name ONLY when exact (ptr, UClass*, Name.Index) identity matches!
                if (SameUe2ObjIdentity(activeItemPtr, activeItemCls, activeItemNameIdx,
                                       ls.lastWeaponPtr, ls.lastWeaponClass, ls.lastWeaponNameIdx) &&
                    !ls.weapon.empty()) {
                    activeWeapon = ls.weapon;
                } else {
                    activeWeapon = FriendlyEquipmentName(actObj);
                }
                // Always read active weapon ammo at full sample rate (bullet-by-bullet even on 1200 RPM full-auto!)
                activeAmmo = ReadWeaponAmmoString(actObj, nullptr, &activeInMagRounds, &hasActiveInMag);
            } else {
                activeItemPtr = nullptr;
            }
        }
        // Event-driven 9-pocket LoadOut scan: fires immediately on spawn, weapon switch, shot/reload,
        // grenade throw, wedge/C2 deploy, item transfer/reclaim, or 4 Hz safety tick (cuts ~85% of idle 32 Hz LoadOut calls!)
        if (g_cfg.recordLoadouts && !isDead && (co.isSwatPlayer || co.isSwatOfficer)) {
            const bool needInvScan =
                !ls.hasSample || invRefreshThisTick ||
                (activeWeapon != ls.weapon) || (activeAmmo != ls.ammo) ||
                ((tMs - ls.lastInvScanMs) >= 250);
            if (needInvScan) {
                std::unordered_map<std::string, int32_t> curTacCounts;
                invStr = ReadPlayerInventoryString(a, co, &curTacCounts);
                ls.lastInvScanMs = tMs;
                if (ls.tacticalCountsReady && (ls.flags & 1u)) {
                    // Diff tactical item counts to detect reclaimed wedges & teammate item handoffs in SP & MP!
                    for (const auto& kv : curTacCounts) {
                        auto pit = ls.tacticalCounts.find(kv.first);
                        const int32_t prevC = (pit != ls.tacticalCounts.end()) ? pit->second : 0;
                        const int32_t diff = kv.second - prevC;
                        if (diff != 0) {
                            const std::string norm = NormalizeTransferItemKey(kv.first);
                            if (!norm.empty()) {
                                if (diff > 0) {
                                    g_sess.recentItemGains.push_back({tMs, um.id, kv.first, norm, diff, loc.X, loc.Y, loc.Z, false});
                                } else {
                                    g_sess.recentItemLosses.push_back({tMs, um.id, kv.first, norm, -diff, loc.X, loc.Y, loc.Z, false});
                                }
                            }
                        }
                    }
                    for (const auto& kv : ls.tacticalCounts) {
                        if (kv.second > 0 && curTacCounts.find(kv.first) == curTacCounts.end()) {
                            const std::string norm = NormalizeTransferItemKey(kv.first);
                            if (!norm.empty()) {
                                g_sess.recentItemLosses.push_back({tMs, um.id, kv.first, norm, kv.second, loc.X, loc.Y, loc.Z, false});
                            }
                        }
                    }
                }
                ls.tacticalCounts = std::move(curTacCounts);
                ls.tacticalCountsReady = true;
            } else {
                invStr = ls.inv;
            }
        } else if (isDead) {
            ls.tacticalCountsReady = false;
            ls.tacticalCounts.clear();
        }

        // State-diff weapon fire / pepper spray / taser / pepperball / breaching / GL detection!
        // Works 100% across Base, TSS, SEF, FR, FRTE even when TraceFire/BallisticFire run inside UScript VM.
        if (!isDead && IsValidPtr(activeItemPtr) && g_fnGetClass) {
            UClass* wcls = g_fnGetClass(static_cast<const UObject*>(activeItemPtr));
            if (IsValidPtr(wcls)) {
                const auto& wco = GetClassOffsets(wcls);
                const std::string effGadget = !wco.gadgetKind.empty() ? wco.gadgetKind : ClassifyGadgetClass(activeWeapon);
                if (co.isSwatEnemy && !effGadget.empty()) {
                    UpgradeUnitThreat(um, effGadget, false);
                }
                const float curNft = (wco.offNextFireTime >= 0) ? ReadFloat(activeItemPtr, wco.offNextFireTime) : -1.0f;
                int32_t curRounds = -1;
                std::string curAmmoClsName;
                std::string curAmmoFriendly;
                if (wco.offWepAmmo >= 0) {
                    UObject* ammoObj = static_cast<UObject*>(ReadPtr(activeItemPtr, wco.offWepAmmo));
                    if (IsValidPtr(ammoObj)) {
                        UClass* ammoCls = g_fnGetClass(ammoObj);
                        if (IsValidPtr(ammoCls)) {
                            const auto& aco = GetClassOffsets(ammoCls);
                            curAmmoClsName = aco.className;
                            // Keyed by UClass* (never freed/recycled mid-round across PVP respawns!)
                            auto anIt = g_ammoNameCache.find(ammoCls);
                            if (anIt != g_ammoNameCache.end()) {
                                curAmmoFriendly = anIt->second;
                            } else {
                                curAmmoFriendly = FriendlyEquipmentName(ammoObj);
                                if (g_ammoNameCache.size() < 256) {
                                    g_ammoNameCache.emplace(ammoCls, curAmmoFriendly);
                                }
                            }
                            if (hasActiveInMag) {
                                curRounds = activeInMagRounds;
                            } else if (IsConcreteAmmoUFunc(aco.fnRoundsRemaining)) {
                                int32_t rr = -1;
                                if (CallIntUFunc(ammoObj, aco.fnRoundsRemaining, rr)) {
                                    curRounds = rr;
                                }
                            }
                        }
                    }
                }
                bool curUsing = false;
                if (effGadget == "pepper_spray" && wco.fnIsBeingUsed) {
                    CallBoolUFunc(static_cast<UObject*>(activeItemPtr), wco.fnIsBeingUsed, curUsing);
                }

                const bool curSniperReloading = (co.isSniperPawn && co.offSniperReloading >= 0 && co.maskSniperReloading &&
                                                 ReadBoolProp(a, co.offSniperReloading, co.maskSniperReloading));
                bool sniperImpactPending = false;
                if (co.isSniperPawn) {
                    auto iit = g_sess.ammoImpacts.find(um.id);
                    if (iit != g_sess.ammoImpacts.end() && !iit->second.empty()) {
                        const int64_t nowQ = QpcNow();
                        const auto& lastImp = iit->second.back();
                        const bool sameImpWep = (!lastImp.wepPtr ||
                            (lastImp.wepPtr == activeItemPtr &&
                             (activeItemNameIdx < 0 || lastImp.wepNameIdx < 0 || lastImp.wepNameIdx == activeItemNameIdx)));
                        if (QpcUs(nowQ - lastImp.qpc) <= 150000 && sameImpWep) {
                            sniperImpactPending = true;
                        }
                    }
                }

                const bool sameLastWeapon = SameUe2ObjIdentity(
                    activeItemPtr, wcls, activeItemNameIdx,
                    ls.lastWeaponPtr, ls.lastWeaponClass, ls.lastWeaponNameIdx);
                if (sameLastWeapon || sniperImpactPending) {
                    const bool nftFired = sameLastWeapon &&
                                          (curNft > 0.01f && ls.lastNextFireTime >= 0.0f && curNft > ls.lastNextFireTime + 0.005f);
                    const bool ammoSpent = sameLastWeapon &&
                                           (curRounds >= 0 && ls.lastAmmoRounds > 0 && curRounds < ls.lastAmmoRounds);
                    const bool sniperReloadEdge = (co.isSniperPawn && sameLastWeapon &&
                                                   curSniperReloading && !ls.sniperReloadingPrev);
                    const int32_t minGap = (effGadget == "pepper_spray") ? 450 : (co.isSniperPawn ? 120 : 16);
                    const uint64_t lastPeSeq = g_sess.lastPeFireTickSeq[um.id];
                    const bool peAlreadyFiredSinceLastSample =
                        (lastPeSeq > g_sess.lastSampleTickSeq && lastPeSeq <= g_levelTickSeq && g_levelTickSeq > 0);
                    const bool sprayUse = (effGadget == "pepper_spray" && curUsing &&
                                           (g_sess.lastFireEventMs[um.id] == 0 || (tMs - g_sess.lastFireEventMs[um.id]) >= minGap));
                    if (!peAlreadyFiredSinceLastSample && (nftFired || ammoSpent || sprayUse || sniperImpactPending || sniperReloadEdge)) {
                        int32_t& lastFms = g_sess.lastFireEventMs[um.id];
                        if (lastFms == 0 || (tMs - lastFms) >= minGap) {
                            const std::string fireGadget = co.isSniperPawn ? "sniper" : effGadget;
                            std::vector<FVector> rawImpacts;
                            bool pairedEarlyCloud = false;
                            ReplayEvent fev = BuildFireEvent(level, a, co, um.id, loc, yawDeg, activeItemPtr, wco,
                                                             activeWeapon, fireGadget, tMs, nullptr, nullptr, &rawImpacts,
                                                             nullptr, nullptr, &pairedEarlyCloud);
                            if (!fev.type.empty()) {
                                lastFms = tMs;
                                const size_t evIdx = g_sess.arch->events.size();
                                const bool isPb = (fev.type == "pepper_ball");
                                RecordNonLethalShotIfNeeded(tMs, um.id, activeItemPtr, wco, activeWeapon, fireGadget,
                                                            fev, rawImpacts, curAmmoClsName, curAmmoFriendly);
                                g_sess.arch->events.push_back(std::move(fev));
                                if (isPb && !pairedEarlyCloud) {
                                    auto& q = g_sess.pendingPepperFireIdx[um.id];
                                    q.push_back(evIdx);
                                    while (q.size() > 24) q.pop_front();
                                    if (g_sess.forceProjDiscoverTicks < 4) g_sess.forceProjDiscoverTicks = 4;
                                }
                            }
                        }
                    }
                }
                // Track active HandheldEquipment::MeleeingStatus (0=Idle, 1=Started, 2=HitKeyFrame) for melee / melee-taser attribution
                const uint8_t curMeleeSt = (wco.offMeleeingStatus >= 0) ? ReadByte(activeItemPtr, wco.offMeleeingStatus) : 0u;
                if (curMeleeSt != 0u && curMeleeSt != ls.lastMeleeStatus) {
                    // Prune stale swings > 1.5s old
                    while (!g_sess.recentMelees.empty() && (tMs - g_sess.recentMelees.front().tMs) > 1500) {
                        g_sess.recentMelees.erase(g_sess.recentMelees.begin());
                    }
                    if (g_sess.recentMelees.size() < 32) {
                        g_sess.recentMelees.push_back({tMs, um.id, loc.X, loc.Y, loc.Z, aimYawDeg, wco.isMeleeTaserEquip, activeWeapon});
                    }
                }
                ls.lastMeleeStatus = curMeleeSt;

                ls.sniperReloadingPrev = curSniperReloading;
                ls.lastWeaponPtr = activeItemPtr;
                ls.lastWeaponClass = wcls;
                ls.lastWeaponNameIdx = activeItemNameIdx;
                ls.lastNextFireTime = curNft;
                ls.lastAmmoRounds = curRounds;

                // Authoritative ThrownWeapon pin-pull ("Cooking/Preparing") vs release ("Threw") state machine!
                // Verified directly against SwatGame.u (SwatPlayer ThrowingPrep/Throwing/ThrowingFinish) & UseGrenadeAction.uc:
                // - NEVER read stale ThrowHeldTime (SwatPlayer only clears it on the NEXT ThrowingPrep.BeginState()!).
                // - Human Player: idle holding grenade -> IsInProcessOfThrowing() == false (show NOTHING!).
                //   Pulling pin / cooking (ThrowingPrep & Throwing) -> IsInProcessOfThrowing() == true && !ThrownWeapon.IsBeingUsed() -> "Cooking"!
                //   Releasing / throwing (ThrowingFinish -> ThrownWeapon.Use()) -> ThrownWeapon.IsBeingUsed() == true -> end windup + "throw_release"!
                // - AI Officer: UseGrenadeAction.ThrowGrenade() calls LatentUse() -> IsBeingUsed() == true during pin-pull/windup,
                //   then projectile spawn sets throwWindupReleased=true and flips cleanly to "Threw"!
                if (g_cfg.recordGadgets && (co.isSwatPlayer || co.isSwatOfficer) && wco.isThrownWeapon && !effGadget.empty()) {
                    bool wepUsing = false;
                    if (wco.fnIsBeingUsed) {
                        CallBoolUFunc(static_cast<UObject*>(activeItemPtr), wco.fnIsBeingUsed, wepUsing);
                    }
                    bool windingUp = false;
                    bool releasingNow = false;
                    if (co.isSwatPlayer) {
                        bool inThrow = false;
                        if (co.fnIsInProcessOfThrowing) {
                            CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnIsInProcessOfThrowing, inThrow);
                        } else if (co.fnCanThrowPrep) {
                            bool canPrep = true;
                            if (CallBoolUFunc(reinterpret_cast<UObject*>(a), co.fnCanThrowPrep, canPrep)) {
                                inThrow = !canPrep;
                            }
                        }
                        if (!inThrow && !wepUsing) {
                            ls.throwWindupReleased = false;
                        } else if (wepUsing) {
                            // Entered ThrowingFinish -> ThrownWeapon.Use() -> actively throwing / releasing!
                            releasingNow = !ls.throwWindupReleased;
                            ls.throwWindupReleased = true;
                        } else if (inThrow && !ls.throwWindupReleased) {
                            // Pin pulled (state ThrowingPrep or state Throwing) -> actively preparing to throw!
                            windingUp = true;
                        }
                    } else {
                        // AI Officer (UseGrenadeAction): IsBeingUsed() turns true ONLY inside ThrowGrenade() -> LatentUse()
                        if (!wepUsing) {
                            ls.throwWindupReleased = false;
                        } else if (!ls.throwWindupReleased) {
                            windingUp = true;
                        }
                    }
                    if (windingUp && !ls.throwWindupActive) {
                        ls.throwWindupActive = true;
                        ls.throwWindupGadget = effGadget;
                        ReplayEvent tev{};
                        tev.tMs = tMs;
                        tev.type = "throw_windup";
                        tev.actorId = um.id;
                        tev.gadget = effGadget;
                        tev.x = loc.X; tev.y = loc.Y; tev.z = loc.Z;
                        tev.yawDeg = aimYawDeg; tev.hasYaw = true;
                        g_sess.arch->events.push_back(std::move(tev));
                    } else if (!windingUp && ls.throwWindupActive) {
                        ls.throwWindupActive = false;
                        ReplayEvent tev{};
                        tev.tMs = tMs;
                        tev.type = "throw_windup_end";
                        tev.actorId = um.id;
                        tev.gadget = ls.throwWindupGadget;
                        tev.x = loc.X; tev.y = loc.Y; tev.z = loc.Z;
                        g_sess.arch->events.push_back(std::move(tev));
                        ls.throwWindupGadget.clear();
                    }
                    if (releasingNow) {
                        ReplayEvent rev{};
                        rev.tMs = tMs;
                        rev.type = "throw_release";
                        rev.actorId = um.id;
                        rev.gadget = effGadget;
                        rev.x = loc.X; rev.y = loc.Y; rev.z = loc.Z;
                        rev.yawDeg = aimYawDeg; rev.hasYaw = true;
                        g_sess.arch->events.push_back(std::move(rev));
                    }
                } else {
                    ls.throwWindupReleased = false;
                    if (ls.throwWindupActive) {
                        ls.throwWindupActive = false;
                        ReplayEvent tev{};
                        tev.tMs = tMs;
                        tev.type = "throw_windup_end";
                        tev.actorId = um.id;
                        tev.gadget = ls.throwWindupGadget;
                        tev.x = loc.X; tev.y = loc.Y; tev.z = loc.Z;
                        g_sess.arch->events.push_back(std::move(tev));
                        ls.throwWindupGadget.clear();
                    }
                }

                // Universal QualifiedUseEquipment progress tracking (Toolkit lockpick / C2 plant / C2 disarm / Wedge / Cuffs / Bomb / Trap / Heal)
                if ((co.isSwatPlayer || co.isSwatOfficer) && wco.isQualifiedUse && wco.fnIsBeingUsed) {
                    bool qUsed = false;
                    CallBoolUFunc(static_cast<UObject*>(activeItemPtr), wco.fnIsBeingUsed, qUsed);
                    const bool hasUbtProp = (wco.offUseBeginTime >= 0);
                    const float curUbt = hasUbtProp ? ReadFloat(activeItemPtr, wco.offUseBeginTime) : 0.0f;
                    const bool curInt = (wco.offInterrupted >= 0 && wco.maskInterrupted)
                        ? ReadBoolProp(activeItemPtr, wco.offInterrupted, wco.maskInterrupted) : false;

                    // When switching to a QualifiedUseEquipment actor, immediately baseline any stale UseBeginTime
                    // already sitting on that actor (unless it was JUST written within <=0.25s while actively being used!).
                    if (!SameUe2ObjIdentity(activeItemPtr, wcls, activeItemNameIdx,
                                            ls.qualifyLastSeenPtr, ls.qualifyLastSeenClass, ls.qualifyLastSeenNameIdx)) {
                        const bool justStartedNow = hasUbtProp && qUsed && !curInt && (curUbt > 0.01f) &&
                            (g_sess.lastLevelTimeSec > 0.01f && std::fabs(g_sess.lastLevelTimeSec - curUbt) < 0.25f);
                        ls.qualifyLastSeenPtr = activeItemPtr;
                        ls.qualifyLastSeenClass = wcls;
                        ls.qualifyLastSeenNameIdx = activeItemNameIdx;
                        ls.qualifyLastSeenUbt = justStartedNow ? -1.0f : curUbt;
                    }

                    // Real HUD progress bar begins ONLY when UseBeginTime = Level.TimeSeconds actually updates
                    // (AFTER PlayBeginQualify intro animation finishes!). Tight 0.25s freshness + lastSeenUbt comparison
                    // guarantees a stale UseBeginTime from a prior interrupted/aborted attempt NEVER fires a phantom fast bar!
                    const bool ubtChanged = hasUbtProp && (curUbt > 0.01f) &&
                                            (std::fabs(curUbt - ls.qualifyLastSeenUbt) > 0.02f);
                    const bool freshUbt = ubtChanged &&
                                          (std::fabs(curUbt - ls.qualifyBeginSec) > 0.02f) &&
                                          (std::fabs(curUbt - ls.qualifyCompletedUbt) > 0.02f) &&
                                          (g_sess.lastLevelTimeSec > 0.01f && std::fabs(g_sess.lastLevelTimeSec - curUbt) < 0.25f);

                    // Close previous qualify action at the exact engine loop exit (BEFORE PlayEndQualify outro!)
                    if (ls.qualifyActive) {
                        const bool equipChanged = !SameUe2ObjIdentity(
                            activeItemPtr, wcls, activeItemNameIdx,
                            ls.qualifyEquipPtr, ls.qualifyEquipClass, ls.qualifyEquipNameIdx);
                        const bool finishedByTime = (hasUbtProp && g_sess.lastLevelTimeSec > 0.01f && ls.qualifyBeginSec > 0.01f &&
                                                     g_sess.lastLevelTimeSec >= ls.qualifyBeginSec + ls.qualifyDurSec - 0.02f);
                        if (equipChanged || !qUsed || curInt || freshUbt || finishedByTime) {
                            const int32_t elapsedMs = tMs - ls.qualifyStartMs;
                            const bool reachedFullTime = finishedByTime ||
                                (elapsedMs >= static_cast<int32_t>(ls.qualifyDurSec * 1000.0f * 0.85f));
                            // Any superseded (freshUbt), switched, flagged Interrupted, or early-ended (<85% qualify duration)
                            // bar is strictly "interrupted" — NEVER shrink action_start.duration into a fake 100% speed-bar!
                            const bool interrupted = curInt || equipChanged || freshUbt || !reachedFullTime;
                            ReplayEvent aev{};
                            aev.tMs = tMs;
                            aev.type = "action_end";
                            aev.actorId = um.id;
                            aev.gadget = ls.qualifyKind;
                            aev.doorId = ls.qualifyDoorId;
                            aev.targetId = ls.qualifyTargetId;
                            aev.text = interrupted ? "interrupted" : "done";
                            aev.x = loc.X; aev.y = loc.Y; aev.z = loc.Z;
                            aev.tx = ls.qualifyTx; aev.ty = ls.qualifyTy; aev.tz = ls.qualifyTz;
                            aev.hasEnd = true;
                            g_sess.arch->events.push_back(std::move(aev));
                            if (!interrupted && !ls.qualifyDoorId.empty()) {
                                if (ls.qualifyKind == "c2_disarm") {
                                    g_sess.lastC2DisarmMsByDoor[ls.qualifyDoorId] = tMs;
                                    g_sess.lastC2DisarmActorByDoor[ls.qualifyDoorId] = um.id;
                                } else if (ls.qualifyKind == "wedge_place") {
                                    g_sess.lastWedgePlaceByDoor[ls.qualifyDoorId] = {tMs, um.id};
                                } else if (ls.qualifyKind == "wedge_remove") {
                                    g_sess.lastWedgeRemoveByDoor[ls.qualifyDoorId] = {tMs, um.id};
                                } else if (ls.qualifyKind == "lockpick") {
                                    g_sess.lastLockpickByDoor[ls.qualifyDoorId] = {tMs, um.id};
                                } else if (ls.qualifyKind == "c2_plant") {
                                    g_sess.lastC2PlantByDoor[ls.qualifyDoorId] = {tMs, um.id};
                                }
                            }
                            ls.qualifyCompletedUbt = ls.qualifyBeginSec;
                            ls.qualifyActive = false;
                            ls.qualifyEquipPtr = nullptr;
                            ls.qualifyEquipClass = nullptr;
                            ls.qualifyEquipNameIdx = -1;
                            ls.qualifyStartEventIdx = static_cast<size_t>(-1);
                        }
                    }

                    // Start new qualify action strictly when UseBeginTime anchors (eliminates intro phantom bars!)
                    const bool readyToStart = hasUbtProp ? freshUbt : true;
                    if (!ls.qualifyActive && qUsed && !curInt && readyToStart) {
                        AActor* otherActor = (wco.offEquipOther >= 0)
                            ? static_cast<AActor*>(ReadPtr(activeItemPtr, wco.offEquipOther)) : nullptr;
                        std::string qKind = "interact";
                        std::string qDoorId;
                        std::string qTargetId;
                        float tx = loc.X, ty = loc.Y, tz = loc.Z;
                        float dur = 3.0f;

                        auto resolveNearestDoor = [&](float px, float py, float pz) -> std::string {
                            std::string bestId;
                            float bestD = 110.0f;
                            for (const auto& dkv : g_sess.liveDoors) {
                                const auto& dr = dkv.second;
                                if (std::fabs(dr.z - pz) > 125.0f) continue;
                                const float dd = std::hypot(dr.x - px, dr.y - py);
                                if (dd < bestD) { bestD = dd; bestId = dr.id; }
                            }
                            return bestId;
                        };

                        const bool isHeal = wco.isHealEquip ||
                            ContainsAsciiI(activeWeapon, "FieldDress") || ContainsAsciiI(activeWeapon, "Bandage") ||
                            ContainsAsciiI(activeWeapon, "Medkit") || ContainsAsciiI(activeWeapon, "MedPack") ||
                            ContainsAsciiI(activeWeapon, "FirstAid") || ContainsAsciiI(activeWeapon, "Tourniquet") ||
                            activeWeapon.find("\xe6\xad\xa2\xe8\xa1\x80\xe5\xb8\xa6") != std::string::npos || // ZH localized mod: tourniquet
                            activeWeapon.find("\xe7\xbb\xb7\xe5\xb8\xa6") != std::string::npos ||         // ZH localized mod: bandage
                            activeWeapon.find("\xe5\x8c\xbb\xe7\x96\x97") != std::string::npos ||         // ZH localized mod: medical
                            activeWeapon.find("\xe6\x80\xa5\xe6\x95\x91") != std::string::npos;           // ZH localized mod: first aid

                        if (IsValidPtr(otherActor) && g_fnGetClass) {
                            UClass* otCls = g_fnGetClass(reinterpret_cast<const UObject*>(otherActor));
                            if (IsValidPtr(otCls)) {
                                const auto& otCo = GetClassOffsets(otCls);
                                const FVector ol = ReadVec(otherActor, otCo.offLoc);
                                if (std::isfinite(ol.X) && std::isfinite(ol.Y) && std::isfinite(ol.Z)) {
                                    tx = ol.X; ty = ol.Y; tz = ol.Z;
                                }
                                auto dpit = g_sess.doorByPtr.find(otherActor);
                                if (dpit != g_sess.doorByPtr.end() && dpit->second < g_sess.arch->initialDoors.size()) {
                                    qDoorId = g_sess.arch->initialDoors[dpit->second].id;
                                    tx = g_sess.arch->initialDoors[dpit->second].x;
                                    ty = g_sess.arch->initialDoors[dpit->second].y;
                                    tz = g_sess.arch->initialDoors[dpit->second].z;
                                } else if (otCo.isDeployedWedge || otCo.isDeployedC2) {
                                    // Verified in SwatGame.u: DeployedC2ChargeBase & DeployedWedgeBase use AssociatedDoor!
                                    AActor* assocDoor = (otCo.offAssociatedDoor >= 0)
                                        ? static_cast<AActor*>(ReadPtr(otherActor, otCo.offAssociatedDoor)) : nullptr;
                                    if (!IsValidPtr(assocDoor) && otCo.offOwner >= 0) {
                                        assocDoor = static_cast<AActor*>(ReadPtr(otherActor, otCo.offOwner));
                                    }
                                    auto odp = g_sess.doorByPtr.find(assocDoor);
                                    if (odp != g_sess.doorByPtr.end() && odp->second < g_sess.arch->initialDoors.size()) {
                                        qDoorId = g_sess.arch->initialDoors[odp->second].id;
                                    } else {
                                        qDoorId = resolveNearestDoor(tx, ty, tz);
                                    }
                                } else {
                                    auto tpit = g_sess.trapIdByPtr.find(otherActor);
                                    if (tpit != g_sess.trapIdByPtr.end()) {
                                        qTargetId = tpit->second;
                                        auto ltit = g_sess.liveTraps.find(qTargetId);
                                        if (ltit != g_sess.liveTraps.end()) qDoorId = ltit->second.doorId;
                                    } else {
                                        qTargetId = LookupActorUnitId(otherActor);
                                    }
                                }

                                if (wco.isC2Equip) qKind = "c2_plant";
                                else if (wco.isWedgeEquip) qKind = "wedge_place";
                                else if (wco.isCuffsEquip) qKind = "cuff";
                                else if (isHeal) {
                                    if (otherActor != a && !qTargetId.empty() && qTargetId != um.id) {
                                        qKind = "heal_other";
                                    } else {
                                        qKind = "heal_self";
                                        qTargetId = um.id;
                                    }
                                } else if (wco.isToolkit) {
                                    if (otCo.isBomb) qKind = "bomb_defuse";
                                    else if (otCo.isBoobyTrap) qKind = "trap_disarm";
                                    else if (otCo.isDeployedC2) qKind = "c2_disarm";
                                    else if (otCo.isDeployedWedge) qKind = "wedge_remove";
                                    else if (otCo.isDoor) qKind = "lockpick";
                                    else qKind = "toolkit";
                                }

                                // Prefer CalcQualifyDuration() (TSS: includes NoArmorQualifyMultiplier / armor modifiers!)
                                // then fallback to GetQualifyDuration() (Vanilla / SEF / FR / FRTE, including GetQualifyModifier!).
                                UFunction* fnDur = wco.fnCalcQualifyDuration ? wco.fnCalcQualifyDuration : wco.fnGetQualifyDuration;
                                if (fnDur) {
                                    float qd = 0.0f;
                                    if (CallFloatUFunc(static_cast<UObject*>(activeItemPtr), fnDur, qd) &&
                                        qd >= 0.25f && qd <= 45.0f) {
                                        dur = qd;
                                    }
                                }
                            }
                        } else {
                            if (wco.isC2Equip) qKind = "c2_plant";
                            else if (wco.isWedgeEquip) qKind = "wedge_place";
                            else if (wco.isCuffsEquip) qKind = "cuff";
                            else if (isHeal) {
                                qKind = "heal_self";
                                qTargetId = um.id;
                            } else if (wco.isToolkit) qKind = "toolkit";
                        }

                        ls.qualifyActive = true;
                        ls.qualifyEquipPtr = activeItemPtr;
                        ls.qualifyEquipClass = wcls;
                        ls.qualifyEquipNameIdx = activeItemNameIdx;
                        ls.qualifyBeginSec = (curUbt > 0.01f) ? curUbt : g_sess.lastLevelTimeSec;
                        ls.qualifyDurSec = dur;
                        ls.qualifyStartMs = tMs;
                        ls.qualifyKind = qKind;
                        ls.qualifyDoorId = qDoorId;
                        ls.qualifyTargetId = qTargetId;
                        ls.qualifyTx = tx; ls.qualifyTy = ty; ls.qualifyTz = tz;

                        ReplayEvent aev{};
                        aev.tMs = tMs;
                        aev.type = "action_start";
                        aev.actorId = um.id;
                        aev.gadget = qKind;
                        aev.doorId = qDoorId;
                        aev.targetId = qTargetId;
                        aev.weapon = activeWeapon;
                        aev.duration = dur;
                        aev.x = loc.X; aev.y = loc.Y; aev.z = loc.Z;
                        aev.tx = tx; aev.ty = ty; aev.tz = tz;
                        aev.hasEnd = true;
                        ls.qualifyStartEventIdx = g_sess.arch->events.size();
                        g_sess.arch->events.push_back(std::move(aev));
                    }
                    // Always record observed UseBeginTime (even on aborted/idle ticks) so stale timestamps can never re-trigger!
                    if (hasUbtProp && curUbt > 0.01f) {
                        ls.qualifyLastSeenUbt = curUbt;
                    }
                } else if (ls.qualifyActive) {
                    const int32_t elapsedMs = tMs - ls.qualifyStartMs;
                    bool prevInt = false;
                    if (IsValidPtr(ls.qualifyEquipPtr) && IsReadableRange(ls.qualifyEquipPtr, 0x48) && g_fnGetClass) {
                        UClass* pcls = g_fnGetClass(static_cast<const UObject*>(ls.qualifyEquipPtr));
                        const int32_t pNameIdx = ReadInt32(ls.qualifyEquipPtr, 0x20);
                        if (IsValidPtr(pcls) &&
                            SameUe2ObjIdentity(ls.qualifyEquipPtr, pcls, pNameIdx,
                                               ls.qualifyEquipPtr, ls.qualifyEquipClass, ls.qualifyEquipNameIdx)) {
                            const auto& pco = GetClassOffsets(pcls);
                            if (pco.offInterrupted >= 0 && pco.maskInterrupted) {
                                prevInt = ReadBoolProp(ls.qualifyEquipPtr, pco.offInterrupted, pco.maskInterrupted);
                            }
                        }
                    }
                    const bool reachedFullTime = (elapsedMs >= static_cast<int32_t>(ls.qualifyDurSec * 1000.0f * 0.85f));
                    const bool interrupted = prevInt || !reachedFullTime;
                    ReplayEvent aev{};
                    aev.tMs = tMs;
                    aev.type = "action_end";
                    aev.actorId = um.id;
                    aev.gadget = ls.qualifyKind;
                    aev.doorId = ls.qualifyDoorId;
                    aev.targetId = ls.qualifyTargetId;
                    aev.text = interrupted ? "interrupted" : "done";
                    aev.x = loc.X; aev.y = loc.Y; aev.z = loc.Z;
                    aev.tx = ls.qualifyTx; aev.ty = ls.qualifyTy; aev.tz = ls.qualifyTz;
                    aev.hasEnd = true;
                    g_sess.arch->events.push_back(std::move(aev));
                    if (!interrupted) {
                        if (!ls.qualifyDoorId.empty()) {
                            if (ls.qualifyKind == "c2_disarm") {
                                g_sess.lastC2DisarmMsByDoor[ls.qualifyDoorId] = tMs;
                                g_sess.lastC2DisarmActorByDoor[ls.qualifyDoorId] = um.id;
                                g_sess.forceInvRefresh = true;
                            } else if (ls.qualifyKind == "wedge_place") {
                                g_sess.lastWedgePlaceByDoor[ls.qualifyDoorId] = {tMs, um.id};
                            } else if (ls.qualifyKind == "wedge_remove") {
                                g_sess.lastWedgeRemoveByDoor[ls.qualifyDoorId] = {tMs, um.id};
                                g_sess.forceInvRefresh = true;
                            } else if (ls.qualifyKind == "lockpick") {
                                g_sess.lastLockpickByDoor[ls.qualifyDoorId] = {tMs, um.id};
                            } else if (ls.qualifyKind == "c2_plant") {
                                g_sess.lastC2PlantByDoor[ls.qualifyDoorId] = {tMs, um.id};
                            }
                        } else if (ls.qualifyKind == "wedge_remove") {
                            g_sess.forceInvRefresh = true;
                        }
                    }
                    ls.qualifyCompletedUbt = ls.qualifyBeginSec;
                    ls.qualifyActive = false;
                    ls.qualifyEquipPtr = nullptr;
                    ls.qualifyEquipClass = nullptr;
                    ls.qualifyEquipNameIdx = -1;
                    ls.qualifyStartEventIdx = static_cast<size_t>(-1);
                }
                if (!wco.isQualifiedUse) {
                    ls.qualifyLastSeenPtr = nullptr;
                    ls.qualifyLastSeenClass = nullptr;
                    ls.qualifyLastSeenNameIdx = -1;
                    ls.qualifyLastSeenUbt = -1.0f;
                }
            }
        } else {
            if (ls.qualifyActive) {
                ReplayEvent aev{};
                aev.tMs = tMs;
                aev.type = "action_end";
                aev.actorId = um.id;
                aev.gadget = ls.qualifyKind;
                aev.doorId = ls.qualifyDoorId;
                aev.targetId = ls.qualifyTargetId;
                aev.text = "interrupted";
                aev.x = loc.X; aev.y = loc.Y; aev.z = loc.Z;
                aev.tx = ls.qualifyTx; aev.ty = ls.qualifyTy; aev.tz = ls.qualifyTz;
                aev.hasEnd = true;
                g_sess.arch->events.push_back(std::move(aev));
                ls.qualifyActive = false;
                ls.qualifyEquipPtr = nullptr;
                ls.qualifyEquipClass = nullptr;
                ls.qualifyEquipNameIdx = -1;
                ls.qualifyStartEventIdx = static_cast<size_t>(-1);
            }
            ls.qualifyLastSeenPtr = nullptr;
            ls.qualifyLastSeenClass = nullptr;
            ls.qualifyLastSeenNameIdx = -1;
            ls.qualifyLastSeenUbt = -1.0f;
            ls.lastWeaponPtr = nullptr;
            ls.lastWeaponClass = nullptr;
            ls.lastWeaponNameIdx = -1;
            ls.lastNextFireTime = -1.0f;
            ls.lastAmmoRounds = -1;
            ls.throwWindupReleased = false;
            if (ls.throwWindupActive) {
                ls.throwWindupActive = false;
                ReplayEvent tev{};
                tev.tMs = tMs;
                tev.type = "throw_windup_end";
                tev.actorId = um.id;
                tev.gadget = ls.throwWindupGadget;
                tev.x = loc.X; tev.y = loc.Y; tev.z = loc.Z;
                g_sess.arch->events.push_back(std::move(tev));
                ls.throwWindupGadget.clear();
            }
        }

        // State-diff backup events (never misses a death / incap / arrest even in heavily modded SEF/FRTE!)
        if (ls.hasSample) {
            const bool wasAlive = (ls.flags & 1u) != 0;
            const bool wasArr = (ls.flags & 4u) != 0;
            const bool wasIncap = (ls.flags & 8u) != 0;
            if (wasAlive && isDead) {
                ReplayEvent ev{};
                ev.tMs = tMs; ev.type = "death"; ev.targetId = um.id;
                ev.x = loc.X; ev.y = loc.Y; ev.z = loc.Z;
                g_sess.arch->events.push_back(std::move(ev));
            } else if (!wasIncap && isIncap) {
                ReplayEvent ev{};
                ev.tMs = tMs; ev.type = "incap"; ev.targetId = um.id;
                ev.x = loc.X; ev.y = loc.Y; ev.z = loc.Z;
                g_sess.arch->events.push_back(std::move(ev));
            }
            if (!wasArr && arrested) {
                ReplayEvent ev{};
                ev.tMs = tMs; ev.type = "arrest"; ev.targetId = um.id;
                if (co.offArrestedBy >= 0) {
                    AActor* arrester = static_cast<AActor*>(ReadPtr(a, co.offArrestedBy));
                    ev.actorId = LookupActorUnitId(arrester);
                }
                ev.x = loc.X; ev.y = loc.Y; ev.z = loc.Z;
                g_sess.arch->events.push_back(std::move(ev));
            }
            if (g_sess.arch->isCoop && !um.noReport &&
                (co.isSwatEnemy || co.isSwatHostage ||
                 ((co.isSwatOfficer || co.isSwatPlayer) && (isDead || isIncap)))) {
                const bool wasRep = (ls.flags & 512u) != 0;
                if (wasRep && !reported) {
                    g_sess.reportedUnits.erase(um.id);
                } else if (!wasRep && reported) {
                    const char* stTag = isDead ? "dead" : (isIncap ? "incap" : (arrested ? "arrested" : "status"));
                    EmitTocReportOnce(um.id, "", stTag, loc.X, loc.Y, loc.Z, tMs);
                }
            }
            // Suspect / Hostage surrender & Suspect stand-up counter-attack (revolt / fake surrender / weapon rearm)
            // Exclude FRTE2 friendly NPCs (SwatPolice / SwatLabGuard / SwatLabMember) extending SwatEnemy!
            const bool isHostileSuspect = (co.isSwatEnemy && !co.isFriendlyEnemyNpc);
            if (isHostileSuspect || co.isSwatHostage) {
                const bool wasCompliant = (ls.flags & 32u) != 0;
                if (compliant && !isDead && !isIncap && !arrested) {
                    ls.lastCompliantMs = tMs;
                    if (!wasCompliant) {
                        ls.compliantSinceMs = tMs;
                        if ((tMs - ls.lastSurrenderEvMs) >= 800) {
                            ls.lastSurrenderEvMs = tMs;
                            ReplayEvent sev{};
                            sev.tMs = tMs;
                            sev.type = "surrender";
                            sev.actorId = um.id;
                            sev.gadget = isHostileSuspect ? "suspect" : "hostage";
                            sev.x = loc.X; sev.y = loc.Y; sev.z = loc.Z;
                            g_sess.arch->events.push_back(std::move(sev));
                        }
                    }
                } else if (isHostileSuspect && wasCompliant && !compliant &&
                           !isDead && !isIncap && !arrested && !beingArr) {
                    // Genuine stand-up revolt (DecideToStayCompliant -> PickUpWeaponModel OR AmbushCompliant -> BackupWeapon)!
                    // Excluded when arrested/beingArrested because cuffing clears bIsCompliant=false on the arrest tick.
                    if ((tMs - ls.compliantSinceMs) >= 350 && (tMs - ls.lastRevoltMs) >= 1200) {
                        ReplayEvent rev{};
                        rev.tMs = tMs;
                        rev.type = "revolt";
                        rev.actorId = um.id;
                        rev.gadget = (!activeWeapon.empty() && _stricmp(activeWeapon.c_str(), "IAmCuffed") != 0)
                            ? "ambush" : "revolt";
                        if (rev.gadget == "ambush") rev.weapon = activeWeapon;
                        rev.x = loc.X; rev.y = loc.Y; rev.z = loc.Z;
                        ls.lastRevoltMs = tMs;
                        ls.lastRevoltEventIdx = g_sess.arch->events.size();
                        g_sess.arch->events.push_back(std::move(rev));
                    }
                }
                if (isHostileSuspect && !isDead && !isIncap && !arrested) {
                    const bool hasRealWep = (!activeWeapon.empty() && _stricmp(activeWeapon.c_str(), "IAmCuffed") != 0);
                    const bool prevRealWep = (!ls.weapon.empty() && _stricmp(ls.weapon.c_str(), "IAmCuffed") != 0);
                    if (!prevRealWep) ls.hadEmptyWeaponBefore = true;
                    if (!prevRealWep && hasRealWep) {
                        ls.weaponGainedMs = tMs;
                        // Enrich recent revolt event when suspect pulls concealed backup weapon (e.g. Python) or picks up floor gun
                        if (ls.lastRevoltEventIdx < g_sess.arch->events.size() && (tMs - ls.lastRevoltMs) <= 5000) {
                            auto& rev = g_sess.arch->events[ls.lastRevoltEventIdx];
                            if (rev.type == "revolt" && rev.actorId == um.id) {
                                if (rev.weapon.empty()) rev.weapon = activeWeapon;
                                if (rev.gadget == "revolt") rev.gadget = "ambush";
                            }
                        }
                    } else if (hasRealWep && !compliant) {
                        ls.hadEmptyWeaponBefore = false;
                    }
                }
            }
        }

        // Delta compression check + periodic keyframe
        bool emit = !ls.hasSample;
        bool isKey = !ls.hasSample;
        const bool invChanged = (!invStr.empty() && invStr != ls.lastEmittedInv);
        if (!emit) {
            const float dPos = std::hypot(loc.X - ls.x, loc.Y - ls.y) + std::fabs(loc.Z - ls.z);
            float dYaw = std::fabs(yawDeg - ls.yawDeg);
            if (dYaw > 180.0f) dYaw = 360.0f - dYaw;
            const bool keyDue = (tMs - ls.lastKeyMs) >= static_cast<int32_t>(g_cfg.keyframeIntervalSec * 1000.0f);
            if (dPos >= g_cfg.deltaPosUU || dYaw >= g_cfg.deltaYawDeg ||
                hp != ls.hp || flags != ls.flags || stunMask != ls.stunMask ||
                activeWeapon != ls.weapon || activeAmmo != ls.ammo || invChanged || keyDue) {
                emit = true;
                if (keyDue) { ls.lastKeyMs = tMs; isKey = true; }
            }
        } else {
            ls.lastKeyMs = tMs;
        }

        int32_t emittedFrameIdx = -1;
        if (emit) {
            FrameUnitSample s{};
            s.id = um.id;
            s.x = loc.X; s.y = loc.Y; s.z = loc.Z;
            s.yawDeg = yawDeg;
            s.hp = hp;
            s.flags = flags;
            s.stunMask = stunMask;
            s.weapon = activeWeapon;
            s.ammo = activeAmmo;
            if (!invStr.empty() && (invChanged || isKey)) {
                s.inv = invStr;
                ls.lastEmittedInv = invStr;
            }
            emittedFrameIdx = static_cast<int32_t>(frame.units.size());
            frame.units.push_back(std::move(s));

            ls.x = loc.X; ls.y = loc.Y; ls.z = loc.Z;
            ls.yawDeg = yawDeg;
            ls.hp = hp;
            ls.flags = flags;
            ls.stunMask = stunMask;
            ls.weapon = activeWeapon;
            ls.ammo = activeAmmo;
            ls.inv = invStr;
            ls.lastSampleMs = tMs;
            ls.hasSample = true;
        }
        // Queue living units with unresolved stung (bit 8 / refreshed), gas (bit 2), or pepper spray (bit 4)
        // for post-loop pure-memory disambiguation AFTER all shooters' shots, batons, and clouds for this tick are recorded!
        if (canBeStunned) {
            const bool freshStunWindow = ((tMs - ls.stunStartMs) <= 650);
            const bool needStungFix =
                anyStungNow && !stungGoalIsMeleeFlag && !isStungRestart &&
                (deferredStungRefresh ||
                 (playerStingWeaponEnum < 0 &&
                  ((!stungGoalHasGrenade && ls.activeStingKind == 0u && freshStunWindow) || stungRefreshed)));
            const bool needGasFix = anyGasNow && !ls.activeGasIsPepperBall && !isGasRestart;
            if (needStungFix || needGasFix || needPepperPostFix) {
                postStunFixes.push_back({
                    um.id, emittedFrameIdx, loc, yawDeg, hp, flags, activeWeapon, activeAmmo, invStr,
                    needStungFix, needGasFix, needPepperPostFix,
                    stungGoalChecked, stungGoalHasGrenade, stungRefreshed, deferredStungRefresh, gasRefreshed,
                    co.isSwatEnemy, co.isSwatHostage, (co.isSwatOfficer || co.isSwatPlayer),
                    (co.isSwatOfficer || (co.isSwatPlayer && IsSwatUnitById(um.id)))
                });
            }
        }
    }

    // Post-loop pure-memory non-lethal disambiguation (Beanbag 256 / Triple Baton & GL Direct Hit 512 / Pepper-Ball 1024):
    // Runs AFTER all units' shots, projectiles, and pepper_clouds for tick tMs exist (fixes Level.Actors iteration order
    // AND UE2 UScript->UScript CallFunction bypass of ProcessEvent on ReactToLessLeathalShotgun / ReactToGLTripleBaton / ReactToCSGas!).
    if (!postStunFixes.empty() && g_sess.arch) {
        auto distPtToSeg3D = [](float px, float py, float pz,
                                float ax, float ay, float az,
                                float bx, float by, float bz) -> float {
            const float vx = bx - ax, vy = by - ay, vz = bz - az;
            const float len2 = vx * vx + vy * vy + vz * vz;
            float t = 0.0f;
            if (len2 > 1e-4f) {
                t = ((px - ax) * vx + (py - ay) * vy + (pz - az) * vz) / len2;
                if (t < 0.0f) t = 0.0f;
                else if (t > 1.0f) t = 1.0f;
            }
            const float cx = ax + t * vx - px;
            const float cy = ay + t * vy - py;
            const float cz = az + t * vz - pz;
            return std::sqrt(cx * cx + cy * cy + cz * cz);
        };
        auto distPawnToSeg3D = [&](const FVector& pLoc, float ax, float ay, float az, float bx, float by, float bz) -> float {
            const float d0 = distPtToSeg3D(pLoc.X, pLoc.Y, pLoc.Z, ax, ay, az, bx, by, bz);
            const float d1 = distPtToSeg3D(pLoc.X, pLoc.Y, pLoc.Z + 28.0f, ax, ay, az, bx, by, bz);
            return std::min(d0, d1);
        };
        auto applyUpgradedStunMask = [&](const PostStunFixItem& it, UnitLastSample& uls, uint32_t newMask) {
            if (newMask == uls.stunMask) return;
            uls.stunMask = newMask;
            if (it.frameIdx >= 0 && static_cast<size_t>(it.frameIdx) < frame.units.size()) {
                frame.units[static_cast<size_t>(it.frameIdx)].stunMask = newMask;
            } else {
                FrameUnitSample s{};
                s.id = it.unitId;
                s.x = it.loc.X; s.y = it.loc.Y; s.z = it.loc.Z;
                s.yawDeg = it.yawDeg;
                s.hp = it.hp;
                s.flags = it.flags;
                s.stunMask = newMask;
                s.weapon = it.activeWeapon;
                s.ammo = it.activeAmmo;
                frame.units.push_back(std::move(s));
                uls.x = it.loc.X; uls.y = it.loc.Y; uls.z = it.loc.Z;
                uls.yawDeg = it.yawDeg; uls.hp = it.hp; uls.flags = it.flags;
                uls.weapon = it.activeWeapon; uls.ammo = it.activeAmmo;
                uls.lastSampleMs = tMs; uls.hasSample = true;
            }
        };
        auto emitPostNlHit = [&](const char* kind, const std::string& atkId, const std::string& tgtId,
                                 const std::string& wepName, float ax, float ay, float az, bool hasALoc,
                                 const FVector& vloc, int32_t& lastEvMs, int32_t minGapMs) {
            if (lastEvMs > 0 && (tMs - lastEvMs) < minGapMs) return;
            lastEvMs = tMs;
            ReplayEvent nev{};
            nev.tMs = tMs;
            nev.type = "nonlethal_hit";
            nev.gadget = kind;
            nev.actorId = atkId;
            nev.targetId = tgtId;
            nev.weapon = wepName;
            if (hasALoc && std::isfinite(ax) && std::isfinite(ay)) {
                nev.x = ax; nev.y = ay; nev.z = std::isfinite(az) ? az : vloc.Z;
                nev.tx = vloc.X; nev.ty = vloc.Y; nev.tz = vloc.Z;
                nev.hasEnd = true;
            } else {
                nev.x = vloc.X; nev.y = vloc.Y; nev.z = vloc.Z;
            }
            g_sess.arch->events.push_back(std::move(nev));
        };

        for (const auto& it : postStunFixes) {
            auto uIt = g_sess.unitLast.find(it.unitId);
            if (uIt == g_sess.unitLast.end()) continue;
            UnitLastSample& uls = uIt->second;

            // A) Stung disambiguation: Beanbag (1 -> bit 256) vs Triple Baton / GL Direct Hit (2 -> bit 512) vs Melee (4 -> bit 64) vs Stinger (0 -> bit 8)
            if (it.checkStung) {
                uint8_t bestKind = 0; // 1=beanbag, 2=baton/gl_direct
                float bestDist = 98.0f;
                int32_t bestAge = 999999;
                std::string bestActor, bestWeapon;
                float bestAx = 0.0f, bestAy = 0.0f, bestAz = 0.0f;
                bool bestHasALoc = false;

                // Helper: minimum 3D distance from victim pawn to a multi-pellet / penetrating non-lethal shot
                // (checks primary segment, EVERY raw FarMoveActor pellet/hop impact ray, AND tight collinear continuation!)
                auto distToNlShot = [&](const ActiveSession::RecentNonLethalShot& sh) -> float {
                    float d = 999999.0f;
                    if (sh.hasEnd) {
                        d = std::min(d, distPawnToSeg3D(it.loc, sh.ox, sh.oy, sh.oz, sh.ex, sh.ey, sh.ez));
                    }
                    for (const auto& ip : sh.impactPts) {
                        d = std::min(d, distPawnToSeg3D(it.loc, sh.ox, sh.oy, sh.oz, ip.X, ip.Y, ip.Z));
                    }
                    // Collinear penetration continuation along muzzle aim ray (catches beanbag/less-lethal rounds
                    // penetrating through a front Pawn, glass, railing, or thin obstacle to strike a target behind!)
                    const float dirLen2 = sh.dirX * sh.dirX + sh.dirY * sh.dirY + sh.dirZ * sh.dirZ;
                    if (dirLen2 > 0.5f) {
                        const float vx = it.loc.X - sh.ox;
                        const float vy = it.loc.Y - sh.oy;
                        const float vz = (it.loc.Z + 22.0f) - sh.oz;
                        const float proj = vx * sh.dirX + vy * sh.dirY + vz * sh.dirZ;
                        if (proj > 8.0f && proj <= sh.maxRange + 60.0f) {
                            const float rx = vx - sh.dirX * proj;
                            const float ry = vy - sh.dirY * proj;
                            const float rz = vz - sh.dirZ * proj;
                            const float perp = std::sqrt(rx * rx + ry * ry + rz * rz);
                            if (perp <= 68.0f) {
                                d = std::min(d, perp + 6.0f);
                            }
                        }
                    }
                    return d;
                };

                // 1. Check recent Beanbag/Less-Lethal & Baton GL shots (multi-pellet + penetration + continuation)
                const int32_t maxShotAge = it.stungGoalHasGrenade ? 450 : 950;
                for (auto rit = g_sess.recentNlShots.rbegin(); rit != g_sess.recentNlShots.rend(); ++rit) {
                    const int32_t age = std::abs(tMs - rit->tMs);
                    if (tMs - rit->tMs > maxShotAge) break;
                    if (age > maxShotAge) continue;
                    if (rit->shooterId == it.unitId) continue;
                    if (!rit->hasEnd && rit->impactPts.empty()) continue;
                    const float d = distToNlShot(*rit);
                    if (d < bestDist || (std::fabs(d - bestDist) < 12.0f && age < bestAge)) {
                        bestDist = d;
                        bestAge = age;
                        bestKind = rit->kind;
                        bestActor = rit->shooterId;
                        bestWeapon = rit->weapon;
                        bestAx = rit->ox; bestAy = rit->oy; bestAz = rit->oz;
                        bestHasALoc = true;
                    }
                }

                // 2. Check live/recent TripleBaton projectiles (parent + bounce-split children!) & un-detonated GL direct hits
                for (const auto& pr : g_sess.arch->projectiles) {
                    const bool isBaton = (pr.kind == "baton");
                    const bool isLiveGlNade = (!isBaton && pr.kind != "lightstick" &&
                                               (pr.detonateMs < 0 || pr.detonateMs > tMs) &&
                                               (!it.stungGoalHasGrenade));
                    if (!isBaton && !isLiveGlNade) continue;
                    if (tMs - pr.startMs > 4500) continue;
                    if (isBaton && pr.detonateMs >= 0 && (tMs - pr.detonateMs) > 1200) continue;
                    if (pr.path.empty()) continue;
                    const float maxRad = isBaton ? 145.0f : 95.0f;
                    float minD = maxRad;
                    int32_t matchAge = 999999;
                    for (size_t pi = 0; pi < pr.path.size(); ++pi) {
                        const auto& p1 = pr.path[pi];
                        const int32_t age = std::abs(tMs - p1.tMs);
                        if (age > 950) continue;
                        float d = 999999.0f;
                        if (pi > 0) {
                            const auto& p0 = pr.path[pi - 1];
                            d = distPawnToSeg3D(it.loc, p0.x, p0.y, p0.z, p1.x, p1.y, p1.z);
                        } else {
                            d = std::sqrt((p1.x - it.loc.X) * (p1.x - it.loc.X) +
                                          (p1.y - it.loc.Y) * (p1.y - it.loc.Y) +
                                          (p1.z - it.loc.Z) * (p1.z - it.loc.Z));
                        }
                        if (d < minD) { minD = d; matchAge = age; }
                    }
                    if (minD < maxRad && (minD < bestDist || (bestKind == 0))) {
                        bestDist = minD;
                        bestAge = matchAge;
                        bestKind = 2u;
                        bestActor = pr.throwerId;
                        bestWeapon = isBaton ? "Triple-Baton Round" : "GL Direct Hit";
                        bestAx = pr.path.front().x; bestAy = pr.path.front().y; bestAz = pr.path.front().z;
                        bestHasALoc = true;
                    }
                }

                // 2.5 Same-tick melee upgrade (catches attacker visited AFTER victim in Level.Actors!)
                bool upgradedToMelee = false;
                if (bestKind == 0 && !it.deferredStungRefresh && !it.stungGoalHasGrenade) {
                    const RecentMeleeSwing* mHit = nullptr;
                    float bestMeleeD = 230.0f;
                    for (auto mrit = g_sess.recentMelees.rbegin(); mrit != g_sess.recentMelees.rend(); ++mrit) {
                        const int32_t age = tMs - mrit->tMs;
                        if (age < -50) continue;
                        if (age > 950) break;
                        if (mrit->attackerId == it.unitId || mrit->isMeleeTaser) continue;
                        const float d3 = std::sqrt(
                            (it.loc.X - mrit->x) * (it.loc.X - mrit->x) +
                            (it.loc.Y - mrit->y) * (it.loc.Y - mrit->y) +
                            (it.loc.Z - mrit->z) * (it.loc.Z - mrit->z));
                        if (d3 <= bestMeleeD) { bestMeleeD = d3; mHit = &(*mrit); }
                    }
                    if (mHit != nullptr) {
                        upgradedToMelee = true;
                        uls.activeStingKind = 4u;
                        uls.lastImpactStingKind = 4u;
                        uls.stungIsMelee = true;
                        const uint32_t newMask = (uls.stunMask & ~(8u | 64u | 256u | 512u)) | 64u;
                        applyUpgradedStunMask(it, uls, newMask);
                        ReplayEvent mev{};
                        mev.tMs = tMs;
                        mev.type = "melee_hit";
                        mev.gadget = "melee";
                        mev.actorId = mHit->attackerId;
                        mev.targetId = it.unitId;
                        mev.weapon = mHit->weapon;
                        mev.x = mHit->x; mev.y = mHit->y; mev.z = mHit->z;
                        mev.tx = it.loc.X; mev.ty = it.loc.Y; mev.tz = it.loc.Z;
                        mev.hasEnd = true;
                        g_sess.arch->events.push_back(std::move(mev));
                        if (g_sess.arch->isCoop && IsSwatUnitById(mHit->attackerId) && mHit->attackerId != it.unitId) {
                            std::string meleeRoe;
                            if (it.isHostage) meleeRoe = "hj";
                            else if (it.isSwatVictim) meleeRoe = "oj";
                            if (!meleeRoe.empty()) {
                                EmitRoeViolation(mHit->attackerId, it.unitId, meleeRoe, mHit->weapon, true,
                                                 mHit->x, mHit->y, mHit->z, it.loc.X, it.loc.Y, it.loc.Z, true, tMs);
                            }
                        }
                    }
                }

                // 3. Authoritative non-grenade fallback (StungGoal.StingGrenade == None OR zero recent stinger/frag/RPG blast
                //    with a freshly fired beanbag/baton shot aiming toward this newly-dazed target!)
                if (!upgradedToMelee && bestKind == 0 && !it.stungGoalHasGrenade) {
                    bool recentStingNade = false;
                    for (auto rit = g_sess.arch->events.rbegin(); rit != g_sess.arch->events.rend(); ++rit) {
                        if (tMs - rit->tMs > 1400) break;
                        if (rit->type == "grenade_detonate" &&
                            (rit->gadget == "sting" || rit->gadget == "frag" || rit->gadget == "rpg" || rit->gadget == "suicide_vest")) {
                            const float d2 = std::hypot(rit->x - it.loc.X, rit->y - it.loc.Y);
                            if (d2 <= (rit->radius > 10.0f ? rit->radius : 420.0f) + 80.0f) {
                                recentStingNade = true;
                                break;
                            }
                        }
                    }
                    if (!recentStingNade) {
                        if (it.stungGoalChecked) {
                            // ReactToStingGrenade NEVER passes Grenade == None -> StingGrenade == None guarantees non-grenade daze!
                            for (const auto& pr : g_sess.arch->projectiles) {
                                if (pr.kind == "baton" && (tMs - pr.startMs) <= 3500 &&
                                    (pr.detonateMs < 0 || (tMs - pr.detonateMs) <= 900)) {
                                    bestKind = 2u;
                                    bestActor = pr.throwerId;
                                    bestWeapon = "Triple-Baton Round";
                                    break;
                                }
                            }
                            if (bestKind == 0) {
                                for (auto rit = g_sess.recentNlShots.rbegin(); rit != g_sess.recentNlShots.rend(); ++rit) {
                                    if (tMs - rit->tMs > 1200) break;
                                    if (rit->shooterId != it.unitId) {
                                        bestKind = rit->kind;
                                        bestActor = rit->shooterId;
                                        bestWeapon = rit->weapon;
                                        bestAx = rit->ox; bestAy = rit->oy; bestAz = rit->oz;
                                        bestHasALoc = true;
                                        break;
                                    }
                                }
                            }
                            if (bestKind == 0) {
                                bestKind = (uls.activeStingKind == 2u) ? 2u : 1u;
                                bestActor = uls.lastStingActor;
                                bestWeapon = !uls.lastStingWeapon.empty() ? uls.lastStingWeapon
                                    : (bestKind == 2u ? "Triple Baton" : "Less Lethal Shotgun");
                            }
                        } else {
                            // Safety net when StungGoal wasn't read: match a fresh beanbag/baton shot in the forward aim cone!
                            for (auto rit = g_sess.recentNlShots.rbegin(); rit != g_sess.recentNlShots.rend(); ++rit) {
                                if (tMs - rit->tMs > 500) break;
                                if (rit->shooterId == it.unitId) continue;
                                const float vx = it.loc.X - rit->ox;
                                const float vy = it.loc.Y - rit->oy;
                                const float vz = (it.loc.Z + 22.0f) - rit->oz;
                                const float vl = std::sqrt(vx * vx + vy * vy + vz * vz);
                                if (vl > 4.0f && vl <= rit->maxRange + 80.0f) {
                                    const float dot = (vx * rit->dirX + vy * rit->dirY + vz * rit->dirZ) / vl;
                                    if (dot >= 0.85f) {
                                        bestKind = rit->kind;
                                        bestActor = rit->shooterId;
                                        bestWeapon = rit->weapon;
                                        bestAx = rit->ox; bestAy = rit->oy; bestAz = rit->oz;
                                        bestHasALoc = true;
                                        break;
                                    }
                                }
                            }
                        }
                    }
                }

                // Fallback for deferred follow-up refresh when unit already had activeStingKind 1 or 2
                if (!upgradedToMelee && bestKind == 0 && it.deferredStungRefresh &&
                    (uls.activeStingKind == 1u || uls.activeStingKind == 2u)) {
                    bestKind = uls.activeStingKind;
                    bestActor = uls.lastStingActor;
                    bestWeapon = uls.lastStingWeapon;
                }

                if (!upgradedToMelee && (bestKind == 1u || bestKind == 2u)) {
                    uls.activeStingKind = bestKind;
                    uls.lastImpactStingKind = bestKind;
                    uls.stungIsMelee = false;
                    if (!bestActor.empty()) uls.lastStingActor = bestActor;
                    if (!bestWeapon.empty()) uls.lastStingWeapon = bestWeapon;
                    const uint32_t bit = (bestKind == 1u) ? 256u : 512u;
                    const uint32_t newMask = (uls.stunMask & ~(8u | 64u | 256u | 512u)) | bit;
                    applyUpgradedStunMask(it, uls, newMask);
                    emitPostNlHit(bestKind == 1u ? "beanbag" : "baton",
                                  !bestActor.empty() ? bestActor : uls.lastStingActor,
                                  it.unitId,
                                  !bestWeapon.empty() ? bestWeapon : (!uls.lastStingWeapon.empty() ? uls.lastStingWeapon : (bestKind == 1u ? "Less Lethal Shotgun" : "Triple Baton")),
                                  bestAx, bestAy, bestAz, bestHasALoc, it.loc,
                                  bestKind == 1u ? uls.lastNlEventBeanbagMs : uls.lastNlEventBatonMs, 450);
                }
            }

            // B) Pepper-Ball (bit 1024) vs CS Gas Grenade (bit 2) pure-memory correlation via live pepper_cloud / pepper_ball!
            if (it.checkGas && (uls.stunMask & 2u) != 0 && !uls.activeGasIsPepperBall) {
                bool coveredByCsGas = false;
                bool coveredByPepperBall = false;
                std::string pbActor;
                float pbAx = 0.0f, pbAy = 0.0f, pbAz = 0.0f;
                bool pbHasALoc = false;

                for (auto rit = g_sess.arch->events.rbegin(); rit != g_sess.arch->events.rend(); ++rit) {
                    if (tMs - rit->tMs > 18000) break;
                    if (rit->type == "grenade_detonate" && rit->gadget == "gas") {
                        const int32_t durMs = static_cast<int32_t>((rit->duration > 1.0f ? rit->duration : 15.0f) * 1000.0f) + 1200;
                        if (tMs - rit->tMs <= durMs) {
                            const float r = (rit->radius > 10.0f ? rit->radius : 300.0f) + 50.0f;
                            if (std::fabs(rit->z - it.loc.Z) <= 130.0f &&
                                std::hypot(rit->x - it.loc.X, rit->y - it.loc.Y) <= r) {
                                coveredByCsGas = true;
                            }
                        }
                    } else if (!coveredByPepperBall && rit->type == "pepper_cloud") {
                        const int32_t durMs = static_cast<int32_t>((rit->duration > 0.3f ? rit->duration : 2.0f) * 1000.0f) + 1200;
                        if (tMs - rit->tMs <= durMs) {
                            const float r = (rit->radius > 10.0f ? rit->radius : 50.0f) + 60.0f;
                            if (std::fabs(rit->z - it.loc.Z) <= 105.0f &&
                                std::hypot(rit->x - it.loc.X, rit->y - it.loc.Y) <= r) {
                                coveredByPepperBall = true;
                                pbActor = rit->actorId;
                            }
                        }
                    } else if (!coveredByPepperBall && rit->type == "pepper_ball" && rit->hasEnd && (tMs - rit->tMs) <= 1800) {
                        const float r = (rit->radius > 10.0f ? rit->radius : 50.0f) + 60.0f;
                        const bool hitEnd = (std::fabs(rit->tz - it.loc.Z) <= 105.0f &&
                                             std::hypot(rit->tx - it.loc.X, rit->ty - it.loc.Y) <= r);
                        const bool hitSeg = (!hitEnd && (tMs - rit->tMs) <= 1200 &&
                                             distPawnToSeg3D(it.loc, rit->x, rit->y, rit->z + 48.0f, rit->tx, rit->ty, rit->tz) <= 78.0f);
                        if (hitEnd || hitSeg) {
                            coveredByPepperBall = true;
                            pbActor = rit->actorId;
                            pbAx = rit->x; pbAy = rit->y; pbAz = rit->z;
                            pbHasALoc = true;
                        }
                    }
                }
                if (coveredByPepperBall && !coveredByCsGas) {
                    uls.activeGasIsPepperBall = true;
                    uls.lastImpactGasIsPepperBall = true;
                    const uint32_t newMask = (uls.stunMask & ~2u) | 1024u;
                    applyUpgradedStunMask(it, uls, newMask);
                    emitPostNlHit("pepper_ball", pbActor, it.unitId, "Pepper-ball",
                                  pbAx, pbAy, pbAz, pbHasALoc, it.loc, uls.lastNlEventPballMs, 1400);
                }
            }

            // C) Pepper Spray (bit 4) pure-memory actor fill-in when ProcessEvent(ReactToBeingPepperSprayed) was bypassed
            if (it.checkPepper && (uls.stunMask & 4u) != 0) {
                std::string spActor;
                std::string spWep = "Pepper Spray";
                float spAx = 0.0f, spAy = 0.0f, spAz = 0.0f;
                bool spHasALoc = false;
                float bestSpD = 999999.0f;
                for (auto rit = g_sess.arch->events.rbegin(); rit != g_sess.arch->events.rend(); ++rit) {
                    if (tMs - rit->tMs > 1100) break;
                    if (rit->type == "pepper_spray" && rit->actorId != it.unitId) {
                        const float maxR = (rit->radius > 10.0f ? rit->radius : 300.0f) + 65.0f;
                        const float d2 = std::hypot(rit->x - it.loc.X, rit->y - it.loc.Y);
                        if (std::fabs(rit->z - it.loc.Z) <= 115.0f && d2 <= maxR && d2 < bestSpD) {
                            bestSpD = d2;
                            spActor = rit->actorId;
                            if (!rit->weapon.empty()) spWep = rit->weapon;
                            spAx = rit->x; spAy = rit->y; spAz = rit->z;
                            spHasALoc = true;
                        }
                    }
                }
                emitPostNlHit("pepper_spray", spActor, it.unitId, spWep,
                              spAx, spAy, spAz, spHasALoc, it.loc, uls.lastNlEventPsprayMs, 1400);
            }
        }
    }

    // Post-loop equipment transfer (give/receive) & door wedge reclaim resolution (all SWAT units updated!)
    ProcessEquipmentTransfersAndReclaims(tMs);

    // Post-loop live Smash & Grab Briefcase tracking (all carrier pointers are now guaranteed registered!)
    if (IsValidPtr(foundBriefcaseActor) && foundBriefcaseCo) {
        const auto& bco = *foundBriefcaseCo;
        AActor* holderActor = (bco.offItemHolder >= 0) ? static_cast<AActor*>(ReadPtr(foundBriefcaseActor, bco.offItemHolder)) : nullptr;
        std::string curHolderId = IsValidPtr(holderActor) ? LookupActorUnitId(holderActor) : std::string{};
        FVector bLoc = ReadVec(foundBriefcaseActor, bco.offLoc);
        if (IsValidPtr(holderActor) && g_fnGetClass) {
            UClass* hcls = g_fnGetClass(reinterpret_cast<const UObject*>(holderActor));
            if (IsValidPtr(hcls)) {
                const FVector hl = ReadVec(holderActor, GetClassOffsets(hcls).offLoc);
                if (std::isfinite(hl.X) && std::isfinite(hl.Y) && std::isfinite(hl.Z)) bLoc = hl;
            }
        }
        if (std::isfinite(bLoc.X) && std::isfinite(bLoc.Y) && std::isfinite(bLoc.Z)) {
            if (!g_sess.briefcaseKnown) {
                g_sess.briefcaseKnown = true;
                g_sess.briefcasePtr = foundBriefcaseActor;
                g_sess.briefcaseX = bLoc.X; g_sess.briefcaseY = bLoc.Y; g_sess.briefcaseZ = bLoc.Z;
                g_sess.briefcaseHolderId = curHolderId;
                PoiSnapshot p{};
                p.kind = "briefcase";
                p.label = GetObjNameUtf8(reinterpret_cast<const UObject*>(foundBriefcaseActor));
                p.x = bLoc.X; p.y = bLoc.Y; p.z = bLoc.Z;
                g_sess.arch->pois.push_back(std::move(p));
                if (!curHolderId.empty()) {
                    ReplayEvent bev{};
                    bev.tMs = tMs; bev.type = "briefcase_pickup"; bev.actorId = curHolderId;
                    bev.x = bLoc.X; bev.y = bLoc.Y; bev.z = bLoc.Z;
                    g_sess.arch->events.push_back(std::move(bev));
                }
            } else {
                const std::string prevHolderId = g_sess.briefcaseHolderId;
                if (curHolderId != prevHolderId) {
                    // Clear stale bit 4096 on the previous carrier on the exact drop/handoff tick
                    // (including stationary droppers omitted from delta frame.units!).
                    if (!prevHolderId.empty()) {
                        bool patchedDropper = false;
                        for (auto& fu : frame.units) {
                            if (fu.id == prevHolderId) {
                                fu.flags &= ~4096u;
                                patchedDropper = true;
                                break;
                            }
                        }
                        auto puit = g_sess.unitLast.find(prevHolderId);
                        if (puit != g_sess.unitLast.end()) {
                            const uint32_t clearedFlags = (puit->second.flags & ~4096u);
                            if (!patchedDropper && puit->second.hasSample && (puit->second.flags & 4096u) != 0) {
                                FrameUnitSample ds{};
                                ds.id = prevHolderId;
                                ds.x = puit->second.x; ds.y = puit->second.y; ds.z = puit->second.z;
                                ds.yawDeg = puit->second.yawDeg;
                                ds.hp = puit->second.hp;
                                ds.flags = clearedFlags;
                                ds.stunMask = puit->second.stunMask;
                                ds.weapon = puit->second.weapon;
                                ds.ammo = puit->second.ammo;
                                frame.units.push_back(std::move(ds));
                                puit->second.lastSampleMs = tMs;
                            }
                            puit->second.flags = clearedFlags;
                        }
                        ReplayEvent dev{};
                        dev.tMs = tMs; dev.type = "briefcase_drop"; dev.actorId = prevHolderId;
                        dev.x = bLoc.X; dev.y = bLoc.Y; dev.z = bLoc.Z;
                        g_sess.arch->events.push_back(std::move(dev));
                    }
                    if (!curHolderId.empty()) {
                        ReplayEvent pev{};
                        pev.tMs = tMs; pev.type = "briefcase_pickup"; pev.actorId = curHolderId;
                        pev.x = bLoc.X; pev.y = bLoc.Y; pev.z = bLoc.Z;
                        g_sess.arch->events.push_back(std::move(pev));
                    }
                    g_sess.briefcaseHolderId = curHolderId;
                    g_sess.briefcaseX = bLoc.X; g_sess.briefcaseY = bLoc.Y; g_sess.briefcaseZ = bLoc.Z;
                } else if (curHolderId.empty()) {
                    const float moved = std::hypot(bLoc.X - g_sess.briefcaseX, bLoc.Y - g_sess.briefcaseY) +
                                        std::fabs(bLoc.Z - g_sess.briefcaseZ);
                    if (moved >= 18.0f) {
                        ReplayEvent bev{};
                        bev.tMs = tMs; bev.type = "briefcase_move";
                        bev.x = bLoc.X; bev.y = bLoc.Y; bev.z = bLoc.Z;
                        g_sess.arch->events.push_back(std::move(bev));
                        g_sess.briefcaseX = bLoc.X; g_sess.briefcaseY = bLoc.Y; g_sess.briefcaseZ = bLoc.Z;
                    }
                } else {
                    g_sess.briefcaseX = bLoc.X; g_sess.briefcaseY = bLoc.Y; g_sess.briefcaseZ = bLoc.Z;
                }
            }
            // Ensure carrier unit in this frame definitely carries bit 4096 even if briefcase appeared after pawn in Actors[]
            if (!curHolderId.empty()) {
                for (auto& fu : frame.units) {
                    if (fu.id == curHolderId) { fu.flags |= 4096u; break; }
                }
            }
        }
    }

    if (doInitialSnap) {
        // Engine-authoritative Scripting.Script graph analysis (verified directly on all 77 FRTE maps & with FRTE author):
        // - Base SWAT4 Scripting has no direct "enter zone -> kill/explode" action; Claymores & Nuke laser traps work by
        //   attaching a BoobyTrap to a hidden out-of-bounds dummy SwatDoor (e.g. Door_Claymore_A..D, NukeDoor) and running
        //   Script -> ActionMoveDoor(DoorLabel) when triggered!
        // - TriggerVolumes linked ONLY to ActionSetObjectiveVisibility / ActionStartConversation (like SP-City_Hall's
        //   TriggerVolume0 revealing Disable_Laser, or SP-Hotel's BombTV/RadioTV/SurveillanceTV/HeadForTheChopper) are
        //   NOT hazard zones and MUST NOT be shown as infrared/claymore zones!
        // - Non-TriggerVolume armed scripts calling ActionMoveDoor on a trapped dummy door (e.g. SP-City_Hall's Script2 on
        //   MessageTargetInanimateDisabled -> NukeDoor -> BoobyTrap_Nuke0, disabled by Script1 on Training_Button5 setting
        //   Script2.Enabled=0 & Mover1.bHidden=1) represent a Bomb/Nuke Laser Security Interlock (NOT a walk-in zone)!
        const bool allowHazardZones = (g_sess.arch && g_sess.arch->isCoop);
        int32_t laserInterlockCount = 0;
        if (allowHazardZones) {
            auto toLowerStr = [](std::string s) {
                for (char& ch : s) {
                    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
                }
                return s;
            };
            auto getActorLabelLower = [&](AActor* act, const ClassOffsets& aco) -> std::string {
                std::string lb = ReadFNameProp(act, aco.offLabel);
                if (lb.empty() || _stricmp(lb.c_str(), "None") == 0) {
                    lb = GetObjNameUtf8(reinterpret_cast<const UObject*>(act));
                }
                return toLowerStr(std::move(lb));
            };

            struct ScriptInfo {
                AActor* ptr = nullptr;
                std::string labelLower;
                std::string nameLower;
                std::string triggeredByLower;
                std::string msgClassName;
                bool enabled = true;
                bool hasKillAll = false;
                std::vector<std::string> moveDoorLabelsLower;
                std::vector<std::string> disableScriptTargetsLower;
                std::vector<std::string> hideMeshTargetsLower;
            };

            std::unordered_map<std::string, AActor*> actorByLabelLower;
            std::unordered_map<std::string, AActor*> doorByLabelLower;
            std::unordered_map<AActor*, std::string> trapIdByDoorPtr;
            std::vector<ScriptInfo> scripts;

            // Index all live actors by Label & Name (including hidden sky doors, buttons, movers, scripts)
            for (int32_t ai = 1; ai < actors.count; ++ai) {
                AActor* act = actors.data[ai];
                if (!IsValidPtr(act)) continue;
                UClass* acls = g_fnGetClass(reinterpret_cast<const UObject*>(act));
                if (!IsValidPtr(acls)) continue;
                const auto& aco = GetClassOffsets(acls);
                if (!IsActorLive(act, aco)) continue;
                const std::string lbl = getActorLabelLower(act, aco);
                const std::string nm = toLowerStr(GetObjNameUtf8(reinterpret_cast<const UObject*>(act)));
                if (!lbl.empty()) actorByLabelLower[lbl] = act;
                if (!nm.empty() && actorByLabelLower.find(nm) == actorByLabelLower.end()) actorByLabelLower[nm] = act;

                if (aco.isDoor) {
                    if (!lbl.empty()) doorByLabelLower[lbl] = act;
                    if (!nm.empty() && doorByLabelLower.find(nm) == doorByLabelLower.end()) doorByLabelLower[nm] = act;
                    if (aco.offDoorBoobyTrap >= 0) {
                        AActor* bt = static_cast<AActor*>(ReadPtr(act, aco.offDoorBoobyTrap));
                        auto tit = g_sess.trapIdByPtr.find(bt);
                        if (tit != g_sess.trapIdByPtr.end()) {
                            trapIdByDoorPtr[act] = tit->second;
                        }
                    }
                } else if (aco.isScript) {
                    ScriptInfo si{};
                    si.ptr = act;
                    si.labelLower = lbl;
                    si.nameLower = nm;
                    si.triggeredByLower = toLowerStr(ReadFStringProp(act, aco.offTriggeredBy));
                    si.enabled = (aco.offScriptEnabled >= 0 && aco.maskScriptEnabled)
                        ? ReadBoolProp(act, aco.offScriptEnabled, aco.maskScriptEnabled) : true;
                    if (aco.offScriptMsgClass >= 0) {
                        UClass* mcls = static_cast<UClass*>(ReadPtr(act, aco.offScriptMsgClass));
                        if (IsValidPtr(mcls) && IsReadableRange(mcls, 0x28)) si.msgClassName = GetClassNameUtf8(mcls);
                    }
                    if (aco.offScriptActions >= 0) {
                        void* actData = ReadPtr(act, aco.offScriptActions);
                        const int32_t actNum = ReadInt32(act, aco.offScriptActions + 4);
                        if (IsValidPtr(actData) && actNum > 0 && actNum <= 128 &&
                            IsReadableRange(actData, static_cast<size_t>(actNum) * sizeof(UObject*))) {
                            UObject** actPtrs = static_cast<UObject**>(actData);
                            for (int32_t k = 0; k < actNum; ++k) {
                                UObject* ao = actPtrs[k];
                                if (!IsValidPtr(ao) || !IsReadableRange(ao, 0x28)) continue;
                                UClass* actCls = g_fnGetClass(ao);
                                if (!IsValidPtr(actCls)) continue;
                                const auto& actCo = GetClassOffsets(actCls);
                                if (actCo.isActionKillAll) {
                                    si.hasKillAll = true;
                                } else if (actCo.isActionMoveDoor && actCo.offActDoorLabel >= 0) {
                                    std::string dl = ReadFNameProp(ao, actCo.offActDoorLabel);
                                    if (!dl.empty() && _stricmp(dl.c_str(), "None") != 0) {
                                        si.moveDoorLabelsLower.push_back(toLowerStr(std::move(dl)));
                                    }
                                } else if (actCo.isActionSetProp) {
                                    const std::string objN = toLowerStr(ReadFNameProp(ao, actCo.offActSetObj));
                                    const std::string propN = toLowerStr(ReadFNameProp(ao, actCo.offActSetProp));
                                    const std::string valS = toLowerStr(ReadFStringProp(ao, actCo.offActSetVal));
                                    if (!objN.empty() && propN == "enabled" && (valS == "0" || valS == "false")) {
                                        si.disableScriptTargetsLower.push_back(objN);
                                    } else if (!objN.empty() && propN == "bhidden" && (valS == "1" || valS == "true")) {
                                        si.hideMeshTargetsLower.push_back(objN);
                                    }
                                }
                            }
                        }
                    }
                    scripts.push_back(std::move(si));
                }
            }

            // Link every live BoobyTrap back to its host door (including hidden sky doors via BoobyTrapDoor & SpawnedFrom.DoorTag!)
            for (const auto& tkv : g_sess.liveTraps) {
                const TrapSnapshot& tr = tkv.second;
                if (!tr.active || !IsValidPtr(tr.actorPtr)) continue;
                UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(tr.actorPtr));
                if (!IsValidPtr(tcls)) continue;
                const auto& tco = GetClassOffsets(tcls);
                if (tco.offTrapDoor >= 0) {
                    AActor* dptr = static_cast<AActor*>(ReadPtr(tr.actorPtr, tco.offTrapDoor));
                    if (IsValidPtr(dptr)) trapIdByDoorPtr[dptr] = tr.id;
                }
                if (tco.offTrapSpawnedFrom >= 0) {
                    AActor* sp = static_cast<AActor*>(ReadPtr(tr.actorPtr, tco.offTrapSpawnedFrom));
                    if (IsValidPtr(sp)) {
                        UClass* spCls = g_fnGetClass(reinterpret_cast<const UObject*>(sp));
                        if (IsValidPtr(spCls)) {
                            const auto& spCo = GetClassOffsets(spCls);
                            if (spCo.offSpawnerDoorTag >= 0) {
                                const std::string dtag = toLowerStr(ReadFNameProp(sp, spCo.offSpawnerDoorTag));
                                auto dit = doorByLabelLower.find(dtag);
                                if (dit != doorByLabelLower.end()) trapIdByDoorPtr[dit->second] = tr.id;
                            }
                        }
                    }
                }
            }

            // Helper: resolve a Script's ActionMoveDoor labels to a live BoobyTrap id
            auto resolveScriptTrapId = [&](const ScriptInfo& si) -> std::string {
                for (const auto& dl : si.moveDoorLabelsLower) {
                    auto dit = doorByLabelLower.find(dl);
                    if (dit != doorByLabelLower.end()) {
                        auto tit = trapIdByDoorPtr.find(dit->second);
                        if (tit != trapIdByDoorPtr.end()) return tit->second;
                    }
                }
                return {};
            };

            // A. Authoritative TriggerVolume hazard map (ONLY TriggerVolumes whose Script triggers a live BoobyTrap or ActionKillAll!)
            struct TvHazardMatch { std::string trapId; std::string kind; };
            std::unordered_map<std::string, TvHazardMatch> tvHazardByLabelLower;
            for (const auto& si : scripts) {
                if (!ContainsAsciiI(si.msgClassName, "TriggerVolume") || si.triggeredByLower.empty()) continue;
                const std::string tid = resolveScriptTrapId(si);
                if (!tid.empty()) {
                    std::string zkind = "trap_zone";
                    auto lit = g_sess.liveTraps.find(tid);
                    if (lit != g_sess.liveTraps.end() && lit->second.kind == "claymore") zkind = "claymore";
                    tvHazardByLabelLower[si.triggeredByLower] = {tid, zkind};
                } else if (si.hasKillAll) {
                    tvHazardByLabelLower[si.triggeredByLower] = {"", "trap_zone"};
                }
            }

            for (auto& zkv : g_sess.liveZones) {
                ZoneSnapshot& z = zkv.second;
                const std::string lblLow = toLowerStr(z.actorLabel);
                const std::string nmLow = toLowerStr(z.label);
                auto hit = tvHazardByLabelLower.find(lblLow);
                if (hit == tvHazardByLabelLower.end()) hit = tvHazardByLabelLower.find(nmLow);
                if (hit != tvHazardByLabelLower.end()) {
                    z.isHazard = true;
                    z.linkedTrapId = hit->second.trapId;
                    z.kind = hit->second.kind;
                    g_sess.arch->initialZones.push_back(z);
                } else {
                    z.isHazard = false;
                }
            }

            // B. Authoritative Bomb/Nuke Laser Security Interlock (non-TriggerVolume armed Script opening a trapped dummy door!)
            for (const auto& si : scripts) {
                if (!si.enabled || ContainsAsciiI(si.msgClassName, "TriggerVolume")) continue;
                const std::string trapId = resolveScriptTrapId(si);
                if (trapId.empty()) continue;
                auto tit = g_sess.liveTraps.find(trapId);
                if (tit == g_sess.liveTraps.end()) continue;

                // Find the disarm Script (e.g. Script1 on Training_Button5 setting Script2.Enabled = 0)
                AActor* switchActor = nullptr;
                AActor* laserMeshActor = nullptr;
                for (const auto& dis : scripts) {
                    bool disablesThis = false;
                    for (const auto& dt : dis.disableScriptTargetsLower) {
                        if ((!si.labelLower.empty() && dt == si.labelLower) ||
                            (!si.nameLower.empty() && dt == si.nameLower)) {
                            disablesThis = true;
                            break;
                        }
                    }
                    if (!disablesThis) continue;
                    if (!dis.triggeredByLower.empty()) {
                        auto sit = actorByLabelLower.find(dis.triggeredByLower);
                        if (sit != actorByLabelLower.end()) switchActor = sit->second;
                    }
                    for (const auto& hm : dis.hideMeshTargetsLower) {
                        auto mit = actorByLabelLower.find(hm);
                        if (mit != actorByLabelLower.end()) { laserMeshActor = mit->second; break; }
                    }
                    break;
                }

                // Attach laser status to the guarded BombBase (within 180 UU of hidden trap), or directly to the trap if standalone
                TrapSnapshot& hiddenTr = tit->second;
                std::string hostId = hiddenTr.id;
                float bestBombDist = 180.0f;
                for (const auto& bkv : g_sess.liveTraps) {
                    const TrapSnapshot& bt = bkv.second;
                    if (!bt.isBomb || !bt.active) continue;
                    const float d3 = std::hypot(std::hypot(bt.x - hiddenTr.x, bt.y - hiddenTr.y), bt.z - hiddenTr.z);
                    if (d3 < bestBombDist) {
                        bestBombDist = d3;
                        hostId = bt.id;
                    }
                }

                TrapSnapshot& hostTr = g_sess.liveTraps[hostId];
                hostTr.hasLaser = true;
                hostTr.laserArmed = true;
                hostTr.laserScriptPtr = si.ptr;
                hostTr.laserScriptNameIdx = IsValidPtr(si.ptr) ? ReadInt32(si.ptr, 0x20) : -1;
                hostTr.laserMeshPtr = laserMeshActor;
                hostTr.laserMeshNameIdx = IsValidPtr(laserMeshActor) ? ReadInt32(laserMeshActor, 0x20) : -1;
                if (IsValidPtr(switchActor)) {
                    UClass* swCls = g_fnGetClass(reinterpret_cast<const UObject*>(switchActor));
                    if (IsValidPtr(swCls)) {
                        const FVector swLoc = ReadVec(switchActor, GetClassOffsets(swCls).offLoc);
                        if (std::isfinite(swLoc.X) && std::isfinite(swLoc.Y) && std::isfinite(swLoc.Z)) {
                            hostTr.hasLaserSwitch = true;
                            hostTr.laserSwitchX = swLoc.X;
                            hostTr.laserSwitchY = swLoc.Y;
                            hostTr.laserSwitchZ = swLoc.Z;
                        }
                    }
                }
                const bool markBaseHidden = (hostId != hiddenTr.id && bestBombDist <= 120.0f);
                if (markBaseHidden) hiddenTr.hiddenBase = true;

                // Mirror updated laser / hidden_base fields to initialTraps for JSON output
                for (auto& itr : g_sess.arch->initialTraps) {
                    if (itr.id == hostId) {
                        itr.hasLaser = hostTr.hasLaser;
                        itr.laserArmed = hostTr.laserArmed;
                        itr.hasLaserSwitch = hostTr.hasLaserSwitch;
                        itr.laserSwitchX = hostTr.laserSwitchX;
                        itr.laserSwitchY = hostTr.laserSwitchY;
                        itr.laserSwitchZ = hostTr.laserSwitchZ;
                    } else if (markBaseHidden && itr.id == hiddenTr.id) {
                        itr.hiddenBase = true;
                    }
                }
                ++laserInterlockCount;
            }
            if (!g_sess.arch->initialZones.empty() || laserInterlockCount > 0) {
                RecLog("Script hazard graph: claymore/trap_zones=%zu laser_interlocks=%d (from %zu scripts)",
                       g_sess.arch->initialZones.size(), laserInterlockCount, scripts.size());
            }
        }
        DiscoverInitialMovers(actors);
        g_sess.initialSnapshotDone = true;
        PollLiveObjectives(levelInfo, lco, tMs, true);
        RecLog("Initial snapshot captured: doors=%zu movers=%zu traps=%zu props=%zu zones=%zu objs=%zu pois=%zu ev=%zu units=%zu",
               g_sess.arch->initialDoors.size(), g_sess.arch->initialMovers.size(), g_sess.arch->initialTraps.size(),
               g_sess.arch->initialProps.size(), g_sess.arch->initialZones.size(),
               g_sess.arch->initialObjectives.size(), g_sess.arch->pois.size(),
               g_sess.arch->evidence.size(), g_sess.arch->units.size());
    } else {
        PollLiveObjectives(levelInfo, lco, tMs, false);
    }

    // Separate live door/trap/zone diff pass (preserves initial snapshots immutable!)
    if (!doInitialSnap && g_sess.initialSnapshotDone) {
        PollLiveDoorsFast(tMs);
        PollLiveTrapsAndZonesFast(tMs);
    }

    // Authoritative pure-memory CO-OP ROE Procedure poller (immune to UE2 UScript ProcessInternal bypass!)
    if (g_sess.arch->isCoop) {
        PollSwatProceduresRoe(levelInfo, lco, tMs, doInitialSnap);
    }

    // Mark vanished CO-OP evidence actors as reclaimed (if picked back up by a standing suspect), secured, or destroyed
    if (trackCoopEvidence) {
        auto findReclaimingSuspectId = [&](const EvidenceSnapshot& ev) -> std::string {
            if (!ev.isEquipModel) return {};
            std::string bestId;
            float bestScore = 1e9f;
            for (const auto& u : g_sess.arch->units) {
                if (u.role != "ai_suspect") continue;
                auto uit = g_sess.unitLast.find(u.id);
                if (uit == g_sess.unitLast.end() || !uit->second.hasSample) continue;
                const auto& uls = uit->second;
                const bool alive = (uls.flags & 1u) != 0;
                const bool arr = (uls.flags & 4u) != 0;
                const bool incap = (uls.flags & 8u) != 0;
                if (!alive || arr || incap) continue;
                // Require the suspect to actually hold a weapon now (empty-handed suspects like SuicideVest bombers
                // whose dropped vest hit FellOutOfWorld must NEVER trigger false weapon reclaim!).
                if (uls.weapon.empty()) continue;
                const bool recentRevolt = ((tMs - uls.lastRevoltMs) <= 20000) || ((tMs - uls.lastCompliantMs) <= 20000);
                const bool justGainedWep = ((tMs - uls.weaponGainedMs) <= 1800) || uls.hadEmptyWeaponBefore;
                const bool isOrigOwner = (!ev.ownerUnitId.empty() && ev.ownerUnitId == u.id && (uls.flags & 32u) == 0);
                if (!justGainedWep && !recentRevolt) continue;

                auto minEvDist = [&](float ex, float ey, float ez) -> float {
                    if (std::fabs(uls.z - ez) > 140.0f) return 1e9f;
                    return std::hypot(uls.x - ex, uls.y - ey);
                };
                float d = minEvDist(ev.x, ev.y, ev.z);
                if (ev.hasRawPos) d = std::min(d, minEvDist(ev.rawX, ev.rawY, ev.rawZ));
                if (ev.hasDropOwner) d = std::min(d, minEvDist(ev.dropOwnerX, ev.dropOwnerY, ev.dropOwnerZ));
                const float maxD = (justGainedWep || isOrigOwner) ? 200.0f : 175.0f;
                if (d <= maxD) {
                    const float score = d - (justGainedWep ? 40.0f : 0.0f) - (isOrigOwner ? 25.0f : 0.0f);
                    if (score < bestScore) { bestScore = score; bestId = u.id; }
                }
            }
            return bestId;
        };
        for (size_t eidx = 0; eidx < g_sess.arch->evidence.size(); ++eidx) {
            auto& ev = g_sess.arch->evidence[eidx];
            if (ev.actorPtr && seenEvidence.find(PackActorIdentity(ev.actorPtr, ev.actorNameIdx)) == seenEvidence.end()) {
                AActor* oldEv = ev.actorPtr;
                ev.actorPtr = nullptr;
                auto meit = g_sess.evidenceByPtr.find(oldEv);
                if (meit != g_sess.evidenceByPtr.end() && meit->second == eidx) g_sess.evidenceByPtr.erase(meit);
                if (ev.active) {
                    if (ev.isWieldEv || ev.isEquipModel) {
                        // First check if a revolting suspect picked up this dropped weapon (SwatEnemy::PickUpWeaponModel -> HHEModel.Destroy())!
                        // Must run BEFORE SWAT proximity & Destroyed fallback so reclaimed guns NEVER pollute secured/destroyed counts!
                        std::string reclaimer = findReclaimingSuspectId(ev);
                        if (!reclaimer.empty()) {
                            MarkEvidenceReclaimed(eidx, reclaimer, tMs);
                            continue;
                        }
                        // Secured dropped weapons call PostUsed()->Hide() (bHidden=true, actor stays alive in Level.Actors).
                        // A completely vanished actor without any nearby SWAT player was destroyed (e.g. FellOutOfWorld / DestroyDroppedWeapon)!
                        std::string nearSwat = FindNearestLiveSwatId(ev.x, ev.y, ev.z, 240.0f);
                        if (nearSwat.empty() && ev.hasRawPos) {
                            nearSwat = FindNearestLiveSwatId(ev.rawX, ev.rawY, ev.rawZ, 260.0f);
                        }
                        if (nearSwat.empty() && ev.hasDropOwner) {
                            nearSwat = FindNearestLiveSwatId(ev.dropOwnerX, ev.dropOwnerY, ev.dropOwnerZ, 260.0f);
                        }
                        if (!nearSwat.empty()) MarkEvidenceSecured(eidx, nearSwat, tMs);
                        else MarkEvidenceDestroyed(eidx, tMs);
                    } else {
                        MarkEvidenceSecured(eidx, "", tMs);
                    }
                }
            }
        }
    }

    // Mark vanished projectiles inactive & erase freed AActor* from projByPtr so UE2 heap reuse NEVER drops a new throw!
    for (size_t pidx = 0; pidx < g_sess.arch->projectiles.size(); ++pidx) {
        auto& pr = g_sess.arch->projectiles[pidx];
        if (pr.actorPtr && seenProjs.find(PackActorIdentity(pr.actorPtr, pr.actorNameIdx)) == seenProjs.end()) {
            AActor* oldPtr = pr.actorPtr;
            pr.actorPtr = nullptr;
            auto mpit = g_sess.projByPtr.find(oldPtr);
            if (mpit != g_sess.projByPtr.end() && mpit->second == pidx) g_sess.projByPtr.erase(mpit);
            if (pr.active) {
                pr.active = false;
                const int32_t ageMs = tMs - pr.startMs;
                const int32_t minDetAge = (pr.kind == "suicide_vest" || pr.kind == "rpg") ? 0 : 150;
                if (pr.detonateMs < 0 && !pr.path.empty()) {
                    const auto& lastPt = pr.path.back();
                    if (pr.kind == "baton") {
                        pr.detonateMs = tMs;
                        pr.detX = lastPt.x; pr.detY = lastPt.y; pr.detZ = lastPt.z;
                    } else if (pr.kind != "lightstick" && ageMs >= minDetAge && ageMs <= 8000) {
                        EmitProjectileDetonation(pr, level, nullptr, {lastPt.x, lastPt.y, lastPt.z}, tMs);
                    }
                }
            }
        }
    }

    // Purge vanished/destroyed unit AActor* from unitByPtr & retiredPlayerPawns so UE2 heap recycling
    // in PVP respawns can NEVER alias a new player Pawn onto a previous player's UnitMeta or flip their team!
    for (auto uit = g_sess.unitByPtr.begin(); uit != g_sess.unitByPtr.end(); ) {
        if (seenUnitPtrs.find(uit->first) == seenUnitPtrs.end()) {
            if (g_sess.arch && uit->second < g_sess.arch->units.size() &&
                g_sess.arch->units[uit->second].actorPtr == uit->first) {
                g_sess.arch->units[uit->second].actorPtr = nullptr;
                g_sess.arch->units[uit->second].actorClass = nullptr;
                g_sess.arch->units[uit->second].actorNameIdx = -1;
            }
            uit = g_sess.unitByPtr.erase(uit);
        } else {
            ++uit;
        }
    }
    for (auto rpit = g_sess.retiredPlayerPawns.begin(); rpit != g_sess.retiredPlayerPawns.end(); ) {
        if (seenUnitPtrs.find(rpit->first) == seenUnitPtrs.end()) {
            rpit = g_sess.retiredPlayerPawns.erase(rpit);
        } else {
            ++rpit;
        }
    }

    // Track per-player server connection & spectator presence via live PlayerController/PRI
    // (works identically for alive disconnects, dead disconnects, pure spectators, and mid-round spectator toggles!)
    if (netMode != 0 && g_sess.clockAnchored && g_sess.arch) {
        auto findConnectedPc = [&](int32_t spid, int32_t pid, const std::string& nm) -> const ConnectedPcInfo* {
            const std::string cleanNm = StripSpecNameSuffix(nm);
            for (const auto& pc : connectedPcs) {
                if (SameHumanPlayer(pc.swatPlayerId, pc.priPlayerId, pc.cleanName, spid, pid, cleanNm)) {
                    return &pc;
                }
            }
            return nullptr;
        };
        auto isLatestUnitForPlayer = [&](size_t ui, const UnitMeta& um) -> bool {
            auto checkKey = [&](const std::string& k) -> int {
                auto it = g_sess.playerLastUnitIdx.find(k);
                if (it == g_sess.playerLastUnitIdx.end()) return -1;
                return (it->second == ui) ? 1 : 0;
            };
            if (um.swatPlayerId > 0) {
                int r = checkKey("spid:" + std::to_string(um.swatPlayerId));
                if (r >= 0) return r == 1;
            }
            if (um.priPlayerId >= 0) {
                int r = checkKey("pid:" + std::to_string(um.priPlayerId));
                if (r >= 0) return r == 1;
            }
            if (um.swatPlayerId <= 0 && um.priPlayerId < 0 && !IsGenericPlayerPlaceholder(um.name)) {
                int r = checkKey("name:" + um.name);
                if (r >= 0) return r == 1;
            }
            return true;
        };

        // 1) Combat player units: handle disconnect (player_leave), rejoin (player_join), and mid-round spectator enter/exit
        for (size_t ui = 0; ui < g_sess.arch->units.size(); ++ui) {
            UnitMeta& um = g_sess.arch->units[ui];
            if (um.role != "player") continue;
            const ConnectedPcInfo* pc = findConnectedPc(um.swatPlayerId, um.priPlayerId, um.name);
            if (pc != nullptr) {
                um.everSeenConnectedPc = true;
                um.pcMissingSinceMs = -1;
                const std::string cleanNm = !pc->cleanName.empty() ? pc->cleanName : StripSpecNameSuffix(um.name);
                if (um.hasLeftServer) {
                    um.hasLeftServer = false;
                    if (isLatestUnitForPlayer(ui, um) && !pc->effectiveSpectator) {
                        ReplayEvent jev{};
                        jev.tMs = tMs;
                        jev.type = "player_join";
                        jev.actorId = um.id;
                        jev.gadget = um.team;
                        jev.text = cleanNm;
                        auto ulsIt = g_sess.unitLast.find(um.id);
                        if (ulsIt != g_sess.unitLast.end() && ulsIt->second.hasSample) {
                            jev.x = ulsIt->second.x; jev.y = ulsIt->second.y; jev.z = ulsIt->second.z;
                        }
                        g_sess.arch->events.push_back(std::move(jev));
                    }
                }
                const bool latestForPlayer = isLatestUnitForPlayer(ui, um);
                if (pc->hasLeaderProp && latestForPlayer) {
                    um.leader = pc->isLeader;
                    if (pc->isLeader) um.initialLeader = true;
                }
                if (pc->effectiveSpectator) {
                    if (!um.isSpectating) {
                        if (um.specSinceMs < 0) {
                            um.specSinceMs = tMs;
                        } else if ((tMs - um.specSinceMs) >= 400) {
                            um.isSpectating = true;
                            um.pendingTeamSwitchTo.clear();
                            um.pendingTeamSwitchEventIdx = static_cast<size_t>(-1);
                            if (latestForPlayer) {
                                ReplayEvent sev{};
                                sev.tMs = um.specSinceMs;
                                sev.type = "spectator_enter";
                                sev.actorId = um.id;
                                sev.gadget = "switch";
                                sev.text = cleanNm;
                                auto ulsIt = g_sess.unitLast.find(um.id);
                                if (ulsIt != g_sess.unitLast.end() && ulsIt->second.hasSample) {
                                    sev.x = ulsIt->second.x; sev.y = ulsIt->second.y; sev.z = ulsIt->second.z;
                                }
                                g_sess.arch->events.push_back(std::move(sev));
                            }
                        }
                    }
                } else {
                    um.specSinceMs = -1;
                    if (um.isSpectating) {
                        um.isSpectating = false;
                        if (latestForPlayer) {
                            ReplayEvent xev{};
                            xev.tMs = tMs;
                            xev.type = "spectator_exit";
                            xev.actorId = um.id;
                            xev.targetId = um.id;
                            xev.gadget = um.team;
                            xev.text = cleanNm;
                            auto ulsIt = g_sess.unitLast.find(um.id);
                            if (ulsIt != g_sess.unitLast.end() && ulsIt->second.hasSample) {
                                xev.x = ulsIt->second.x; xev.y = ulsIt->second.y; xev.z = ulsIt->second.z;
                            }
                            g_sess.arch->events.push_back(std::move(xev));
                        }
                    }
                    // Authoritative PRI.Team transition watcher (catches PVP SWAT<->Suspects switches IMMEDIATELY
                    // when SetPlayerTeam/ForcePlayerTeam kills the Pawn & flips PRI.Team — even before respawn or
                    // in no-respawn modes, including consecutive back-and-forth switches while dead — AND catches
                    // CO-OP Blue<->Red switches even while dead!)
                    if (pc->hasTeam && latestForPlayer) {
                        // 1) PVP return-to-original-team switch while still waiting to respawn (e.g. Sus -> SWAT -> Sus,
                        //    or SWAT -> Sus -> SWAT): checked BEFORE the CO-OP squad block so SWAT return switches
                        //    can never be shadowed by an earlier `um.team == "swat" && pc->team == "swat"` branch!
                        if (!um.pendingTeamSwitchTo.empty() && pc->team == um.team &&
                            (tMs - um.lastTeamSwitchMs) >= 120) {
                            const std::string prevTo = um.pendingTeamSwitchTo;
                            um.pendingTeamSwitchTo.clear();
                            um.pendingTeamSwitchEventIdx = static_cast<size_t>(-1);
                            um.lastTeamSwitchMs = tMs;
                            auto ulsIt = g_sess.unitLast.find(um.id);
                            if (ulsIt != g_sess.unitLast.end() && ulsIt->second.hasSample) {
                                ReplayEvent sev{};
                                sev.tMs = tMs;
                                sev.type = "team_switch";
                                sev.actorId = um.id;
                                sev.targetId = um.id;
                                sev.gadget = pc->team;
                                sev.text = prevTo;
                                sev.x = ulsIt->second.x; sev.y = ulsIt->second.y; sev.z = ulsIt->second.z;
                                g_sess.arch->events.push_back(std::move(sev));
                            }
                        } else if (um.team == "swat" && pc->team == "swat" &&
                                   (pc->squad == "blue" || pc->squad == "red")) {
                            if (!um.squadConfirmed) {
                                um.squad = pc->squad;
                                um.squadConfirmed = true;
                            } else if (tMs >= 400 &&
                                       (um.squad == "blue" || um.squad == "red") &&
                                       um.squad != pc->squad && (tMs - um.lastTeamSwitchMs) >= 120) {
                                const std::string prevSquad = um.squad;
                                um.squad = pc->squad;
                                um.lastTeamSwitchMs = tMs;
                                ReplayEvent sev{};
                                sev.tMs = tMs;
                                sev.type = "team_switch";
                                sev.actorId = um.id;
                                sev.targetId = um.id;
                                sev.gadget = pc->squad;
                                sev.text = prevSquad;
                                auto ulsIt = g_sess.unitLast.find(um.id);
                                if (ulsIt != g_sess.unitLast.end() && ulsIt->second.hasSample) {
                                    sev.x = ulsIt->second.x; sev.y = ulsIt->second.y; sev.z = ulsIt->second.z;
                                }
                                g_sess.arch->events.push_back(std::move(sev));
                            }
                        } else if (um.team == "swat" && pc->team == "swat" && pc->squad.empty() && !um.squadConfirmed) {
                            um.squad.clear();
                            um.squadConfirmed = true;
                        } else if (tMs >= 400 && !um.team.empty() && um.team != "hostage" &&
                                   (pc->team == "swat" || pc->team == "sus") &&
                                   pc->team != um.team &&
                                   um.pendingTeamSwitchTo != pc->team &&
                                   (tMs - um.lastTeamSwitchMs) >= 120) {
                            auto ulsIt = g_sess.unitLast.find(um.id);
                            if (ulsIt != g_sess.unitLast.end() && ulsIt->second.hasSample) {
                                ReplayEvent sev{};
                                sev.tMs = tMs;
                                sev.type = "team_switch";
                                sev.actorId = um.id;
                                sev.gadget = pc->team;
                                sev.text = um.team;
                                sev.x = ulsIt->second.x; sev.y = ulsIt->second.y; sev.z = ulsIt->second.z;
                                um.pendingTeamSwitchEventIdx = g_sess.arch->events.size();
                                um.pendingTeamSwitchTo = pc->team;
                                um.lastTeamSwitchMs = tMs;
                                g_sess.arch->events.push_back(std::move(sev));
                            }
                        }
                    }
                    // Immediately reflect dead-player CO-OP squad / leader transitions in this tick's frame flags
                    // (even on stationary/destroyed corpses or the final tick before round end).
                    if (latestForPlayer) {
                        auto ulsIt = g_sess.unitLast.find(um.id);
                        if (ulsIt != g_sess.unitLast.end() && ulsIt->second.hasSample) {
                            auto& uls = ulsIt->second;
                            uint32_t syncedFlags = uls.flags;
                            if (um.team == "swat" && um.squad == "red") syncedFlags |= 128u;
                            else syncedFlags &= ~128u;
                            if (um.leader) syncedFlags |= 256u;
                            else syncedFlags &= ~256u;
                            if (syncedFlags != uls.flags) {
                                bool patchedCurFrame = false;
                                for (auto& fs : frame.units) {
                                    if (fs.id == um.id) {
                                        fs.flags = syncedFlags;
                                        patchedCurFrame = true;
                                        break;
                                    }
                                }
                                if (!patchedCurFrame) {
                                    FrameUnitSample ds{};
                                    ds.id = um.id;
                                    ds.x = uls.x; ds.y = uls.y; ds.z = uls.z;
                                    ds.yawDeg = uls.yawDeg;
                                    ds.hp = uls.hp;
                                    ds.flags = syncedFlags;
                                    ds.stunMask = uls.stunMask;
                                    ds.weapon = uls.weapon;
                                    ds.ammo = uls.ammo;
                                    frame.units.push_back(std::move(ds));
                                }
                                uls.flags = syncedFlags;
                                uls.lastSampleMs = tMs;
                            }
                        }
                    }
                }
            } else if (um.everSeenConnectedPc && !um.hasLeftServer) {
                if (um.pcMissingSinceMs < 0) {
                    um.pcMissingSinceMs = tMs;
                } else if ((tMs - um.pcMissingSinceMs) >= 600) {
                    const bool wasSpec = um.isSpectating;
                    um.hasLeftServer = true;
                    um.isSpectating = false;
                    um.specSinceMs = -1;
                    if (isLatestUnitForPlayer(ui, um)) {
                        ReplayEvent lev{};
                        lev.tMs = um.pcMissingSinceMs;
                        lev.type = "player_leave";
                        lev.actorId = um.id;
                        lev.gadget = wasSpec ? "spectator" : um.team;
                        auto ulsIt = g_sess.unitLast.find(um.id);
                        if (wasSpec) {
                            lev.text = "spectator";
                        } else if (ulsIt != g_sess.unitLast.end() && ulsIt->second.hasSample) {
                            lev.x = ulsIt->second.x; lev.y = ulsIt->second.y; lev.z = ulsIt->second.z;
                            const bool wasAlive = (ulsIt->second.flags & 1u) != 0 && (ulsIt->second.flags & 8u) == 0;
                            lev.text = wasAlive ? "alive" : "dead";
                        } else {
                            lev.text = "dead";
                        }
                        g_sess.arch->events.push_back(std::move(lev));
                    }
                }
            }
        }

        // 2) Pure spectators (connected clients in spectator mode who have not spawned a combat Pawn yet)
        for (const auto& pc : connectedPcs) {
            if (!pc.effectiveSpectator) continue;
            bool hasCombatUnit = false;
            for (const auto& um : g_sess.arch->units) {
                if (um.role != "player") continue;
                if (SameHumanPlayer(pc.swatPlayerId, pc.priPlayerId, pc.cleanName,
                                    um.swatPlayerId, um.priPlayerId, StripSpecNameSuffix(um.name))) {
                    hasCombatUnit = true;
                    break;
                }
            }
            if (hasCombatUnit) continue;

            decltype(g_sess)::SpectatorSessionInfo* existingSp = nullptr;
            for (auto& sp : g_sess.pureSpectators) {
                if (SameHumanPlayer(pc.swatPlayerId, pc.priPlayerId, pc.cleanName,
                                    sp.swatPlayerId, sp.priPlayerId, sp.name)) {
                    existingSp = &sp;
                    break;
                }
            }
            if (!existingSp) {
                decltype(g_sess)::SpectatorSessionInfo sp{};
                sp.id = "O" + std::to_string(g_sess.nextSpectatorSeq++);
                sp.swatPlayerId = pc.swatPlayerId;
                sp.priPlayerId = pc.priPlayerId;
                sp.name = !pc.cleanName.empty() ? pc.cleanName : ("Observer #" + sp.id.substr(1));
                sp.active = true;
                sp.missingSinceMs = -1;
                ReplayEvent sev{};
                sev.tMs = tMs;
                sev.type = "spectator_enter";
                sev.actorId = sp.id;
                sev.gadget = (tMs < 1500) ? "pure" : "join";
                sev.text = sp.name;
                g_sess.arch->events.push_back(std::move(sev));
                g_sess.pureSpectators.push_back(std::move(sp));
            } else {
                existingSp->missingSinceMs = -1;
                if (!pc.cleanName.empty()) existingSp->name = pc.cleanName;
                if (!existingSp->active) {
                    existingSp->active = true;
                    ReplayEvent sev{};
                    sev.tMs = tMs;
                    sev.type = "spectator_enter";
                    sev.actorId = existingSp->id;
                    sev.gadget = "join";
                    sev.text = existingSp->name;
                    g_sess.arch->events.push_back(std::move(sev));
                }
            }
        }
        for (auto& sp : g_sess.pureSpectators) {
            if (!sp.active) continue;
            const ConnectedPcInfo* pc = findConnectedPc(sp.swatPlayerId, sp.priPlayerId, sp.name);
            if (pc != nullptr) {
                sp.missingSinceMs = -1;
            } else {
                if (sp.missingSinceMs < 0) {
                    sp.missingSinceMs = tMs;
                } else if ((tMs - sp.missingSinceMs) >= 600) {
                    sp.active = false;
                    ReplayEvent lev{};
                    lev.tMs = sp.missingSinceMs;
                    lev.type = "player_leave";
                    lev.actorId = sp.id;
                    lev.gadget = "spectator";
                    lev.text = sp.name;
                    g_sess.arch->events.push_back(std::move(lev));
                }
            }
        }
    }

    // Poll live Engine.Mover animation/state deltas right before committing this 32Hz frame!
    if (!doInitialSnap && g_sess.initialSnapshotDone) {
        PollLiveMoversFast(tMs, frame.movers);
    }

    if (!frame.units.empty() || !frame.movers.empty()) {
        g_sess.arch->frames.push_back(std::move(frame));
    }
    g_sess.arch->durationMs = tMs;
    g_sess.lastSampleTickSeq = g_levelTickSeq;
    {
        bool anyFlying = false;
        if (g_cfg.recordGadgets && g_sess.arch) {
            for (const auto& pr : g_sess.arch->projectiles) {
                if (pr.active && pr.detonateMs < 0 && pr.kind != "lightstick") { anyFlying = true; break; }
            }
        }
        g_hasFlyingProjHint.store(anyFlying, std::memory_order_relaxed);
    }

    if (finalizeMpRoundAfterSample && g_sess.arch && g_sess.clockAnchored) {
        const float tailSec = (g_sess.mpEndTailStartQpc != 0)
            ? static_cast<float>(QpcUs(QpcNow() - g_sess.mpEndTailStartQpc)) * 1e-6f
            : 0.0f;
        g_sess.lastRoundEndWallMs = GetTickCount64();
        RecLog("Round #%d ended in MP (%s NetInProg=%d SwatGameState=%u bAlreadyEnded=%d tail=%.2fs dur=%.1fs units=%zu frames=%zu)",
               g_sess.arch->roundNumber,
               mpFinalizeReason ? mpFinalizeReason : "ended",
               mpNetRoundInProg ? 1 : 0,
               static_cast<unsigned>(curGameState),
               curAlreadyEnded ? 1 : 0,
               tailSec,
               tMs * 0.001f,
               g_sess.arch->units.size(),
               g_sess.arch->frames.size());
        AppendRoundEndEventIfMissing(*g_sess.arch, tMs);
        g_sess.arch->durationMs = tMs;
        EnqueueRoundArchive(std::move(g_sess.arch));
        ResetRoundEndTailState();
        g_sess.initialSnapshotDone = false;
        g_sess.hasHumanPlayer = false;
        g_sess.clockAnchored = false;
        g_sess.mpPostRoundBlock = true;
    } else if (finalizeSpRoundAfterSample && g_sess.arch && g_sess.clockAnchored) {
        g_sess.lastRoundEndWallMs = GetTickCount64();
        RecLog("Round #%d ended in Standalone Career (bAlreadyEnded=%d SwatGameState=%u dur=%.1fs units=%zu frames=%zu)",
               g_sess.arch->roundNumber,
               curAlreadyEnded ? 1 : 0,
               static_cast<unsigned>(curGameState),
               tMs * 0.001f,
               g_sess.arch->units.size(),
               g_sess.arch->frames.size());
        AppendRoundEndEventIfMissing(*g_sess.arch, tMs);
        g_sess.arch->durationMs = tMs;
        EnqueueRoundArchive(std::move(g_sess.arch));
        ResetRoundEndTailState();
        g_sess.endedStandaloneLevel = level;
        g_sess.endedStandaloneGame = spEndGameObj;
        g_sess.endedStandaloneTs = (curLevelTsNow >= 0.0f) ? curLevelTsNow : g_sess.lastLevelTimeSec;
        g_sess.isPaused = false;
        g_sess.pauseStartQpc = 0;
        g_sess.initialSnapshotDone = false;
        g_sess.hasHumanPlayer = false;
        g_sess.clockAnchored = false;
        g_sess.lastSampleQpc = QpcNow();
    }
}

// ============================================================================
// Hooked ULevel::Tick & UObject::ProcessEvent
// ============================================================================
static void __attribute__((thiscall)) DetourLevelTick(ULevel* self, int32_t tickType, float deltaSeconds) {
    if (g_gameThreadId == 0) g_gameThreadId = GetCurrentThreadId();
    ResetSmCheckCounters();
    g_activeTaserCaptureDepth = 0;
    g_activeTaserVictim = nullptr;
    g_activeDoorRpcDepth = 0;
    g_activeDoorRpcPawn = nullptr;
    // Self-heal stuck g_inRecorder if an upstream UE2 SEH exception unwound past a prior recorder frame!
    if (g_inRecorder && g_inRecorderGuardEsp != 0) {
        volatile uint32_t stackMarker = 0;
        const uintptr_t curEsp = reinterpret_cast<uintptr_t>(&stackMarker);
        if (curEsp > g_inRecorderGuardEsp + 64u) {
            g_inRecorder = false;
            g_inRecorderGuardEsp = 0;
            RecLog("Warning: auto-healed g_inRecorder after upstream SEH unwind");
        }
    }
    ++g_levelTickSeq;
    if (g_origLevelTick) {
        g_origLevelTick(self, tickType, deltaSeconds);
    }
    ResetSmCheckCounters();
    g_activeTaserCaptureDepth = 0;
    g_activeTaserVictim = nullptr;
    g_activeDoorRpcDepth = 0;
    g_activeDoorRpcPawn = nullptr;
    if (g_recShuttingDown.load(std::memory_order_acquire)) return;
    if (g_inRecorder) return;
    if (self == g_sess.entryLevel) return;

    const int32_t bState = g_breakerState.load(std::memory_order_acquire);
    if (bState != kBreakerClosed) {
        const int64_t nowQpc = QpcNow();
        const int64_t untilQpc = g_breakerCooldownUntilQpc.load(std::memory_order_acquire);
        const bool mapChanged = (g_sess.level != nullptr && self != g_sess.level);
        const int64_t minElapsedUs = (bState == kBreakerTripped) ? 300000000LL : 2000000LL;
        int64_t lastFq = 0;
        {
            WinLockGuard lk(g_healthLock);
            lastFq = g_health.lastFaultQpc;
        }
        const bool canMapRecover = mapChanged && (lastFq == 0 || QpcUs(nowQpc - lastFq) >= minElapsedUs);
        if ((untilQpc > 0 && nowQpc >= untilQpc) || canMapRecover) {
            ++g_roundCacheEpoch;
            {
                WinLockGuard lk(g_healthLock);
                g_health.recentFaultQpcs.clear();
            }
            if (canMapRecover && bState == kBreakerTripped) {
                g_consecutiveTrips.store(1, std::memory_order_relaxed);
            }
            g_breakerCooldownUntilQpc.store(0, std::memory_order_release);
            g_breakerState.store(kBreakerClosed, std::memory_order_release);
            RecLog("BREAKER AUTO-RECOVERED (%s) -> resuming recording with fresh caches",
                   canMapRecover ? "map_change" : "cooldown_expired");
            AppendAlertLog("INFO", "BREAKER AUTO-RECOVERED (%s) -> resuming recording",
                           canMapRecover ? "map_change" : "cooldown_expired");
            SignalHealthWrite();
        } else {
            return;
        }
    }

    ++g_pendingProfTicks;

    // Check LevelInfo.bLevelChange on EVERY tick BEFORE the 32Hz sample gate so 128-tick servers
    // never skip the teardown tick between 32Hz samples and never leave stale pointers across LoadMap.
    if (g_sess.level != nullptr && self == g_sess.level && !g_sess.levelUnloaded && IsCurrentLevelChanging()) {
        WinLockGuard slk(g_sessionLock);
        if (g_recShuttingDown.load(std::memory_order_acquire)) return;
        if (g_sess.clockAnchored && g_sess.arch) {
            g_sess.arch->profTicks += g_pendingProfTicks;
        }
        g_pendingProfTicks = 0;
        volatile uint32_t guardMark = 0;
        g_inRecorderGuardEsp = reinterpret_cast<uintptr_t>(&guardMark);
        g_inRecorder = true;
        GuardedRun("ULevel::TickLevelChange", [&]() {
            FlushAndLatchLevelTeardown("LevelInfo.bLevelChange(fast)", true);
        });
        g_inRecorder = false;
        g_inRecorderGuardEsp = 0;
        return;
    }

    // Ultra-fast 128-tick entry gate BEFORE GuardedRun / DiscoverLevelActors / VirtualQuery / ResolveMapPackageName:
    // Non-sample ticks exit in ~20 ns with zero syscalls, zero heap allocations, and zero unlocked g_sess.arch reads!
    const int64_t nowQpc = QpcNow();
    bool dueFull = (g_sess.lastSampleQpc == 0 || (g_sess.level != nullptr && g_sess.level != self));
    bool dueFast = false;
    bool dueProjOnly = false;
    if (!dueFull) {
        if (g_sess.forceFinalSampleTick && g_sess.clockAnchored) {
            g_sess.forceFinalSampleTick = false;
            dueFull = true;
        }
        if (!g_sess.isPaused && g_sess.forceProjDiscoverTicks > 0 && g_sess.clockAnchored && g_sess.initialSnapshotDone) {
            // Immediately capture newly spawned high-speed GL/RPG projectiles & 1st-bounce TripleBaton splits (~128Hz)!
            g_sess.forceProjDiscoverTicks--;
            dueFull = true;
        }
        const double hz = static_cast<double>(std::max(2.0f, std::min(32.0f, g_cfg.sampleHz)));
        const int64_t periodUs = static_cast<int64_t>(1000000.0 / hz);
        // 2 ms phase-lock margin locks 100% cleanly onto exact 128-tick divisors (e.g. 4 ticks = 31.25ms @ 32Hz)
        const int64_t sampleGateUs = std::max<int64_t>(18000, periodUs - 2000);
        if (!dueFull && QpcUs(nowQpc - g_sess.lastSampleQpc) >= sampleGateUs) {
            dueFull = true;
        } else if (!dueFull && !g_sess.isPaused && g_sess.clockAnchored && g_sess.initialSnapshotDone) {
            if (g_cfg.sampleHz < 24.0f &&
                (g_sess.lastFastPollQpc == 0 || QpcUs(nowQpc - g_sess.lastFastPollQpc) >= 29250)) {
                dueFast = true;
            } else if (g_cfg.recordGadgets &&
                       (g_sess.fastProjBurstUntilQpc > nowQpc || g_hasFlyingProjHint.load(std::memory_order_relaxed))) {
                if (g_sess.lastFastPollQpc == 0 || QpcUs(nowQpc - g_sess.lastFastPollQpc) >= 7500) {
                    dueProjOnly = true;
                }
            }
        }
    }
    if (!dueFull && !dueFast && !dueProjOnly) return;

    WinLockGuard slk(g_sessionLock);
    if (g_recShuttingDown.load(std::memory_order_acquire)) return;
    if (g_sess.clockAnchored && g_sess.arch) {
        g_sess.arch->profTicks += g_pendingProfTicks;
    }
    g_pendingProfTicks = 0;
    volatile uint32_t guardMark = 0;
    g_inRecorderGuardEsp = reinterpret_cast<uintptr_t>(&guardMark);
    g_inRecorder = true;
    const int64_t tStart = nowQpc;
    if (dueFull) {
        GuardedRun("ULevel::Tick", [&]() {
            SampleWorldTick(self);
        });
    } else if (dueFast) {
        g_sess.lastFastPollQpc = nowQpc;
        GuardedRun("ULevel::TickFast", [&]() {
            ScopedReadableRegionCache fastReadCache;
            const int32_t fastTms = CurRoundMs();
            PollLiveDoorsFast(fastTms);
            PollLiveTrapsAndZonesFast(fastTms);
            PollActiveProjectilesFast(fastTms);
        });
    } else {
        g_sess.lastFastPollQpc = nowQpc;
        GuardedRun("ULevel::TickProj", [&]() {
            ScopedReadableRegionCache projReadCache;
            PollActiveProjectilesFast(CurRoundMs());
        });
    }
    if (g_sess.clockAnchored && g_sess.arch) {
        const int64_t elapsedUs = QpcUs(QpcNow() - tStart);
        g_sess.arch->profSamples++;
        g_sess.arch->profTotalUs += elapsedUs;
        if (elapsedUs > g_sess.arch->profMaxUs) g_sess.arch->profMaxUs = elapsedUs;
        if (elapsedUs > 500) g_sess.arch->profOver500Us++;
        if (elapsedUs > 1000) g_sess.arch->profOver1000Us++;
    }
    g_inRecorder = false;
    g_inRecorderGuardEsp = 0;
}

static std::string ClassifyProcedureRoeCode(const std::string& cn) {
    if (ContainsAsciiI(cn, "NoUnauthorizedUseOfDeadlyForce")) return "udf";
    if (ContainsAsciiI(cn, "NoUnauthorizedUseOfForce")) return "uof";
    if (ContainsAsciiI(cn, "NoHostageKilled")) return "hk";
    if (ContainsAsciiI(cn, "NoHostageIncapacitated")) return "hi";
    if (ContainsAsciiI(cn, "NoHostgeInjured") || ContainsAsciiI(cn, "NoHostageInjured")) return "hj";
    if (ContainsAsciiI(cn, "NoOfficerIncapacitated")) return "oi";
    if (ContainsAsciiI(cn, "NoOfficerInjured")) return "oj";
    if (ContainsAsciiI(cn, "NoOfficerTased")) return "ot";
    if (ContainsAsciiI(cn, "NoForcedArrest")) return "fa";
    return {};
}

static int RoeSeverityRank(const std::string& code) {
    if (code == "hk" || code == "oi" || code == "udf") return 5;
    if (code == "hi") return 4;
    if (code == "ot" || code == "ot_h" || code == "fa") return 3;
    if (code == "uof" || code == "hj" || code == "oj") return 2;
    return 1;
}

static bool IsSwatUnitById(const std::string& uid) {
    if (uid.empty() || !g_sess.arch) return false;
    auto it = g_sess.unitIdxById.find(uid);
    if (it != g_sess.unitIdxById.end() && it->second < g_sess.arch->units.size()) {
        const auto& u = g_sess.arch->units[it->second];
        return u.team == "swat" && u.role != "ai_ally";
    }
    return false;
}

static bool ResolveSwatAttackerPawn(
    AActor* raw, int32_t tMs,
    AActor*& outPawn, std::string& outUnitId, std::string& outWeapon,
    bool& outLessLethal, bool& outMelee) {
    outPawn = nullptr;
    outUnitId.clear();
    outWeapon.clear();
    outLessLethal = false;
    outMelee = false;
    if (!IsValidPtr(raw) || !g_fnGetClass) return false;

    AActor* cur = raw;
    for (int hop = 0; hop < 4 && IsValidPtr(cur); ++hop) {
        UClass* cls = g_fnGetClass(reinterpret_cast<const UObject*>(cur));
        if (!IsValidPtr(cls)) break;
        const auto& co = GetClassOffsets(cls);
        if (co.isSwatPlayer || co.isSwatOfficer || co.isSniperPawn) {
            outPawn = cur;
            break;
        }
        if (co.isDeployedC2) {
            if (outWeapon.empty()) outWeapon = "C2 Charge";
            cur = (co.offC2DeployedBy >= 0) ? static_cast<AActor*>(ReadPtr(cur, co.offC2DeployedBy)) : nullptr;
            continue;
        }
        if (co.isProjectile) {
            if (co.isLessLethal) outLessLethal = true;
            if (outWeapon.empty()) outWeapon = FriendlyEquipmentName(reinterpret_cast<UObject*>(cur));
            AActor* next = (co.offInstigator >= 0) ? static_cast<AActor*>(ReadPtr(cur, co.offInstigator)) : nullptr;
            if (!IsValidPtr(next) && co.offOwner >= 0) next = static_cast<AActor*>(ReadPtr(cur, co.offOwner));
            cur = next;
            continue;
        }
        if (co.isController) {
            cur = (co.offControllerPawn >= 0) ? static_cast<AActor*>(ReadPtr(cur, co.offControllerPawn)) : nullptr;
            continue;
        }
        // Weapon or generic Actor owned by a Pawn
        if (co.isLessLethal) outLessLethal = true;
        if (outWeapon.empty() && !co.isSwatEnemy && !co.isSwatHostage) {
            outWeapon = FriendlyEquipmentName(reinterpret_cast<UObject*>(cur));
        }
        AActor* next = (co.offInstigator >= 0) ? static_cast<AActor*>(ReadPtr(cur, co.offInstigator)) : nullptr;
        if (!IsValidPtr(next) && co.offOwner >= 0) next = static_cast<AActor*>(ReadPtr(cur, co.offOwner));
        if (next == cur) break;
        cur = next;
    }

    if (!IsValidPtr(outPawn)) return false;
    outUnitId = LookupActorUnitId(outPawn);
    if (!IsSwatUnitById(outUnitId)) return false;

    // Check recent melee swing by this officer within 450ms
    for (auto it = g_sess.recentMelees.rbegin(); it != g_sess.recentMelees.rend(); ++it) {
        if (tMs - it->tMs > 450) break;
        if (it->attackerId == outUnitId) {
            outMelee = true;
            if (outWeapon.empty()) outWeapon = it->weapon;
            if (it->isMeleeTaser) outLessLethal = true;
            break;
        }
    }

    // Inspect active weapon for weapon name & lethal vs less-lethal classification
    UClass* pcls = g_fnGetClass(reinterpret_cast<const UObject*>(outPawn));
    if (IsValidPtr(pcls)) {
        const auto& pco = GetClassOffsets(pcls);
        void* actItem = nullptr;
        if (pco.isSniperPawn && pco.offSniperRifle >= 0) {
            actItem = ReadPtr(outPawn, pco.offSniperRifle);
        } else if (pco.fnGetActiveItem) {
            CallPtrUFunc(reinterpret_cast<UObject*>(outPawn), pco.fnGetActiveItem, actItem);
        }
        if (IsValidPtr(actItem)) {
            UClass* wcls = g_fnGetClass(static_cast<const UObject*>(actItem));
            if (IsValidPtr(wcls)) {
                const auto& wco = GetClassOffsets(wcls);
                if (outWeapon.empty()) outWeapon = FriendlyEquipmentName(static_cast<UObject*>(actItem));
                if (!outMelee && wco.offMeleeingStatus >= 0 && ReadByte(actItem, wco.offMeleeingStatus) > 0) {
                    outMelee = true;
                }
                if (!outLessLethal && wco.isLessLethal) outLessLethal = true;
            }
        }
    }
    return true;
}

static bool ReadPawnCompliantOrArrested(AActor* pawn, const ClassOffsets& co, bool& outCompliant, bool& outArrested) {
    outCompliant = false;
    outArrested = false;
    if (!IsValidPtr(pawn)) return false;
    UObject* uobj = reinterpret_cast<UObject*>(pawn);
    if (co.offIsCompliant >= 0 && co.maskIsCompliant) {
        outCompliant = ReadBoolProp(pawn, co.offIsCompliant, co.maskIsCompliant);
    }
    if (!outCompliant && co.fnIsCompliant) {
        bool b = false;
        if (CallBoolUFunc(uobj, co.fnIsCompliant, b)) outCompliant = b;
    }
    if (co.offArrested >= 0 && co.maskArrested) {
        outArrested = ReadBoolProp(pawn, co.offArrested, co.maskArrested);
    }
    if (!outArrested && co.fnIsArrested) {
        bool b = false;
        if (CallBoolUFunc(uobj, co.fnIsArrested, b)) outArrested = b;
    }
    return outCompliant || outArrested;
}

static void EmitRoeViolation(
    const std::string& actorId, const std::string& targetId,
    const std::string& code, const std::string& weaponName, bool isMelee,
    float ax, float ay, float az, float tx, float ty, float tz, bool hasTargetLoc,
    int32_t tMs) {
    if (!g_sess.arch || !g_sess.arch->isCoop || actorId.empty() || code.empty()) return;

    // Deduplicate & upgrade within 450ms (e.g. PawnDamaged -> PawnDied -> TriggerPenaltyMessage on the same shot)
    auto& evs = g_sess.arch->events;
    const int newRank = RoeSeverityRank(code);
    for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
        if (tMs - it->tMs > 450) break;
        if (it->type != "roe_violation" || it->actorId != actorId) continue;
        const bool sameOrOpenTarget =
            (it->targetId == targetId) || it->targetId.empty() || targetId.empty();
        if (!sameOrOpenTarget) continue;
        if (newRank > RoeSeverityRank(it->gadget)) {
            it->gadget = code;
        }
        if (it->targetId.empty() && !targetId.empty()) {
            it->targetId = targetId;
            if (hasTargetLoc) {
                it->tx = tx; it->ty = ty; it->tz = tz; it->hasEnd = true;
            }
        }
        if (it->weapon.empty() && !weaponName.empty()) it->weapon = weaponName;
        if (isMelee && it->text.empty()) it->text = "melee";
        return;
    }

    ReplayEvent ev{};
    ev.tMs = tMs;
    ev.type = "roe_violation";
    ev.actorId = actorId;
    ev.targetId = targetId;
    ev.gadget = code;
    ev.weapon = weaponName;
    if (isMelee) ev.text = "melee";
    ev.x = std::isfinite(ax) ? ax : 0.0f;
    ev.y = std::isfinite(ay) ? ay : 0.0f;
    ev.z = std::isfinite(az) ? az : 0.0f;
    if (hasTargetLoc && std::isfinite(tx) && std::isfinite(ty)) {
        ev.tx = tx; ev.ty = ty; ev.tz = std::isfinite(tz) ? tz : ev.z;
        ev.hasEnd = true;
    }
    evs.push_back(std::move(ev));
}

// Attribute the offending SWAT officer / weapon / melee flag for an authoritative SwatProcedures ROE delta!
static bool AttributeRoeOffender(
    AActor* victim, const std::string& victimId, const std::string& roeCode,
    float vx, float vy, float vz, bool hasVLoc, int32_t tMs,
    std::string& outActorId, std::string& outWeapon, bool& outIsMelee,
    float& outAx, float& outAy, float& outAz,
    bool allowSpFallback = true, bool checkSuspectCloser = false) {
    outActorId.clear();
    outWeapon.clear();
    outIsMelee = false;
    outAx = outAy = outAz = 0.0f;
    if (!g_sess.arch) return false;

    const auto& evs = g_sess.arch->events;
    auto isSwatOrSniper = [](const std::string& uid) -> bool {
        return !uid.empty() && (IsSwatUnitById(uid) || uid[0] == 'S');
    };

    auto fillActorPos = [&](const std::string& uid) {
        auto it = g_sess.unitLast.find(uid);
        if (it != g_sess.unitLast.end() && it->second.hasSample) {
            outAx = it->second.x; outAy = it->second.y; outAz = it->second.z;
            if (outWeapon.empty()) outWeapon = it->second.weapon;
        }
    };

    auto segDist2D = [](float px, float py, float ax, float ay, float bx, float by) -> float {
        const float dx = bx - ax, dy = by - ay;
        const float l2 = dx * dx + dy * dy;
        float u = (l2 > 1.0f) ? (((px - ax) * dx + (py - ay) * dy) / l2) : 0.0f;
        u = std::max(0.0f, std::min(1.0f, u));
        return std::hypot(px - (ax + dx * u), py - (ay + dy * u));
    };

    auto eventDistToVictim = [&](const ReplayEvent& ev, bool isShot) -> float {
        if (!hasVLoc) return static_cast<float>(tMs - ev.tMs);
        if (isShot && ev.bulletPath.size() >= 2) {
            // Check EVERY consecutive ricochet/penetration segment in bpath!
            float minD = 1e8f;
            for (size_t k = 0; k + 1 < ev.bulletPath.size(); ++k) {
                const float d = segDist2D(vx, vy, ev.bulletPath[k].x, ev.bulletPath[k].y,
                                          ev.bulletPath[k + 1].x, ev.bulletPath[k + 1].y);
                if (d < minD) minD = d;
            }
            const float zPen = (std::fabs(vz - ev.z) > 160.0f && (ev.actorId.empty() || ev.actorId[0] != 'S')) ? 400.0f : 0.0f;
            return minD + zPen + static_cast<float>(tMs - ev.tMs) * 0.02f;
        }
        if (isShot && ev.hasEnd) {
            const float segD = segDist2D(vx, vy, ev.x, ev.y, ev.tx, ev.ty);
            const float zPen = (std::fabs(vz - ev.z) > 160.0f && (ev.actorId.empty() || ev.actorId[0] != 'S')) ? 400.0f : 0.0f;
            return segD + zPen + static_cast<float>(tMs - ev.tMs) * 0.02f;
        }
        const float d = std::hypot(vx - ev.x, vy - ev.y);
        return d + static_cast<float>(tMs - ev.tMs) * 0.05f;
    };

    // 1. Forced arrest ("fa"): match most recent arrest event within 1800ms
    if (roeCode == "fa") {
        for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
            if (tMs - it->tMs > 1800) break;
            if (it->type == "arrest" && isSwatOrSniper(it->actorId)) {
                outActorId = it->actorId;
                outAx = it->x; outAy = it->y; outAz = it->z;
                return true;
            }
        }
    }

    // 2. Taser infraction ("ot" / "ot_h"): match most recent taser / melee_taser event within 1500ms
    if (roeCode == "ot" || roeCode == "ot_h") {
        for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
            if (tMs - it->tMs > 1500) break;
            if ((it->type == "taser" || it->type == "melee_taser") && isSwatOrSniper(it->actorId)) {
                outActorId = it->actorId;
                outWeapon = it->weapon.empty() ? "Taser" : it->weapon;
                outIsMelee = (it->type == "melee_taser");
                outAx = it->x; outAy = it->y; outAz = it->z;
                return true;
            }
        }
    }

    // 3. Direct melee_hit match against this victim within 1400ms
    if (!victimId.empty()) {
        for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
            if (tMs - it->tMs > 1400) break;
            if ((it->type == "melee_hit" || it->type == "melee_taser") &&
                it->targetId == victimId && isSwatOrSniper(it->actorId)) {
                outActorId = it->actorId;
                outWeapon = it->weapon;
                outIsMelee = true;
                outAx = it->x; outAy = it->y; outAz = it->z;
                return true;
            }
        }
    }

    // 4. Recent gunshot / GL / C2 / grenade event closest to victim (within 1800ms)
    float bestScore = 1e9f;
    float bestSuspectScore = 1e9f;
    const ReplayEvent* bestEv = nullptr;
    for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
        if (tMs - it->tMs > 1800) break;
        if (it->actorId == victimId) continue;
        const bool isShot = (it->type == "fire" || it->type == "gl_fire" || it->type == "taser");
        const bool isBlast = (it->type == "door_breach" && it->gadget == "c2") ||
                             (it->type == "grenade_detonate") || (it->type == "prop_explode");
        const bool isSuspectMelee = checkSuspectCloser && (it->type == "melee_hit" || it->type == "melee_taser") &&
                                    !isSwatOrSniper(it->actorId);
        if (!isShot && !isBlast && !isSuspectMelee) continue;
        const float score = eventDistToVictim(*it, isShot);
        if (isSwatOrSniper(it->actorId)) {
            if (score < bestScore) {
                bestScore = score;
                bestEv = &(*it);
            }
        } else if (checkSuspectCloser && !it->actorId.empty()) {
            if (score < bestSuspectScore) bestSuspectScore = score;
        }
    }
    // For Procedure_AllCiviliansUnharmed / NoCiviliansInjured (which also trigger when a SUSPECT shoots a hostage!),
    // never blame SWAT when a suspect shot/blasted closer to the hostage or no SWAT shot came near!
    if (checkSuspectCloser && bestSuspectScore < bestScore && bestSuspectScore <= 420.0f) {
        return false;
    }
    if (bestEv && (!hasVLoc || bestScore <= 420.0f)) {
        outActorId = bestEv->actorId;
        outWeapon = bestEv->weapon;
        if (outWeapon.empty() && bestEv->gadget == "c2") outWeapon = "C2";
        outAx = bestEv->x; outAy = bestEv->y; outAz = bestEv->z;
        fillActorPos(outActorId);
        return true;
    }

    // 5. Standalone Career fallback: SwatProcedures ONLY penalizes SwatPlayer (disabled for AllCiviliansUnharmed/NoCiviliansInjured!)
    if (allowSpFallback && g_sess.lastNetMode == 0) {
        for (const auto& u : g_sess.arch->units) {
            if (u.role == "player" && IsSwatUnitById(u.id)) {
                outActorId = u.id;
                fillActorPos(outActorId);
                return true;
            }
        }
    }
    (void)victim;
    return false;
}

static void PollSwatProceduresRoe(AActor* levelInfo, const ClassOffsets& lco, int32_t tMs, bool seedOnly) {
    if (!g_sess.arch || !g_sess.arch->isCoop || !IsValidPtr(levelInfo) || !g_fnGetClass) return;

    UObject* repo = nullptr;
    if (lco.offGame >= 0) {
        UObject* game = static_cast<UObject*>(ReadPtr(levelInfo, lco.offGame));
        if (IsValidPtr(game)) {
            UClass* gcls = g_fnGetClass(game);
            if (IsValidPtr(gcls)) {
                const auto& gco = GetClassOffsets(gcls);
                if (gco.offRepo >= 0) repo = static_cast<UObject*>(ReadPtr(game, gco.offRepo));
            }
        }
    }
    if (!IsValidPtr(repo) && lco.offLevelRepo >= 0) {
        repo = static_cast<UObject*>(ReadPtr(levelInfo, lco.offLevelRepo));
    }
    if (!IsValidPtr(repo)) return;

    UClass* rcls = g_fnGetClass(repo);
    if (!IsValidPtr(rcls)) return;
    const auto& rco = GetClassOffsets(rcls);
    if (rco.offRepoProcedures < 0) return;

    UObject* procsHolder = static_cast<UObject*>(ReadPtr(repo, rco.offRepoProcedures));
    if (!IsValidPtr(procsHolder)) return;
    UClass* phCls = g_fnGetClass(procsHolder);
    if (!IsValidPtr(phCls)) return;
    const auto& phCo = GetClassOffsets(phCls);
    if (phCo.offProceduresList < 0) return;

    void* pData = ReadPtr(procsHolder, phCo.offProceduresList);
    const int32_t pCount = ReadInt32(procsHolder, phCo.offProceduresList + 4);
    if (!IsValidPtr(pData) || pCount <= 0 || pCount > 128) return;
    UObject** procPtrs = static_cast<UObject**>(pData);
    if (!IsReadableRange(procPtrs, static_cast<size_t>(pCount) * sizeof(UObject*))) return;

    bool hasDedicatedHostageInjured = false;
    bool hasAllCiviliansUnharmed = false;
    int32_t roeProcCount = 0;
    for (int32_t i = 0; i < pCount; ++i) {
        UObject* p = procPtrs[i];
        if (!IsValidPtr(p)) continue;
        UClass* pcls = g_fnGetClass(p);
        if (!IsValidPtr(pcls)) continue;
        const auto& pc = GetClassOffsets(pcls);
        if (!pc.procRoeCode.empty()) ++roeProcCount;
        if (pc.procRoeCode == "hj") hasDedicatedHostageInjured = true;
        else if (pc.procRoeCode == "hj_allciv") hasAllCiviliansUnharmed = true;
    }
    if (seedOnly) {
        RecLog("SwatProcedures ROE poller initialized: total=%d active_roe=%d", pCount, roeProcCount);
    }

    for (int32_t i = 0; i < pCount; ++i) {
        UObject* proc = procPtrs[i];
        if (!IsValidPtr(proc)) continue;
        UClass* pcls = g_fnGetClass(proc);
        if (!IsValidPtr(pcls)) continue;
        const auto& pco = GetClassOffsets(pcls);
        if (pco.procRoeCode.empty()) continue;

        // A. Victim-array Procedures (udf / uof / hk / hi / hj / hj_allciv / oi / oj)
        if (pco.offProcArr >= 0) {
            if (pco.procRoeCode == "hj_allciv" && hasDedicatedHostageInjured) continue;
            const std::string emitCode = (pco.procRoeCode == "hj_allciv") ? "hj" : pco.procRoeCode;
            void* vData = ReadPtr(proc, pco.offProcArr);
            const int32_t vCount = ReadInt32(proc, pco.offProcArr + 4);
            if (vCount > 0 && vCount <= 256 && IsValidPtr(vData) &&
                IsReadableRange(vData, static_cast<size_t>(vCount) * sizeof(AActor*))) {
                auto& seen = g_sess.procSeenVictims[proc];
                AActor** vptrs = static_cast<AActor**>(vData);
                for (int32_t k = 0; k < vCount; ++k) {
                    AActor* v = vptrs[k];
                    if (!IsValidPtr(v) || !IsReadableRange(v, 0x28)) continue;
                    const uint64_t vKey = PackActorIdentity(v, ReadInt32(v, 0x20));
                    if (seen.find(vKey) != seen.end()) continue;
                    seen.insert(vKey);
                    if (seedOnly) continue;

                    std::string vid = LookupActorUnitId(v);
                    float vx = 0.0f, vy = 0.0f, vz = 0.0f;
                    bool hasVLoc = false;
                    std::string finalEmitCode = emitCode;
                    UClass* vcls = g_fnGetClass(reinterpret_cast<const UObject*>(v));
                    if (IsValidPtr(vcls)) {
                        const auto& vco = GetClassOffsets(vcls);
                        // FRTE2 Procedure_NoHostgeInjured adds injured SwatPlayers into InjuredHostages!
                        // Remap non-hostage victims to "oj" (if SWAT) or skip so teammates never log as Hostage Injured!
                        if (finalEmitCode == "hj" && !vco.isSwatHostage) {
                            if (vco.isSwatPlayer || vco.isSwatOfficer) finalEmitCode = "oj";
                            else continue;
                        }
                        const FVector vl = ReadVec(v, vco.offLoc);
                        if (std::isfinite(vl.X) && std::isfinite(vl.Y)) {
                            vx = vl.X; vy = vl.Y; vz = std::isfinite(vl.Z) ? vl.Z : 0.0f;
                            hasVLoc = true;
                        }
                    }
                    const bool isUnfilteredCivProc = (pco.procRoeCode == "hj_allciv");
                    std::string atkId, wep;
                    bool isMel = false;
                    float ax = 0.0f, ay = 0.0f, az = 0.0f;
                    if (AttributeRoeOffender(v, vid, finalEmitCode, vx, vy, vz, hasVLoc, tMs,
                                             atkId, wep, isMel, ax, ay, az,
                                             !isUnfilteredCivProc, isUnfilteredCivProc)) {
                        EmitRoeViolation(atkId, vid, finalEmitCode, wep, isMel,
                                         ax, ay, az, vx, vy, vz, hasVLoc, tMs);
                    }
                }
            }
            continue;
        }

        // B. Counter-based Procedures (Procedure_NoOfficerTased -> "ot"/"ot_h", Procedure_NoForcedArrest -> "fa")
        if (pco.offProcNumInf >= 0) {
            const int32_t curCnt = ReadInt32(proc, pco.offProcNumInf);
            auto it = g_sess.procPrevInfCount.find(proc);
            if (it == g_sess.procPrevInfCount.end()) {
                g_sess.procPrevInfCount[proc] = curCnt;
                continue;
            }
            const int32_t prevCnt = it->second;
            it->second = curCnt;
            if (!seedOnly && curCnt > prevCnt && curCnt - prevCnt <= 8) {
                std::string code = pco.procRoeCode;
                std::string vid;
                float vx = 0.0f, vy = 0.0f, vz = 0.0f;
                bool hasVLoc = false;
                if (code == "ot") {
                    // Distinguish hostage tased ("ot_h") vs officer tased ("ot") from live tased units!
                    for (const auto& ukv : g_sess.unitLast) {
                        const auto& uls = ukv.second;
                        if (!uls.hasSample) continue;
                        if ((uls.stunMask & (16u | 128u)) != 0) {
                            if (ukv.first[0] == 'H') {
                                code = "ot_h";
                                vid = ukv.first;
                                vx = uls.x; vy = uls.y; vz = uls.z; hasVLoc = true;
                                break;
                            } else if (IsSwatUnitById(ukv.first) && vid.empty()) {
                                vid = ukv.first;
                                vx = uls.x; vy = uls.y; vz = uls.z; hasVLoc = true;
                            }
                        }
                    }
                } else if (code == "fa") {
                    const auto& evs = g_sess.arch->events;
                    for (auto eit = evs.rbegin(); eit != evs.rend(); ++eit) {
                        if (tMs - eit->tMs > 1800) break;
                        if (eit->type == "arrest" && !eit->targetId.empty()) {
                            vid = eit->targetId;
                            auto uit = g_sess.unitLast.find(vid);
                            if (uit != g_sess.unitLast.end() && uit->second.hasSample) {
                                vx = uit->second.x; vy = uit->second.y; vz = uit->second.z; hasVLoc = true;
                            }
                            break;
                        }
                    }
                }
                std::string atkId, wep;
                bool isMel = false;
                float ax = 0.0f, ay = 0.0f, az = 0.0f;
                if (AttributeRoeOffender(nullptr, vid, code, vx, vy, vz, hasVLoc, tMs,
                                         atkId, wep, isMel, ax, ay, az)) {
                    EmitRoeViolation(atkId, vid, code, wep, isMel,
                                     ax, ay, az, vx, vy, vz, hasVLoc, tMs);
                }
            }
            continue;
        }

        // C. Vanilla/TSS Procedure_NoCiviliansInjured fallback (only when neither array hostage-injured procedure exists)
        if (pco.procRoeCode == "hj_civ" && !hasDedicatedHostageInjured && !hasAllCiviliansUnharmed &&
            pco.offProcAnyoneDmg >= 0 && pco.maskProcAnyoneDmg) {
            const bool curDmg = ReadBoolProp(proc, pco.offProcAnyoneDmg, pco.maskProcAnyoneDmg);
            auto it = g_sess.procPrevFlag.find(proc);
            if (it == g_sess.procPrevFlag.end()) {
                g_sess.procPrevFlag[proc] = curDmg;
                continue;
            }
            const bool prevDmg = it->second;
            it->second = curDmg;
            if (!seedOnly && !prevDmg && curDmg) {
                std::string atkId, wep;
                bool isMel = false;
                float ax = 0.0f, ay = 0.0f, az = 0.0f;
                if (AttributeRoeOffender(nullptr, "", "hj", 0.0f, 0.0f, 0.0f, false, tMs,
                                         atkId, wep, isMel, ax, ay, az, false, true)) {
                    EmitRoeViolation(atkId, "", "hj", wep, isMel,
                                     ax, ay, az, 0.0f, 0.0f, 0.0f, false, tMs);
                }
            }
        }
    }
}

static void EmitOfficerShout(AActor* officer, AActor* targetPawn, bool gunHint, int32_t tMs) {
    if (!g_sess.arch || !g_sess.arch->isCoop || !IsValidPtr(officer) || !g_fnGetClass) return;
    UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(officer));
    if (!IsValidPtr(ocls)) return;
    const auto& oco = GetClassOffsets(ocls);
    if (!oco.isSwatPlayer && !oco.isSwatOfficer) return;

    const std::string actorId = LookupActorUnitId(officer);
    if (!IsSwatUnitById(actorId)) return;

    std::string targetId;
    bool targetArmed = gunHint;
    if (IsValidPtr(targetPawn)) {
        targetId = LookupActorUnitId(targetPawn);
        UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(targetPawn));
        if (IsValidPtr(tcls)) {
            const auto& tco = GetClassOffsets(tcls);
            if (!targetArmed && tco.fnHasFiredWeapon) {
                bool hf = false;
                if (CallBoolUFunc(reinterpret_cast<UObject*>(targetPawn), tco.fnHasFiredWeapon, hf) && hf) {
                    targetArmed = true;
                }
            }
        }
    }

    auto& evs = g_sess.arch->events;
    // If this officer just shouted within 1100ms, backfill target / gun-comply instead of emitting a duplicate!
    if (!targetId.empty() || targetArmed) {
        for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
            if (tMs - it->tMs > 1100) break;
            if (it->type == "shout" && it->actorId == actorId) {
                if (!targetId.empty() && it->targetId.empty()) it->targetId = targetId;
                if (targetArmed) it->gadget = "comply_gun";
                return;
            }
        }
    }

    int32_t& lastMs = g_sess.lastShoutMs[actorId];
    if (lastMs > 0 && (tMs - lastMs) < 450) return;
    lastMs = tMs;

    const FVector loc = ReadVec(officer, oco.offLoc);
    if (!std::isfinite(loc.X) || !std::isfinite(loc.Y)) return;
    const FRotator rot = ReadRot(officer, oco.offRot);
    float yawDeg = static_cast<float>(rot.Yaw & 65535) * (360.0f / 65536.0f);
    // Prefer Controller->Rotation.Yaw for human players so shout wave arcs follow true aim during big lean / free-look!
    if (oco.isSwatPlayer && oco.offController >= 0) {
        AActor* ctrl = static_cast<AActor*>(ReadPtr(officer, oco.offController));
        if (IsValidPtr(ctrl)) {
            UClass* ccls = g_fnGetClass(reinterpret_cast<const UObject*>(ctrl));
            if (IsValidPtr(ccls)) {
                const auto& cco = GetClassOffsets(ccls);
                if (cco.offRot >= 0) {
                    const FRotator crot = ReadRot(ctrl, cco.offRot);
                    yawDeg = static_cast<float>(crot.Yaw & 65535) * (360.0f / 65536.0f);
                }
            }
        }
    }

    ReplayEvent ev{};
    ev.tMs = tMs;
    ev.type = "shout";
    ev.actorId = actorId;
    ev.targetId = targetId;
    ev.gadget = targetArmed ? "comply_gun" : "comply";
    ev.x = loc.X; ev.y = loc.Y; ev.z = std::isfinite(loc.Z) ? loc.Z : 0.0f;
    ev.yawDeg = yawDeg;
    ev.hasYaw = true;
    evs.push_back(std::move(ev));
}

static bool ResolveAnyAttackerPawn(
    AActor* raw, AActor*& outPawn, std::string& outUnitId, std::string& outWeapon,
    float& outX, float& outY, float& outZ, bool& outHasLoc) {
    outPawn = nullptr;
    outUnitId.clear();
    outWeapon.clear();
    outX = outY = outZ = 0.0f;
    outHasLoc = false;
    if (!IsValidPtr(raw) || !g_fnGetClass) return false;

    AActor* cur = raw;
    for (int hop = 0; hop < 4 && IsValidPtr(cur); ++hop) {
        UClass* cls = g_fnGetClass(reinterpret_cast<const UObject*>(cur));
        if (!IsValidPtr(cls)) break;
        const auto& co = GetClassOffsets(cls);
        if (co.isSwatPlayer || co.isSwatOfficer || co.isSwatEnemy || co.isSniperPawn) {
            outPawn = cur;
            break;
        }
        if (co.isController) {
            cur = (co.offControllerPawn >= 0) ? static_cast<AActor*>(ReadPtr(cur, co.offControllerPawn)) : nullptr;
            continue;
        }
        if (outWeapon.empty() && !co.isSwatHostage) {
            outWeapon = FriendlyEquipmentName(reinterpret_cast<UObject*>(cur));
        }
        AActor* next = (co.offInstigator >= 0) ? static_cast<AActor*>(ReadPtr(cur, co.offInstigator)) : nullptr;
        if (!IsValidPtr(next) && co.offOwner >= 0) next = static_cast<AActor*>(ReadPtr(cur, co.offOwner));
        if (next == cur) break;
        cur = next;
    }
    if (!IsValidPtr(outPawn)) return false;
    outUnitId = LookupActorUnitId(outPawn);
    if (outUnitId.empty()) return false;
    UClass* pcls = g_fnGetClass(reinterpret_cast<const UObject*>(outPawn));
    if (IsValidPtr(pcls)) {
        const auto& pco = GetClassOffsets(pcls);
        const FVector ploc = ReadVec(outPawn, pco.offLoc);
        if (std::isfinite(ploc.X) && std::isfinite(ploc.Y)) {
            outX = ploc.X; outY = ploc.Y; outZ = std::isfinite(ploc.Z) ? ploc.Z : 0.0f;
            outHasLoc = true;
        }
        if (outWeapon.empty()) {
            void* actItem = nullptr;
            if (pco.fnGetActiveItem && CallPtrUFunc(reinterpret_cast<UObject*>(outPawn), pco.fnGetActiveItem, actItem) && IsValidPtr(actItem)) {
                outWeapon = FriendlyEquipmentName(static_cast<UObject*>(actItem));
            }
        }
    }
    return true;
}

struct PendingTraceFire {
    bool active = false;
    bool isTaser = false;
    bool checkFrCancel = false;
    UObject* wepObj = nullptr;
    AActor* owner = nullptr;
    std::string actorId;
    std::string wepName;
    std::string effGadget;
    FVector loc{};
    float yawDeg = 0.0f;
    int32_t tMs = 0;
    int64_t qpcBefore = 0;
    int preProbeCount = 0;
    TaserProbeSnap preProbes[kMaxTaserProbeSnaps]{};
};

struct PendingDoorRpcSnap {
    bool active = false;
    AActor* pawn = nullptr;
    std::string actorId;
    int32_t tMs = 0;
    struct DoorPre {
        AActor* ptr = nullptr;
        int32_t nameIdx = -1;
        uint8_t curPos = 0, pendPos = 0, desPos = 0;
    };
    DoorPre nearDoors[8]{};
    int nearCount = 0;
};

// 512-entry direct-mapped L1 cache: FName::Index -> PeHookId (eliminates ~99.95% of GuardedRun/setjmp/SafeGetNameW/_wcsicmp
// on 50,000+ ProcessEvent calls/sec — UE2 FName indices are immutable for process lifetime!).
enum class PeHookId : uint8_t {
    Ignore = 0,
    TraceFire,
    DoorRpc,
    DoorRpcSubcall,
    LevelTeardown,
    Destroyed,
    RoundEnd,
    RoundRestart,
    ServerGiveOrRecv,
    Touch,
    Triggered,
    TrigEffect,
    ClientBroadcast,
    IssueComply,
    IssueComplyTo,
    ServerIssueComply,
    TrigComply,
    TrigComplyGun,
    TrigPenalty,
    BallisticFire,
    DoorBlasted,
    DoorBreached,
    Detonated,
    DestroyEv,
    OnUsed,
    VipReached,
    ItemGoalDone,
    ToolkitBegan,
    ToolkitStop,
    ToolkitDone,
    MeleeKey,
    ServerMelee,
    PickUpWepModel,
    ReactTased,
    ReactLessLethal,
    ReactTripleBaton,
    ReactDirectHit,
    ReactStingNade,
    ReactCSGas,
    ReactPepperSpray,
    TrapTrig,
    Execute,
};

struct PeNameCacheEntry {
    int32_t nameIdx = -1;
    PeHookId hookId = PeHookId::Ignore;
};

static PeNameCacheEntry g_peNameCache[512];

static void ClearPeNameCache() noexcept {
    for (auto& e : g_peNameCache) {
        e.nameIdx = -1;
        e.hookId = PeHookId::Ignore;
    }
}

static PeHookId ClassifyPeFunctionNameW(const wchar_t* fnW) noexcept {
    if (!fnW) return PeHookId::Ignore;
    const wchar_t c0 = fnW[0];
    switch (c0) {
        case L'T':
            if (_wcsicmp(fnW, L"TraceFire") == 0) return PeHookId::TraceFire;
            if (_wcsicmp(fnW, L"Touch") == 0) return PeHookId::Touch;
            if (_wcsicmp(fnW, L"Triggered") == 0) return PeHookId::Triggered;
            if (_wcsicmp(fnW, L"TriggerEffectEvent") == 0) return PeHookId::TrigEffect;
            if (_wcsicmp(fnW, L"TriggerComplySpeech") == 0) return PeHookId::TrigComply;
            if (_wcsicmp(fnW, L"TriggerComplyWithGunSpeech") == 0) return PeHookId::TrigComplyGun;
            if (_wcsicmp(fnW, L"TriggerPenaltyMessage") == 0) return PeHookId::TrigPenalty;
            return PeHookId::Ignore;
        case L'P':
            if (_wcsicmp(fnW, L"PullDoor") == 0 ||
                _wcsicmp(fnW, L"PartialDoorPush") == 0 ||
                _wcsicmp(fnW, L"PartialDoorPull") == 0) return PeHookId::DoorRpc;
            if (_wcsicmp(fnW, L"PreLevelChange") == 0 ||
                _wcsicmp(fnW, L"PreLevelChangeCleanup") == 0 ||
                _wcsicmp(fnW, L"ProcessServerTravel") == 0) return PeHookId::LevelTeardown;
            if (_wcsicmp(fnW, L"PickUpWeaponModel") == 0) return PeHookId::PickUpWepModel;
            if (_wcsicmp(fnW, L"PreQuickRoundRestart") == 0 ||
                _wcsicmp(fnW, L"PerformQuickRoundReset") == 0) return PeHookId::RoundRestart;
            return PeHookId::Ignore;
        case L'S':
            if (_wcsicmp(fnW, L"ServerIssueCompliance") == 0) return PeHookId::ServerIssueComply;
            if (_wcsicmp(fnW, L"ServerRequestMelee") == 0) return PeHookId::ServerMelee;
            if (_wcsicmp(fnW, L"ServerGiveItem") == 0) return PeHookId::ServerGiveOrRecv;
            if (_wcsicmp(fnW, L"SetPositionForMove") == 0) return PeHookId::DoorRpcSubcall;
            if (_wcsicmp(fnW, L"StartEndRoundSequence") == 0) return PeHookId::RoundEnd;
            return PeHookId::Ignore;
        case L'M':
            if (_wcsicmp(fnW, L"Moved") == 0) return PeHookId::DoorRpcSubcall;
            if (_wcsicmp(fnW, L"MissionEnded") == 0) return PeHookId::RoundEnd;
            return PeHookId::Ignore;
        case L'B':
            if (_wcsicmp(fnW, L"BallisticFire") == 0) return PeHookId::BallisticFire;
            if (_wcsicmp(fnW, L"Blasted") == 0) return PeHookId::DoorBlasted;
            if (_wcsicmp(fnW, L"Breached") == 0) return PeHookId::DoorBreached;
            return PeHookId::Ignore;
        case L'D':
            if (_wcsicmp(fnW, L"Detonated") == 0) return PeHookId::Detonated;
            if (_wcsicmp(fnW, L"DestroyEvidence") == 0) return PeHookId::DestroyEv;
            if (_wcsicmp(fnW, L"Destroyed") == 0) return PeHookId::Destroyed;
            return PeHookId::Ignore;
        case L'O':
            if (_wcsicmp(fnW, L"OnUsed") == 0) return PeHookId::OnUsed;
            if (_wcsicmp(fnW, L"OnVIPReachedGoal") == 0) return PeHookId::VipReached;
            if (_wcsicmp(fnW, L"OnUsingByToolkitBegan") == 0) return PeHookId::ToolkitBegan;
            if (_wcsicmp(fnW, L"OnUsingByToolkitInterrupted") == 0) return PeHookId::ToolkitStop;
            if (_wcsicmp(fnW, L"OnUsedByToolkit") == 0) return PeHookId::ToolkitDone;
            if (_wcsicmp(fnW, L"OnMeleeKeyFrame") == 0) return PeHookId::MeleeKey;
            if (_wcsicmp(fnW, L"OnTriggeredByDoor") == 0) return PeHookId::TrapTrig;
            if (_wcsicmp(fnW, L"OnMissionEnded") == 0 ||
                _wcsicmp(fnW, L"OnNetRoundFinished") == 0) return PeHookId::RoundEnd;
            if (_wcsicmp(fnW, L"OnMissionStarted") == 0) return PeHookId::RoundRestart;
            return PeHookId::Ignore;
        case L'I':
            if (_wcsicmp(fnW, L"ItemGoalAchieved") == 0) return PeHookId::ItemGoalDone;
            if (_wcsicmp(fnW, L"IssueCompliance") == 0) return PeHookId::IssueComply;
            if (_wcsicmp(fnW, L"IssueComplianceTo") == 0) return PeHookId::IssueComplyTo;
            return PeHookId::Ignore;
        case L'C':
            if (_wcsicmp(fnW, L"ClientBroadcastEffectEvent") == 0) return PeHookId::ClientBroadcast;
            if (_wcsicmp(fnW, L"ClientSentOrReceivedEquipment") == 0) return PeHookId::ServerGiveOrRecv;
            return PeHookId::Ignore;
        case L'G':
            if (_wcsicmp(fnW, L"GivenEquipmentFromPawn") == 0) return PeHookId::ServerGiveOrRecv;
            return PeHookId::Ignore;
        case L'N':
            if (_wcsicmp(fnW, L"NetRoundFinished") == 0) return PeHookId::RoundEnd;
            if (_wcsicmp(fnW, L"NetRoundStart") == 0) return PeHookId::RoundRestart;
            return PeHookId::Ignore;
        case L'R':
            if (_wcsicmp(fnW, L"ReactToBeingTased") == 0) return PeHookId::ReactTased;
            if (_wcsicmp(fnW, L"ReactToLessLeathalShotgun") == 0 ||
                _wcsicmp(fnW, L"ReactToLessLethalShotgun") == 0) return PeHookId::ReactLessLethal;
            if (_wcsicmp(fnW, L"ReactToGLTripleBaton") == 0) return PeHookId::ReactTripleBaton;
            if (_wcsicmp(fnW, L"ReactToGLDirectGrenadeHit") == 0) return PeHookId::ReactDirectHit;
            if (_wcsicmp(fnW, L"ReactToStingGrenade") == 0) return PeHookId::ReactStingNade;
            if (_wcsicmp(fnW, L"ReactToCSGas") == 0) return PeHookId::ReactCSGas;
            if (_wcsicmp(fnW, L"ReactToBeingPepperSprayed") == 0) return PeHookId::ReactPepperSpray;
            if (_wcsicmp(fnW, L"ReactToTriggered") == 0) return PeHookId::TrapTrig;
            return PeHookId::Ignore;
        case L'e':
        case L'E':
            if ((fnW[1] == L'x' || fnW[1] == L'X') && _wcsicmp(fnW, L"execute") == 0) return PeHookId::Execute;
            return PeHookId::Ignore;
        default:
            return PeHookId::Ignore;
    }
}

static __attribute__((noinline)) PeHookId ClassifyAndCachePeFunction(UFunction* fn, int32_t fnNameIdx) {
    PeHookId hid = PeHookId::Ignore;
    bool gotValidName = false;
    volatile uint32_t guardMark = 0;
    g_inRecorderGuardEsp = reinterpret_cast<uintptr_t>(&guardMark);
    g_inRecorder = true;
    const bool ok = GuardedRun("UObject::ProcessEventClassify", [&]() {
        const wchar_t* fnW = SafeGetNameW(reinterpret_cast<const UObject*>(fn));
        if (fnW && fnW[0] != 0) {
            gotValidName = true;
            hid = ClassifyPeFunctionNameW(fnW);
        }
    });
    g_inRecorder = false;
    g_inRecorderGuardEsp = 0;
    if (ok && gotValidName && fnNameIdx > 0) {
        auto& slot = g_peNameCache[static_cast<uint32_t>(fnNameIdx) & 511u];
        slot.nameIdx = fnNameIdx;
        slot.hookId = hid;
    }
    return hid;
}

static inline bool IsLifecyclePeHook(PeHookId hid) noexcept {
    return hid == PeHookId::LevelTeardown || hid == PeHookId::Destroyed ||
           hid == PeHookId::RoundEnd || hid == PeHookId::RoundRestart;
}

static void HandleProcessEventInstant(UObject* self, UFunction* fn, void* parms,
                                      PeHookId hookId,
                                      PendingTraceFire* outPendingTrace,
                                      PendingDoorRpcSnap* outPendingDoorRpc) {
    if (!IsValidPtr(self) || !IsValidPtr(fn) || !g_fnGetName || !g_fnGetClass) return;
    if (hookId == PeHookId::Ignore) return;

    const bool isLifecycle = IsLifecyclePeHook(hookId);
    if (!isLifecycle && !g_sess.arch) return;

    const bool isTraceFire = (hookId == PeHookId::TraceFire);
    const bool isTouch = (hookId == PeHookId::Touch);
    const bool isTriggered = (hookId == PeHookId::Triggered);
    const bool isTrigEffect = (hookId == PeHookId::TrigEffect);
    const bool isTrigComply = (hookId == PeHookId::TrigComply);
    const bool isTrigComplyGun = (hookId == PeHookId::TrigComplyGun);
    const bool isTrigPenalty = (hookId == PeHookId::TrigPenalty);
    const bool isClientBroadcast = (hookId == PeHookId::ClientBroadcast);
    const bool isServerGiveOrRecv = (hookId == PeHookId::ServerGiveOrRecv);
    const bool isBallisticFire = (hookId == PeHookId::BallisticFire);
    const bool isDoorBlasted = (hookId == PeHookId::DoorBlasted);
    const bool isDoorBreached = (hookId == PeHookId::DoorBreached);
    const bool isDetonated = (hookId == PeHookId::Detonated);
    const bool isDestroyEv = (hookId == PeHookId::DestroyEv);
    const bool isDestroyed = (hookId == PeHookId::Destroyed);
    const bool isOnUsed = (hookId == PeHookId::OnUsed);
    const bool isVipReached = (hookId == PeHookId::VipReached);
    const bool isItemGoalDone = (hookId == PeHookId::ItemGoalDone);
    const bool isIssueComply = (hookId == PeHookId::IssueComply);
    const bool isIssueComplyTo = (hookId == PeHookId::IssueComplyTo);
    const bool isServerIssueComply = (hookId == PeHookId::ServerIssueComply);
    const bool isToolkitBegan = (hookId == PeHookId::ToolkitBegan);
    const bool isToolkitStop = (hookId == PeHookId::ToolkitStop);
    const bool isToolkitDone = (hookId == PeHookId::ToolkitDone);
    const bool isMeleeKey = (hookId == PeHookId::MeleeKey);
    const bool isServerMelee = (hookId == PeHookId::ServerMelee);
    const bool isPickUpWepModel = (hookId == PeHookId::PickUpWepModel);
    const bool isDoorRpc = (hookId == PeHookId::DoorRpc);
    const bool isLevelTeardown = (hookId == PeHookId::LevelTeardown);
    const bool isDoorRpcSubcall = (hookId == PeHookId::DoorRpcSubcall && g_activeDoorRpcDepth > 0 && IsValidPtr(g_activeDoorRpcPawn));
    const bool isReactTased = (hookId == PeHookId::ReactTased);
    const bool isReactLessLethal = (hookId == PeHookId::ReactLessLethal);
    const bool isReactTripleBaton = (hookId == PeHookId::ReactTripleBaton);
    const bool isReactDirectHit = (hookId == PeHookId::ReactDirectHit);
    const bool isReactStingNade = (hookId == PeHookId::ReactStingNade);
    const bool isReactCSGas = (hookId == PeHookId::ReactCSGas);
    const bool isReactPepperSpray = (hookId == PeHookId::ReactPepperSpray);
    const bool isReactAnyNl = isReactLessLethal || isReactTripleBaton || isReactDirectHit || isReactStingNade || isReactCSGas || isReactPepperSpray;
    const bool isTrapTrig = (hookId == PeHookId::TrapTrig);
    const bool isExecute = (hookId == PeHookId::Execute);
    const bool isRoundEnd = (hookId == PeHookId::RoundEnd);
    const bool isRoundRestart = (hookId == PeHookId::RoundRestart);

    // Synchronous map-teardown flush BEFORE IsCurrentLevelChanging() so mid-round SwitchMap / LoadMap
    // saves the active round cleanly and silences all subsequent PreLevelChangeCleanup Destroy() noise!
    if (isLevelTeardown) {
        if (g_sess.arch || (g_sess.level && !g_sess.levelUnloaded)) {
            UClass* tdCls = g_fnGetClass(self);
            if (IsValidPtr(tdCls) &&
                (ClassInheritsNameI(tdCls, L"SwatRepo") ||
                 ClassInheritsNameI(tdCls, L"GameInfo") ||
                 ClassInheritsNameI(tdCls, L"GUIController"))) {
                const wchar_t* fnW = SafeGetNameW(reinterpret_cast<const UObject*>(fn));
                FlushAndLatchLevelTeardown(fnW ? WideToUtf8(std::wstring(fnW)).c_str() : "PreLevelChange", true);
            }
        }
        return;
    }

    if (isServerGiveOrRecv) {
        if (IsCurrentLevelChanging()) return;
        g_sess.forceInvRefresh = true;
        return;
    }

    if (hookId == PeHookId::DoorRpcSubcall && !isDoorRpcSubcall) return;

    if (IsCurrentLevelChanging()) return;

    UClass* objCls = g_fnGetClass(self);
    if (!IsValidPtr(objCls)) return;
    const int32_t tMs = CurRoundMs();

    // 0a. FRTE incremental/pull door RPC attribution (SwatGamePlayerController::PullDoor / PartialDoorPush / PartialDoorPull):
    //     FRTE calls Door.SetPositionForMove + Door.Moved directly without Door.Interact(Pawn), leaving LastInteractor stale/null.
    //     Capture BOTH synchronous ProcessEvent subcalls AND post-RPC DesiredPosition/PendingPosition diffs so even 5 officers
    //     stacked at the same door attribute 100% accurately to the exact player who triggered the RPC!
    if (isDoorRpc) {
        if (!outPendingDoorRpc) return;
        const auto& pco = GetClassOffsets(objCls);
        if (pco.isPlayerController && pco.offControllerPawn >= 0) {
            AActor* rpcPawn = static_cast<AActor*>(ReadPtr(self, pco.offControllerPawn));
            if (IsValidPtr(rpcPawn)) {
                const std::string aid = LookupActorUnitId(rpcPawn);
                if (!aid.empty()) {
                    outPendingDoorRpc->active = true;
                    outPendingDoorRpc->pawn = rpcPawn;
                    outPendingDoorRpc->actorId = aid;
                    outPendingDoorRpc->tMs = tMs;
                    auto uit = g_sess.unitLast.find(aid);
                    if (uit != g_sess.unitLast.end() && uit->second.hasSample) {
                        const float px = uit->second.x, py = uit->second.y, pz = uit->second.z;
                        for (const auto& dkv : g_sess.liveDoors) {
                            if (outPendingDoorRpc->nearCount >= 8) break;
                            const auto& ds = dkv.second;
                            if (!IsValidPtr(ds.actorPtr) || ds.detached || !IsReadableRange(ds.actorPtr, 0x28)) continue;
                            if (std::fabs(ds.z - pz) > 130.0f) continue;
                            if (std::hypot(ds.x - px, ds.y - py) > 185.0f) continue;
                            UClass* dcls = g_fnGetClass(reinterpret_cast<const UObject*>(ds.actorPtr));
                            if (!IsValidPtr(dcls)) continue;
                            const auto& dco = GetClassOffsets(dcls);
                            if (!dco.isDoor) continue;
                            auto& slot = outPendingDoorRpc->nearDoors[outPendingDoorRpc->nearCount++];
                            slot.ptr = ds.actorPtr;
                            slot.nameIdx = ReadInt32(ds.actorPtr, 0x20);
                            slot.curPos = (dco.offDoorCurPos >= 0) ? ReadByte(ds.actorPtr, dco.offDoorCurPos) : 0u;
                            slot.pendPos = (dco.offDoorPendPos >= 0) ? ReadByte(ds.actorPtr, dco.offDoorPendPos) : 0u;
                            slot.desPos = (dco.offDoorDesPos >= 0) ? ReadByte(ds.actorPtr, dco.offDoorDesPos) : 0u;
                        }
                    }
                }
            }
        }
        return;
    }
    if (isDoorRpcSubcall) {
        const auto& dco = GetClassOffsets(objCls);
        if (dco.isDoor) {
            AActor* doorActor = reinterpret_cast<AActor*>(self);
            const std::string aid = LookupActorUnitId(g_activeDoorRpcPawn);
            if (!aid.empty()) {
                g_sess.pendingDoorInteract[doorActor] = {tMs, ReadInt32(doorActor, 0x20), aid};
            }
        }
        return;
    }

    // 0b. Instant melee swing capture (AnimNotify_Melee -> HandheldEquipment::OnMeleeKeyFrame & MP ServerRequestMelee)
    //     Populates recentMelees BEFORE the post-tick victim scan so melee & melee-taser hits attribute on tick 0!
    if (isMeleeKey || isServerMelee) {
        AActor* wep = nullptr;
        AActor* attacker = nullptr;
        if (isMeleeKey) {
            wep = reinterpret_cast<AActor*>(self);
            const auto& wco = GetClassOffsets(objCls);
            if (wco.offOwner >= 0) attacker = static_cast<AActor*>(ReadPtr(wep, wco.offOwner));
        } else {
            attacker = reinterpret_cast<AActor*>(self);
            const auto& aco = GetClassOffsets(objCls);
            void* actItem = nullptr;
            if (aco.fnGetActiveItem && CallPtrUFunc(self, aco.fnGetActiveItem, actItem) && IsValidPtr(actItem)) {
                wep = static_cast<AActor*>(actItem);
            }
        }
        if (IsValidPtr(attacker) && IsValidPtr(wep)) {
            const std::string aid = LookupActorUnitId(attacker);
            if (!aid.empty()) {
                UClass* acls = g_fnGetClass(reinterpret_cast<const UObject*>(attacker));
                UClass* wcls = g_fnGetClass(reinterpret_cast<const UObject*>(wep));
                if (IsValidPtr(acls) && IsValidPtr(wcls)) {
                    const auto& aco = GetClassOffsets(acls);
                    const auto& wco = GetClassOffsets(wcls);
                    const FVector aloc = ReadVec(attacker, aco.offLoc);
                    if (std::isfinite(aloc.X) && std::isfinite(aloc.Y)) {
                        const FRotator arot = ReadRot(attacker, aco.offRot);
                        const float ayaw = static_cast<float>(arot.Yaw & 65535) * (360.0f / 65536.0f);
                        while (!g_sess.recentMelees.empty() && (tMs - g_sess.recentMelees.front().tMs) > 1500) {
                            g_sess.recentMelees.erase(g_sess.recentMelees.begin());
                        }
                        if (g_sess.recentMelees.size() < 32) {
                            g_sess.recentMelees.push_back({
                                tMs, aid, aloc.X, aloc.Y, aloc.Z, ayaw,
                                wco.isMeleeTaserEquip, FriendlyEquipmentName(reinterpret_cast<UObject*>(wep))
                            });
                        }
                    }
                }
            }
        }
        return;
    }

    // 0. Crash-safe synchronous flush in Single-Player Career BEFORE SWAT4X tears down PlayerController on window close/quit/level unload!
    if (isDestroyed) {
        if (g_sess.lastNetMode == 0 && ClassInheritsNameI(objCls, L"SwatGamePlayerController")) {
            if (g_sess.arch && g_sess.clockAnchored) {
                g_sess.arch->durationMs = tMs;
                if (g_sess.spEndTriggeredByProcEv) {
                    AppendRoundEndEventIfMissing(*g_sess.arch, tMs);
                }
                if (tMs >= static_cast<int32_t>(g_cfg.minRoundDurationSec * 1000.0f) &&
                    !g_sess.arch->units.empty() && g_sess.arch->frames.size() >= 2) {
                    RecLog("Flushing Standalone round on SwatGamePlayerController.Destroyed (map='%s' dur=%.1fs units=%zu frames=%zu)",
                           g_sess.arch->map.c_str(), tMs * 0.001f,
                           g_sess.arch->units.size(), g_sess.arch->frames.size());
                    WriteRoundJsonToDisk(*g_sess.arch);
                } else {
                    RecLog("Skipping trivial Standalone round on Controller.Destroyed (map='%s' dur=%.1fs units=%zu frames=%zu)",
                           g_sess.arch->map.c_str(), tMs * 0.001f,
                           g_sess.arch->units.size(), g_sess.arch->frames.size());
                }
                g_sess.endedStandaloneLevel = g_sess.level;
                g_sess.endedStandaloneGame = g_sess.lastGameInfo;
                g_sess.endedStandaloneTs = g_sess.lastLevelTimeSec;
                g_sess.arch.reset();
                ResetRoundEndTailState();
                g_sess.initialSnapshotDone = false;
                g_sess.clockAnchored = false;
                g_sess.hasHumanPlayer = false;
            } else if (g_sess.endedStandaloneLevel != nullptr) {
                // Old debriefing mission is tearing down (e.g. user clicked "Restart Mission" on same map!) -> allow new mission to record immediately!
                g_sess.endedStandaloneLevel = nullptr;
                g_sess.endedStandaloneGame = nullptr;
                g_sess.endedStandaloneTs = -1.0f;
            }
        }
        return;
    }

    auto readFirstParmActor = [&]() -> AActor* {
        if (!IsValidPtr(parms) || !IsReadableRange(parms, sizeof(void*))) return nullptr;
        AActor* p = *reinterpret_cast<AActor**>(parms);
        return IsValidPtr(p) ? p : nullptr;
    };

    // 1. Round boundary events on SwatGameInfo / GameMode / SwatRepo
    if (isRoundEnd || isRoundRestart) {
        if (ClassInheritsNameI(objCls, L"SwatGameInfo") ||
            ClassInheritsNameI(objCls, L"GameMode") ||
            ClassInheritsNameI(objCls, L"SwatRepo")) {
            const wchar_t* fnW = SafeGetNameW(reinterpret_cast<const UObject*>(fn));
            const std::string fnUtf8 = fnW ? WideToUtf8(std::wstring(fnW)) : std::string("round_boundary");
            if (isRoundEnd && g_sess.arch && g_sess.clockAnchored) {
                // Defer archival to SampleWorldTick() at the end of THIS tick so the deciding shot/death/defusal is NEVER dropped!
                if (g_sess.lastNetMode == 0) {
                    if (!g_sess.spEndTriggeredByProcEv) {
                        g_sess.spEndTriggeredByProcEv = true;
                        g_sess.forceFinalSampleTick = true;
                        RecLog("Round #%d SP end signaled via %s.%s -> scheduling final authoritative tick sample (dur=%.1fs)",
                               g_sess.arch->roundNumber, GetClassNameUtf8(objCls).c_str(),
                               fnUtf8.c_str(), tMs * 0.001f);
                    }
                } else {
                    const bool firstSignal = (!g_sess.mpEndTailTriggeredByProcEv && g_sess.mpEndTailStartQpc == 0);
                    g_sess.mpEndTailTriggeredByProcEv = true;
                    if (g_sess.mpEndTailStartQpc == 0) {
                        g_sess.mpEndTailStartQpc = QpcNow();
                    }
                    g_sess.forceFinalSampleTick = true;
                    if (firstSignal) {
                        RecLog("Round #%d MP post-end tail signaled via %s.%s (tail=%.1fs dur=%.1fs)",
                               g_sess.arch->roundNumber, GetClassNameUtf8(objCls).c_str(),
                               fnUtf8.c_str(),
                               kMpPostEndTailUs * 1e-6f, tMs * 0.001f);
                    }
                }
            } else if (isRoundRestart && g_sess.level && (!g_sess.arch || g_sess.clockAnchored || g_sess.mpPostRoundBlock)) {
                g_sess.endedStandaloneLevel = nullptr;
                g_sess.endedStandaloneGame = nullptr;
                g_sess.endedStandaloneTs = -1.0f;
                g_sess.mpPostRoundBlock = false;
                const bool isPreGcQuickReset = (fnW &&
                    (_wcsicmp(fnW, L"PreQuickRoundRestart") == 0 || _wcsicmp(fnW, L"PerformQuickRoundReset") == 0));
                if (isPreGcQuickReset) {
                    // Flush active round BEFORE UE2 runs obj garbage + InitializeGameMode, without prematurely
                    // calling BeginNewRound (which would collide with gamemode_reset and skip round numbers!).
                    if (g_sess.arch && g_sess.clockAnchored) {
                        g_sess.arch->durationMs = tMs;
                        if (g_sess.mpEndTailStartQpc != 0 || g_sess.spEndTriggeredByProcEv) {
                            AppendRoundEndEventIfMissing(*g_sess.arch, tMs);
                        }
                        RecLog("Round #%d flushed on %s (dur=%.1fs units=%zu frames=%zu)",
                               g_sess.arch->roundNumber, fnUtf8.c_str(),
                               tMs * 0.001f, g_sess.arch->units.size(), g_sess.arch->frames.size());
                        EnqueueRoundArchive(std::move(g_sess.arch));
                    } else {
                        g_sess.arch.reset();
                    }
                    ResetRoundEndTailState();
                    g_sess.initialSnapshotDone = false;
                    g_sess.hasHumanPlayer = false;
                    g_sess.clockAnchored = false;
                    g_sess.lastGameModePtr = nullptr;
                    g_sess.lastGameModeNameIdx = -1;
                    ++g_roundCacheEpoch;
                    ClearAllReflectionCaches();
                } else {
                    ActorArrayView av = DiscoverLevelActors(g_sess.level, g_sess.actorsArrayOff);
                    AActor* li = (av.data && av.count > 0) ? av.data[0] : nullptr;
                    BeginNewRound(g_sess.level, li, g_sess.mapName, "game_event_restart");
                }
            }
        }
        return;
    }

    if (!g_sess.arch || !g_sess.clockAnchored || g_sess.isPaused) return;

    // 1a. VIP & Smash&Grab Extraction Completion Events (deduplicated with VIPGoalBase/ItemGoalBase::Touch!)
    if (isVipReached && ClassInheritsNameI(objCls, L"GameMode")) {
        if (g_sess.vipExtractEmitted) return;
        AActor* trig = readFirstParmActor();
        std::string vipId = LookupActorUnitId(trig);
        if (vipId.empty()) {
            for (const auto& u : g_sess.arch->units) {
                if (u.vip) { vipId = u.id; break; }
            }
        }
        if (!vipId.empty()) {
            auto uit = g_sess.unitLast.find(vipId);
            if (uit != g_sess.unitLast.end() && uit->second.hasSample &&
                ((uit->second.flags & 1u) == 0 || (uit->second.flags & (4u | 8u)) != 0)) {
                return; // Dead, incapacitated, or arrested VIP cannot extract
            }
        }
        g_sess.vipExtractEmitted = true;
        ReplayEvent ev{};
        ev.tMs = tMs; ev.type = "vip_extract";
        ev.actorId = vipId;
        for (const auto& p : g_sess.arch->pois) {
            if (p.kind == "vip_goal") { ev.x = p.x; ev.y = p.y; ev.z = p.z; break; }
        }
        g_sess.arch->events.push_back(std::move(ev));
        return;
    }
    if (isItemGoalDone && ClassInheritsNameI(objCls, L"GameMode")) {
        if (g_sess.briefcaseGoalEmitted) return;
        g_sess.briefcaseGoalEmitted = true;
        ReplayEvent ev{};
        ev.tMs = tMs; ev.type = "briefcase_goal";
        AActor* carrier = readFirstParmActor();
        std::string cid = LookupActorUnitId(carrier);
        ev.actorId = !cid.empty() ? cid : g_sess.briefcaseHolderId;
        ev.x = g_sess.briefcaseX; ev.y = g_sess.briefcaseY; ev.z = g_sess.briefcaseZ;
        for (const auto& p : g_sess.arch->pois) {
            if (p.kind == "item_goal") { ev.x = p.x; ev.y = p.y; ev.z = p.z; break; }
        }
        g_sess.arch->events.push_back(std::move(ev));
        return;
    }

    // 1b. Instant CO-OP Evidence Secured / Destroyed & TOC Report capture (exact actor + millisecond!)
    if ((isDoorBlasted || isDoorBreached) && g_sess.arch) {
        const auto& dco = GetClassOffsets(objCls);
        if (dco.isDoor) {
            AActor* doorActor = reinterpret_cast<AActor*>(self);
            ActiveSession::PendingDoorBreach pb{};
            pb.tMs = tMs;
            if (isDoorBreached) {
                pb.gadget = "c2";
                AActor* chg = readFirstParmActor();
                if (IsValidPtr(chg)) {
                    UClass* ccls = g_fnGetClass(reinterpret_cast<const UObject*>(chg));
                    if (IsValidPtr(ccls)) {
                        const auto& cco = GetClassOffsets(ccls);
                        if (cco.offC2DeployedBy >= 0) {
                            AActor* dep = static_cast<AActor*>(ReadPtr(chg, cco.offC2DeployedBy));
                            pb.actorId = LookupActorUnitId(dep);
                        }
                    }
                }
            } else {
                // SwatDoor::Blasted(Pawn Instigator, optional bool IsBatteringRam)
                AActor* inst = readFirstParmActor();
                pb.actorId = LookupActorUnitId(inst);
                bool isRam = false;
                static std::unordered_map<UFunction*, std::pair<int32_t, uint32_t>> s_ramParmOff;
                static uint32_t s_ramParmEp = 0;
                if (s_ramParmEp != g_roundCacheEpoch) { s_ramParmOff.clear(); s_ramParmEp = g_roundCacheEpoch; }
                auto rpit = s_ramParmOff.find(fn);
                int32_t offRamB = -1; uint32_t maskRamB = 0;
                if (rpit != s_ramParmOff.end()) {
                    offRamB = rpit->second.first; maskRamB = rpit->second.second;
                } else {
                    FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"IsBatteringRam", offRamB, &maskRamB);
                    s_ramParmOff[fn] = {offRamB, maskRamB};
                }
                if (offRamB >= 0 && maskRamB && IsValidPtr(parms) &&
                    IsReadableRange(static_cast<uint8_t*>(parms) + offRamB, sizeof(uint32_t))) {
                    isRam = ReadBoolProp(parms, offRamB, maskRamB);
                }
                if (!isRam && !pb.actorId.empty()) {
                    auto ulsIt = g_sess.unitLast.find(pb.actorId);
                    if (ulsIt != g_sess.unitLast.end() &&
                        (ContainsAsciiI(ulsIt->second.weapon, "Ram") || ContainsAsciiI(ulsIt->second.weapon, "Battering"))) {
                        isRam = true;
                    }
                }
                pb.isRam = isRam;
                pb.gadget = isRam ? "ram" : "breach";
            }
            g_sess.pendingDoorBreach[doorActor] = std::move(pb);
        }
        return;
    }
    if (isOnUsed && g_sess.arch->isCoop) {
        const auto& co = GetClassOffsets(objCls);
        if (co.isWorldEvidence || co.isWieldEvidence || co.isEquipModel) {
            AActor* evActor = reinterpret_cast<AActor*>(self);
            if (!co.isEquipModel || (co.offIsDropped >= 0 && co.maskIsDropped && ReadBoolProp(evActor, co.offIsDropped, co.maskIsDropped))) {
                const size_t eidx = EnsureEvidenceRegistered(evActor, co, tMs, false);
                if (eidx != static_cast<size_t>(-1)) {
                    AActor* securer = readFirstParmActor();
                    MarkEvidenceSecured(eidx, LookupActorUnitId(securer), tMs);
                }
            }
        }
        return;
    }
    if (isPickUpWepModel && g_sess.arch->isCoop) {
        const auto& co = GetClassOffsets(objCls);
        if (co.isSwatEnemy) {
            AActor* hheModel = readFirstParmActor();
            if (IsValidPtr(hheModel) && IsReadableRange(hheModel, 0x28)) {
                auto eit = g_sess.evidenceByPtr.find(hheModel);
                if (eit != g_sess.evidenceByPtr.end() && eit->second < g_sess.arch->evidence.size()) {
                    const EvidenceSnapshot& ev = g_sess.arch->evidence[eit->second];
                    UClass* hcls = g_fnGetClass ? g_fnGetClass(reinterpret_cast<const UObject*>(hheModel)) : nullptr;
                    const int32_t hNameIdx = ReadInt32(hheModel, 0x20);
                    if (ev.active && !IsEvidenceBindingStale(ev, hheModel, hcls, hNameIdx)) {
                        const std::string enemyId = LookupActorUnitId(reinterpret_cast<AActor*>(self));
                        MarkEvidenceReclaimed(eit->second, enemyId, tMs);
                    }
                }
            }
        }
        return;
    }
    if (isDestroyEv && g_sess.arch->isCoop) {
        const auto& co = GetClassOffsets(objCls);
        if (co.isWieldEvidence) {
            AActor* evActor = reinterpret_cast<AActor*>(self);
            const size_t eidx = EnsureEvidenceRegistered(evActor, co, tMs, false);
            if (eidx != static_cast<size_t>(-1)) {
                MarkEvidenceDestroyed(eidx, tMs);
            }
        }
        return;
    }
    if (isTriggered && g_sess.arch->isCoop && IsValidPtr(parms)) {
        const auto& co = GetClassOffsets(objCls);
        if (co.isEventEvSecured) {
            static std::unordered_map<UFunction*, int32_t> s_evSecOff;
            static uint32_t s_evSecEp = 0;
            if (s_evSecEp != g_roundCacheEpoch) { s_evSecOff.clear(); s_evSecEp = g_roundCacheEpoch; }
            auto it = s_evSecOff.find(fn);
            int32_t offSec = -1;
            if (it != s_evSecOff.end()) offSec = it->second;
            else {
                FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Secured", offSec);
                s_evSecOff[fn] = offSec;
            }
            if (offSec >= 0 && IsReadableRange(static_cast<uint8_t*>(parms) + offSec, sizeof(void*))) {
                AActor* evActor = static_cast<AActor*>(ReadPtr(parms, offSec));
                if (IsValidPtr(evActor)) {
                    UClass* ecls = g_fnGetClass(reinterpret_cast<const UObject*>(evActor));
                    if (IsValidPtr(ecls)) {
                        const auto& eco = GetClassOffsets(ecls);
                        const size_t eidx = EnsureEvidenceRegistered(evActor, eco, tMs, false);
                        if (eidx != static_cast<size_t>(-1)) MarkEvidenceSecured(eidx, "", tMs);
                    }
                }
            }
            return;
        }
        if (co.isEventReportTOC) {
            static std::unordered_map<UFunction*, std::pair<int32_t, int32_t>> s_repOff;
            static uint32_t s_repEp = 0;
            if (s_repEp != g_roundCacheEpoch) { s_repOff.clear(); s_repEp = g_roundCacheEpoch; }
            auto it = s_repOff.find(fn);
            int32_t offRep = -1, offTgt = -1;
            if (it != s_repOff.end()) {
                offRep = it->second.first;
                offTgt = it->second.second;
            } else {
                FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Reporter", offRep);
                FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"ReportableCharacter", offTgt);
                s_repOff[fn] = {offRep, offTgt};
            }
            if (offTgt >= 0 && IsReadableRange(static_cast<uint8_t*>(parms) + offTgt, sizeof(void*))) {
                AActor* tgt = static_cast<AActor*>(ReadPtr(parms, offTgt));
                AActor* rep = (offRep >= 0 && IsReadableRange(static_cast<uint8_t*>(parms) + offRep, sizeof(void*)))
                    ? static_cast<AActor*>(ReadPtr(parms, offRep)) : nullptr;
                const std::string tgtId = LookupActorUnitId(tgt);
                if (!tgtId.empty() && IsValidPtr(tgt)) {
                    UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(tgt));
                    if (IsValidPtr(tcls)) {
                        const auto& tco = GetClassOffsets(tcls);
                        if (tco.isSwatEnemy || tco.isSwatHostage || tco.isSwatOfficer || tco.isSwatPlayer) {
                            const FVector loc = ReadVec(tgt, tco.offLoc);
                            const auto uit = g_sess.unitLast.find(tgtId);
                            std::string stTag = "status";
                            if (uit != g_sess.unitLast.end() && uit->second.hasSample) {
                                const uint32_t fl = uit->second.flags;
                                if ((fl & 1u) == 0) stTag = "dead";
                                else if ((fl & 8u) != 0) stTag = "incap";
                                else if ((fl & 4u) != 0) stTag = "arrested";
                            }
                            EmitTocReportOnce(tgtId, LookupActorUnitId(rep), stTag,
                                              std::isfinite(loc.X) ? loc.X : 0.0f,
                                              std::isfinite(loc.Y) ? loc.Y : 0.0f,
                                              std::isfinite(loc.Z) ? loc.Z : 0.0f, tMs);
                        }
                    }
                }
            }
            return;
        }
        // CO-OP ROE violation detection via engine GameEvents (works across Vanilla 1.1, TSS, SEF, FR, FRTE & AI Officers!)
        if (co.isEventPawnDamaged || co.isEventPawnIncap || co.isEventPawnDied) {
            struct PawnEvOff { int32_t offVictim = -1; int32_t offAttacker = -1; int32_t offThreat = -1; uint32_t maskThreat = 0; };
            static std::unordered_map<UFunction*, PawnEvOff> s_peOff;
            static uint32_t s_peEp = 0;
            if (s_peEp != g_roundCacheEpoch) { s_peOff.clear(); s_peEp = g_roundCacheEpoch; }
            auto it = s_peOff.find(fn);
            PawnEvOff po{};
            if (it != s_peOff.end()) {
                po = it->second;
            } else {
                FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Pawn", po.offVictim);
                if (co.isEventPawnDamaged) {
                    FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Damager", po.offAttacker);
                } else if (co.isEventPawnIncap) {
                    FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Incapacitator", po.offAttacker);
                    FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"WasAThreat", po.offThreat, &po.maskThreat);
                } else {
                    FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Killer", po.offAttacker);
                    FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"WasAThreat", po.offThreat, &po.maskThreat);
                }
                s_peOff[fn] = po;
            }
            if (po.offVictim >= 0 && po.offAttacker >= 0 &&
                IsReadableRange(static_cast<uint8_t*>(parms) + po.offVictim, sizeof(void*)) &&
                IsReadableRange(static_cast<uint8_t*>(parms) + po.offAttacker, sizeof(void*))) {
                AActor* victim = static_cast<AActor*>(ReadPtr(parms, po.offVictim));
                AActor* rawAtk = static_cast<AActor*>(ReadPtr(parms, po.offAttacker));
                AActor* atkPawn = nullptr;
                std::string atkId, wepName;
                bool isLessLethal = false, isMelee = false;
                if (IsValidPtr(victim) && ResolveSwatAttackerPawn(rawAtk, tMs, atkPawn, atkId, wepName, isLessLethal, isMelee) &&
                    atkPawn != victim) {
                    UClass* vcls = g_fnGetClass(reinterpret_cast<const UObject*>(victim));
                    UClass* acls = g_fnGetClass(reinterpret_cast<const UObject*>(atkPawn));
                    if (IsValidPtr(vcls) && IsValidPtr(acls)) {
                        const auto& vco = GetClassOffsets(vcls);
                        const auto& aco = GetClassOffsets(acls);
                        const std::string tgtId = LookupActorUnitId(victim);
                        const FVector aloc = ReadVec(atkPawn, aco.offLoc);
                        const FVector vloc = ReadVec(victim, vco.offLoc);
                        std::string roeCode;
                        if (vco.isSwatHostage) {
                            roeCode = co.isEventPawnDied ? "hk" : (co.isEventPawnIncap ? "hi" : "hj");
                        } else if (vco.isSwatOfficer || (vco.isSwatPlayer && IsSwatUnitById(tgtId))) {
                            roeCode = (co.isEventPawnDied || co.isEventPawnIncap) ? "oi" : "oj";
                        } else if (vco.isSwatEnemyExtend && !vco.isFriendlyEnemyNpc) {
                            bool isComp = false, isArr = false;
                            ReadPawnCompliantOrArrested(victim, vco, isComp, isArr);
                            bool wasThreat = false;
                            if (po.offThreat >= 0 && po.maskThreat &&
                                IsReadableRange(static_cast<uint8_t*>(parms) + po.offThreat, sizeof(uint32_t))) {
                                wasThreat = ReadBoolProp(parms, po.offThreat, po.maskThreat);
                            }
                            bool bThreat = false;
                            if (vco.offEnemyThreat >= 0 && vco.maskEnemyThreat) {
                                bThreat = ReadBoolProp(victim, vco.offEnemyThreat, vco.maskEnemyThreat);
                            }
                            const bool authorizedThreat = (bThreat || wasThreat) && !isComp && !isArr;
                            if (!authorizedThreat) {
                                // Verified in Procedure_NoUnauthorizedUseOfForce.uc / Procedure_NoUnauthorizedUseOfDeadlyForce.uc:
                                // Suspect ROE triggers ONLY on PawnDied (udf) or PawnIncapacitated (uof), NEVER on non-incapacitating PawnDamaged!
                                if (co.isEventPawnDied) {
                                    roeCode = "udf";
                                } else if (co.isEventPawnIncap) {
                                    roeCode = "uof";
                                }
                            }
                        }
                        if (!roeCode.empty()) {
                            EmitRoeViolation(atkId, tgtId, roeCode, wepName, isMelee,
                                             aloc.X, aloc.Y, aloc.Z, vloc.X, vloc.Y, vloc.Z, true, tMs);
                        }
                    }
                }
            }
            return;
        }
        if (co.isEventPawnTased) {
            static std::unordered_map<UFunction*, std::pair<int32_t, int32_t>> s_ptOff;
            static uint32_t s_ptEp = 0;
            if (s_ptEp != g_roundCacheEpoch) { s_ptOff.clear(); s_ptEp = g_roundCacheEpoch; }
            auto it = s_ptOff.find(fn);
            int32_t offTased = -1, offTaser = -1;
            if (it != s_ptOff.end()) {
                offTased = it->second.first; offTaser = it->second.second;
            } else {
                if (!FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Tased", offTased)) {
                    FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Pawn", offTased);
                }
                FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Taser", offTaser);
                s_ptOff[fn] = {offTased, offTaser};
            }
            if (offTased >= 0 && offTaser >= 0 &&
                IsReadableRange(static_cast<uint8_t*>(parms) + offTased, sizeof(void*)) &&
                IsReadableRange(static_cast<uint8_t*>(parms) + offTaser, sizeof(void*))) {
                AActor* victim = static_cast<AActor*>(ReadPtr(parms, offTased));
                AActor* rawAtk = static_cast<AActor*>(ReadPtr(parms, offTaser));
                AActor* atkPawn = nullptr;
                std::string atkId, wepName;
                bool isLL = false, isMel = false;
                if (IsValidPtr(victim) && ResolveSwatAttackerPawn(rawAtk, tMs, atkPawn, atkId, wepName, isLL, isMel) &&
                    atkPawn != victim) {
                    UClass* vcls = g_fnGetClass(reinterpret_cast<const UObject*>(victim));
                    UClass* acls = g_fnGetClass(reinterpret_cast<const UObject*>(atkPawn));
                    if (IsValidPtr(vcls) && IsValidPtr(acls)) {
                        const auto& vco = GetClassOffsets(vcls);
                        const auto& aco = GetClassOffsets(acls);
                        const std::string tgtId = LookupActorUnitId(victim);
                        std::string roeCode;
                        if (vco.isSwatHostage) roeCode = "ot_h";
                        else if (vco.isSwatOfficer || (vco.isSwatPlayer && IsSwatUnitById(tgtId))) roeCode = "ot";
                        else if (vco.isSwatEnemyExtend && !vco.isFriendlyEnemyNpc) {
                            bool isComp = false, isArr = false;
                            if (ReadPawnCompliantOrArrested(victim, vco, isComp, isArr)) roeCode = "uof";
                        }
                        if (!roeCode.empty()) {
                            const FVector aloc = ReadVec(atkPawn, aco.offLoc);
                            const FVector vloc = ReadVec(victim, vco.offLoc);
                            EmitRoeViolation(atkId, tgtId, roeCode, wepName.empty() ? "Taser" : wepName, isMel,
                                             aloc.X, aloc.Y, aloc.Z, vloc.X, vloc.Y, vloc.Z, true, tMs);
                        }
                    }
                }
            }
            return;
        }
        if (co.isEventPawnArrested) {
            static std::unordered_map<UFunction*, std::pair<int32_t, int32_t>> s_paOff;
            static uint32_t s_paEp = 0;
            if (s_paEp != g_roundCacheEpoch) { s_paOff.clear(); s_paEp = g_roundCacheEpoch; }
            auto it = s_paOff.find(fn);
            int32_t offArr = -1, offBy = -1;
            if (it != s_paOff.end()) {
                offArr = it->second.first; offBy = it->second.second;
            } else {
                if (!FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Arrestee", offArr)) {
                    FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Pawn", offArr);
                }
                FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Arrester", offBy);
                s_paOff[fn] = {offArr, offBy};
            }
            if (offArr >= 0 && offBy >= 0 &&
                IsReadableRange(static_cast<uint8_t*>(parms) + offArr, sizeof(void*)) &&
                IsReadableRange(static_cast<uint8_t*>(parms) + offBy, sizeof(void*))) {
                AActor* arrestee = static_cast<AActor*>(ReadPtr(parms, offArr));
                AActor* arrester = static_cast<AActor*>(ReadPtr(parms, offBy));
                if (IsValidPtr(arrestee) && IsValidPtr(arrester)) {
                    UClass* vcls = g_fnGetClass(reinterpret_cast<const UObject*>(arrestee));
                    if (IsValidPtr(vcls)) {
                        const auto& vco = GetClassOffsets(vcls);
                        bool forced = false;
                        if (vco.fnHasBeenForcedArrested &&
                            CallBoolUFunc(reinterpret_cast<UObject*>(arrestee), vco.fnHasBeenForcedArrested, forced) && forced) {
                            AActor* atkPawn = nullptr;
                            std::string atkId, wepName;
                            bool isLL = false, isMel = false;
                            if (ResolveSwatAttackerPawn(arrester, tMs, atkPawn, atkId, wepName, isLL, isMel)) {
                                UClass* acls = g_fnGetClass(reinterpret_cast<const UObject*>(atkPawn));
                                const FVector aloc = IsValidPtr(acls) ? ReadVec(atkPawn, GetClassOffsets(acls).offLoc) : FVector{};
                                const FVector vloc = ReadVec(arrestee, vco.offLoc);
                                EmitRoeViolation(atkId, LookupActorUnitId(arrestee), "fa", "", false,
                                                 aloc.X, aloc.Y, aloc.Z, vloc.X, vloc.Y, vloc.Z, true, tMs);
                            }
                        }
                    }
                }
            }
            return;
        }
        return;
    }

    // 1c. Authoritative SEF/FR/FRTE Procedure::TriggerPenaltyMessage(Pawn Inflictor) hook
    if (isTrigPenalty && g_sess.arch->isCoop) {
        const auto& co = GetClassOffsets(objCls);
        if (co.isProcedure) {
            const std::string code = ClassifyProcedureRoeCode(co.className);
            if (!code.empty()) {
                AActor* rawInf = readFirstParmActor();
                AActor* atkPawn = nullptr;
                std::string atkId, wepName;
                bool isLL = false, isMel = false;
                if (ResolveSwatAttackerPawn(rawInf, tMs, atkPawn, atkId, wepName, isLL, isMel)) {
                    UClass* acls = g_fnGetClass(reinterpret_cast<const UObject*>(atkPawn));
                    const FVector aloc = IsValidPtr(acls) ? ReadVec(atkPawn, GetClassOffsets(acls).offLoc) : FVector{};
                    EmitRoeViolation(atkId, "", code, wepName, isMel,
                                     aloc.X, aloc.Y, aloc.Z, 0.0f, 0.0f, 0.0f, false, tMs);
                }
            }
        }
        return;
    }

    // 1d. Universal Taser victim capture (SP / CO-OP / PVP) + CO-OP Taser ROE catch (ReactToBeingTased)
    if (isReactTased) {
        const auto& vco = GetClassOffsets(objCls);
        if (g_activeTaserCaptureDepth > 0 &&
            (vco.isSwatHostage || vco.isSwatOfficer || vco.isSwatPlayer || vco.isSwatEnemy)) {
            g_activeTaserVictim = reinterpret_cast<AActor*>(self);
        }
        if (g_sess.arch->isCoop && (vco.isSwatHostage || vco.isSwatOfficer || vco.isSwatPlayer || vco.isSwatEnemy)) {
            AActor* victim = reinterpret_cast<AActor*>(self);
            AActor* rawAtk = readFirstParmActor();
            AActor* atkPawn = nullptr;
            std::string atkId, wepName;
            bool isLL = false, isMel = false;
            if (ResolveSwatAttackerPawn(rawAtk, tMs, atkPawn, atkId, wepName, isLL, isMel) && atkPawn != victim) {
                const std::string tgtId = LookupActorUnitId(victim);
                std::string roeCode;
                if (vco.isSwatHostage) roeCode = "ot_h";
                else if (vco.isSwatOfficer || (vco.isSwatPlayer && IsSwatUnitById(tgtId))) roeCode = "ot";
                else if (vco.isSwatEnemyExtend && !vco.isFriendlyEnemyNpc) {
                    bool isComp = false, isArr = false;
                    if (ReadPawnCompliantOrArrested(victim, vco, isComp, isArr)) roeCode = "uof";
                }
                if (!roeCode.empty()) {
                    UClass* acls = g_fnGetClass(reinterpret_cast<const UObject*>(atkPawn));
                    const FVector aloc = IsValidPtr(acls) ? ReadVec(atkPawn, GetClassOffsets(acls).offLoc) : FVector{};
                    const FVector vloc = ReadVec(victim, vco.offLoc);
                    EmitRoeViolation(atkId, tgtId, roeCode, wepName.empty() ? "Taser" : wepName, isMel,
                                     aloc.X, aloc.Y, aloc.Z, vloc.X, vloc.Y, vloc.Z, true, tMs);
                }
            }
        }
        return;
    }

    // 1e. CO-OP Officer Compliance Shouts (Human SwatPlayer & AI SwatOfficer in BOTH SP Career AND MP Dedicated/Listen Server!)
    // Engine-verified call chains:
    //   - SP Human: SwatGamePlayerController::ServerIssueCompliance -> Pawn.BroadcastEffectEvent -> Pawn.TriggerEffectEvent('AnnouncedComply'|'AnnouncedComplyWithGun')
    //   - MP Human: SwatGamePlayerController::ServerIssueCompliance -> Pawn.BroadcastEffectEvent -> GRI.ServerBroadcastEffectEvent -> PC.ClientBroadcastEffectEvent(SourceActor, ..., "AnnouncedComply"|"AnnouncedComplyWithGun")
    //   - SP & MP AI Officers: OfficerSpeechManagerAction::TriggerComply*Speech -> LatentAITriggerEffectEvent -> AITriggerEffectEvent -> Officer.TriggerEffectEvent('AnnouncedComply'|'AnnouncedComplyWithGun', QueryOnly=false)
    if (isTrigEffect) {
        if (IsValidPtr(parms) && IsReadableRange(parms, sizeof(int32_t)) && g_fnFNameSafeString) {
            const auto& co = GetClassOffsets(objCls);
            // Instant 0ms Pepper-Ball (CSBallBase) impact capture across SP / MP PVE / MP PVP!
            // CSBallBase::HitWall / Touch / PostBump all call TriggerEffectEvent('BulletHit') right at exact HitLocation.
            if (g_cfg.recordGadgets && co.isProjectile && co.gadgetKind == "pepper_ball") {
                const int32_t evIdx = ReadInt32(parms, 0);
                if (evIdx > 0 && (!g_fnFNameGetMaxNames || evIdx < g_fnFNameGetMaxNames())) {
                    const wchar_t* evW = g_fnFNameSafeString(evIdx);
                    if (IsValidPtr(evW) && _wcsicmp(evW, L"BulletHit") == 0) {
                        TrackPepperBallImpact(reinterpret_cast<AActor*>(self), co, tMs, true);
                    }
                }
                return;
            }
            if (g_sess.arch->isCoop && (co.isSwatPlayer || co.isSwatOfficer)) {
                const int32_t evIdx = ReadInt32(parms, 0);
                if (evIdx > 0 && (!g_fnFNameGetMaxNames || evIdx < g_fnFNameGetMaxNames())) {
                    const wchar_t* evW = g_fnFNameSafeString(evIdx);
                    if (IsValidPtr(evW) && (evW[0] == L'A' || evW[0] == L'a')) {
                        const bool isComply = (_wcsicmp(evW, L"AnnouncedComply") == 0);
                        const bool isComplyGun = !isComply && (_wcsicmp(evW, L"AnnouncedComplyWithGun") == 0);
                        if (isComply || isComplyGun) {
                            struct TeeParmOffs {
                                int32_t offOther = -1;
                                int32_t offQueryOnly = -1;
                                uint32_t maskQueryOnly = 0;
                            };
                            static std::unordered_map<UFunction*, TeeParmOffs> s_teeOff;
                            static uint32_t s_teeEp = 0;
                            if (s_teeEp != g_roundCacheEpoch) { s_teeOff.clear(); s_teeEp = g_roundCacheEpoch; }
                            auto it = s_teeOff.find(fn);
                            TeeParmOffs offs{};
                            if (it != s_teeOff.end()) {
                                offs = it->second;
                            } else {
                                FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Other", offs.offOther);
                                FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"QueryOnly", offs.offQueryOnly, &offs.maskQueryOnly);
                                s_teeOff[fn] = offs;
                            }
                            const bool isQueryOnly = (offs.offQueryOnly >= 0 && offs.maskQueryOnly != 0 &&
                                IsReadableRange(static_cast<uint8_t*>(parms) + offs.offQueryOnly, 4) &&
                                ReadBoolProp(parms, offs.offQueryOnly, offs.maskQueryOnly));
                            if (!isQueryOnly) {
                                AActor* otherActor = (offs.offOther >= 0 && IsReadableRange(static_cast<uint8_t*>(parms) + offs.offOther, sizeof(void*)))
                                    ? static_cast<AActor*>(ReadPtr(parms, offs.offOther)) : nullptr;
                                EmitOfficerShout(reinterpret_cast<AActor*>(self), otherActor, isComplyGun, tMs);
                            }
                        }
                    }
                }
            }
        }
        return;
    }
    if (isClientBroadcast) {
        if (g_sess.arch->isCoop && IsValidPtr(parms)) {
            struct CbeParmOffs {
                int32_t offSource = -1;
                int32_t offEffect = -1;
                int32_t offOther = -1;
            };
            static std::unordered_map<UFunction*, CbeParmOffs> s_cbeOff;
            static uint32_t s_cbeEp = 0;
            if (s_cbeEp != g_roundCacheEpoch) { s_cbeOff.clear(); s_cbeEp = g_roundCacheEpoch; }
            auto it = s_cbeOff.find(fn);
            CbeParmOffs offs{};
            if (it != s_cbeOff.end()) {
                offs = it->second;
            } else {
                FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"SourceActor", offs.offSource);
                FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"EffectEvent", offs.offEffect);
                FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Other", offs.offOther);
                s_cbeOff[fn] = offs;
            }
            if (offs.offSource >= 0 && offs.offEffect >= 0 &&
                IsReadableRange(static_cast<uint8_t*>(parms) + offs.offSource, sizeof(void*)) &&
                IsReadableRange(static_cast<uint8_t*>(parms) + offs.offEffect, 12)) {
                AActor* srcActor = static_cast<AActor*>(ReadPtr(parms, offs.offSource));
                if (IsValidPtr(srcActor)) {
                    const std::string evStr = ReadFStringProp(parms, offs.offEffect);
                    const bool isComply = (_stricmp(evStr.c_str(), "AnnouncedComply") == 0);
                    const bool isComplyGun = !isComply && (_stricmp(evStr.c_str(), "AnnouncedComplyWithGun") == 0);
                    if (isComply || isComplyGun) {
                        AActor* otherActor = (offs.offOther >= 0 && IsReadableRange(static_cast<uint8_t*>(parms) + offs.offOther, sizeof(void*)))
                            ? static_cast<AActor*>(ReadPtr(parms, offs.offOther)) : nullptr;
                        EmitOfficerShout(srcActor, otherActor, isComplyGun, tMs);
                    }
                }
            }
        }
        return;
    }
    if (isServerIssueComply && g_sess.arch->isCoop) {
        // Incoming replicated RPC from client -> server (SwatGamePlayerController::ServerIssueCompliance):
        // Restores exact MP CO-OP comply_gun / target attribution and suppresses false shouts on arrested-unit taunts!
        const auto& cco = GetClassOffsets(objCls);
        if (cco.isPlayerController && cco.offControllerPawn >= 0) {
            // Respect ComplianceTimer cooldown (CanIssueCompliance() == false ignores rapid F-key mashing)
            if (cco.offComplianceTimer >= 0) {
                AActor* ctimer = static_cast<AActor*>(ReadPtr(self, cco.offComplianceTimer));
                if (IsValidPtr(ctimer) && IsReadableRange(ctimer, 0x28)) {
                    UClass* tcls = g_fnGetClass(reinterpret_cast<const UObject*>(ctimer));
                    if (IsValidPtr(tcls)) {
                        const auto& tco = GetClassOffsets(tcls);
                        if (tco.offTimerRunning >= 0 && tco.maskTimerRunning &&
                            ReadBoolProp(ctimer, tco.offTimerRunning, tco.maskTimerRunning)) {
                            return;
                        }
                    }
                }
            }
            AActor* pawn = static_cast<AActor*>(ReadPtr(self, cco.offControllerPawn));
            const std::string aid = LookupActorUnitId(pawn);
            if (IsValidPtr(pawn) && IsSwatUnitById(aid)) {
                auto ulsIt = g_sess.unitLast.find(aid);
                if (ulsIt != g_sess.unitLast.end() && ulsIt->second.hasSample) {
                    const uint32_t pFlags = ulsIt->second.flags;
                    if ((pFlags & 1u) == 0 || (pFlags & (4u | 8u)) != 0) return;
                    float liveTs = g_sess.lastLevelTimeSec;
                    if (IsValidPtr(g_sess.lastLevelInfo) && g_fnGetClass) {
                        UClass* licls = g_fnGetClass(reinterpret_cast<const UObject*>(g_sess.lastLevelInfo));
                        if (IsValidPtr(licls)) {
                            const auto& lico = GetClassOffsets(licls);
                            if (lico.offTimeSeconds >= 0) {
                                const float tsNow = ReadFloat(g_sess.lastLevelInfo, lico.offTimeSeconds);
                                if (std::isfinite(tsNow) && tsNow > 0.01f) liveTs = tsNow;
                            }
                        }
                    }
                    if (liveTs > 0.01f) {
                        ulsIt->second.lastComplyTimerStart = liveTs;
                    }
                }
                UClass* pcls = g_fnGetClass(reinterpret_cast<const UObject*>(pawn));
                if (IsValidPtr(pcls)) {
                    const auto& pco = GetClassOffsets(pcls);
                    const FVector ploc = ReadVec(pawn, pco.offLoc);
                    float aimPitchDeg = 0.0f, aimYawDeg = 0.0f, eyeH = 56.0f;
                    ReadShooterAim3D(pawn, pco, 0.0f, aimPitchDeg, aimYawDeg, eyeH);
                    const float kDeg2Rad = 3.14159265358979323846f / 180.0f;
                    const float cp = std::cos(aimPitchDeg * kDeg2Rad);
                    const float ax = cp * std::cos(aimYawDeg * kDeg2Rad);
                    const float ay = cp * std::sin(aimYawDeg * kDeg2Rad);
                    const float az = std::sin(aimPitchDeg * kDeg2Rad);
                    const FVector eyePos{ploc.X, ploc.Y, ploc.Z + eyeH};
                    const FVector zeroExt{0.0f, 0.0f, 0.0f};

                    auto hasLos = [&](float tx, float ty, float tz) -> bool {
                        if (!g_fnSingleLineCheck || !IsValidPtr(g_sess.level)) return true;
                        const FVector tgt{tx, ty, tz + 36.0f};
                        FCheckResult h{};
                        h.Time = 1.0f;
                        return g_fnSingleLineCheck(g_sess.level, &h, pawn, &tgt, &eyePos, kTraceFlagsStaticWorld, zeroExt) != 0;
                    };

                    bool anyArmedInLos = false;
                    bool aimingAtArrested = false;
                    AActor* bestTargetPawn = nullptr;
                    float bestScore = -2.0f;
                    bool bestIsArmed = false;

                    for (const auto& u : g_sess.arch->units) {
                        if (u.role != "ai_suspect" && u.role != "hostage") continue;
                        if (!IsValidPtr(u.actorPtr)) continue;
                        auto uit = g_sess.unitLast.find(u.id);
                        if (uit == g_sess.unitLast.end() || !uit->second.hasSample) continue;
                        const auto& uls = uit->second;
                        if ((uls.flags & 1u) == 0 || (uls.flags & (8u | (1u << 28u))) != 0) continue;
                        const float dx = uls.x - eyePos.X;
                        const float dy = uls.y - eyePos.Y;
                        const float dz = (uls.z + 32.0f) - eyePos.Z;
                        const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                        if (dist < 4.0f || dist > 2000.0f) continue;

                        const bool isArrested = ((uls.flags & 4u) != 0);
                        if (isArrested) {
                            // SwatPawn::ShouldIssueTaunt ray check (FocusTestDistance ~ 240 UU)
                            if (dist <= 240.0f) {
                                const float proj = dx * ax + dy * ay + dz * az;
                                if (proj > 0.0f) {
                                    const float perp = std::sqrt(std::max(0.0f, dist * dist - proj * proj));
                                    if (perp <= 34.0f && hasLos(uls.x, uls.y, uls.z)) {
                                        aimingAtArrested = true;
                                    }
                                }
                            }
                            continue;
                        }
                        if (!hasLos(uls.x, uls.y, uls.z)) continue;
                        const bool isCompliant = ((uls.flags & 32u) != 0);
                        const bool isArmed = (u.role == "ai_suspect") && !isCompliant &&
                                             !uls.weapon.empty() && _stricmp(uls.weapon.c_str(), "IAmCuffed") != 0;
                        if (isArmed) anyArmedInLos = true;
                        const float dot = (dx * ax + dy * ay + dz * az) / dist;
                        // Prefer armed suspects in LOS, then closest alignment with player crosshair
                        if ((isArmed && !bestIsArmed) ||
                            (isArmed == bestIsArmed && dot > bestScore)) {
                            bestIsArmed = isArmed;
                            bestScore = dot;
                            bestTargetPawn = u.actorPtr;
                        }
                    }

                    // Suppress taunt / reassurance voicelines on already-arrested units when no active target is in LOS,
                    // and hold back SampleWorldTick's ComplianceTimer fallback for 250ms so it doesn't leak the suppressed taunt!
                    if (!anyArmedInLos && !IsValidPtr(bestTargetPawn) && aimingAtArrested) {
                        if (ulsIt != g_sess.unitLast.end()) {
                            ulsIt->second.lastComplySuppressUntilMs = tMs + 250;
                        }
                        return;
                    }
                    EmitOfficerShout(pawn, bestTargetPawn, anyArmedInLos, tMs);
                }
            }
        }
        return;
    }
    if ((isIssueComply || isIssueComplyTo || isTrigComply || isTrigComplyGun) && g_sess.arch->isCoop) {
        const auto& co = GetClassOffsets(objCls);
        if (isIssueComply && (co.isSwatPlayer || co.isSwatOfficer)) {
            EmitOfficerShout(reinterpret_cast<AActor*>(self), nullptr, false, tMs);
        } else if (isIssueComplyTo && (co.isSwatPlayer || co.isSwatOfficer)) {
            EmitOfficerShout(reinterpret_cast<AActor*>(self), readFirstParmActor(), false, tMs);
        } else if ((isTrigComply || isTrigComplyGun) && co.isSpeechAction && co.offActionPawn >= 0) {
            AActor* officer = static_cast<AActor*>(ReadPtr(self, co.offActionPawn));
            EmitOfficerShout(officer, nullptr, isTrigComplyGun, tMs);
        }
        return;
    }

    // 1f. Universal Non-Lethal Impact Source Capture (Beanbag / Less-Lethal / Triple Baton / Pepper-Ball / Pepper Spray)
    //     Active in ALL game modes: Single-Player Career, Multiplayer PVE (CO-OP), AND Multiplayer PVP!
    //     Only records pending source here; SampleWorldTick promotes it ONLY when engine stun actually activates
    //     (zero false positives on gas-masked / armored / immune / RNG-failed targets!).
    if (isReactAnyNl) {
        const auto& vco = GetClassOffsets(objCls);
        if (vco.isSwatPlayer || vco.isSwatOfficer || vco.isSwatEnemy || vco.isSwatHostage) {
            const std::string vid = LookupActorUnitId(reinterpret_cast<AActor*>(self));
            if (!vid.empty()) {
                auto& ls = g_sess.unitLast[vid];
                if (isReactLessLethal || isReactTripleBaton || isReactDirectHit) {
                    AActor* rawAtk = readFirstParmActor();
                    AActor* atkPawn = nullptr;
                    std::string aid, wep;
                    float ax = 0, ay = 0, az = 0;
                    bool hasALoc = false;
                    ResolveAnyAttackerPawn(rawAtk, atkPawn, aid, wep, ax, ay, az, hasALoc);
                    ls.pendingStingKind = isReactLessLethal ? 1u : 2u;
                    ls.pendingStingMs = tMs;
                    ls.pendingStingActor = aid;
                    ls.pendingStingWeapon = wep;
                    ls.pendingStingAx = ax; ls.pendingStingAy = ay; ls.pendingStingAz = az;
                    ls.pendingStingHasActorLoc = hasALoc;
                } else if (isReactStingNade) {
                    // Vanilla 1.1 LessLethalSG calls ReactToStingGrenade(None, Owner, ...) while real Stinger passes Grenade != None!
                    AActor* grenadeArg = readFirstParmActor();
                    if (!IsValidPtr(grenadeArg)) {
                        static std::unordered_map<UFunction*, int32_t> s_rsInstOff;
                        static uint32_t s_rsInstEp = 0;
                        if (s_rsInstEp != g_roundCacheEpoch) { s_rsInstOff.clear(); s_rsInstEp = g_roundCacheEpoch; }
                        int32_t offInst = -1;
                        auto it = s_rsInstOff.find(fn);
                        if (it != s_rsInstOff.end()) offInst = it->second;
                        else {
                            FindPropertyInClass(reinterpret_cast<UClass*>(fn), L"Instigator", offInst);
                            s_rsInstOff[fn] = offInst;
                        }
                        AActor* rawAtk = (offInst >= 0 && IsValidPtr(parms) &&
                                          IsReadableRange(static_cast<uint8_t*>(parms) + offInst, sizeof(void*)))
                            ? static_cast<AActor*>(ReadPtr(parms, offInst)) : nullptr;
                        AActor* atkPawn = nullptr;
                        std::string aid, wep;
                        float ax = 0, ay = 0, az = 0;
                        bool hasALoc = false;
                        ResolveAnyAttackerPawn(rawAtk, atkPawn, aid, wep, ax, ay, az, hasALoc);
                        ls.pendingStingKind = 1u;
                        ls.pendingStingMs = tMs;
                        ls.pendingStingActor = aid;
                        ls.pendingStingWeapon = wep.empty() ? "Less Lethal Shotgun" : wep;
                        ls.pendingStingAx = ax; ls.pendingStingAy = ay; ls.pendingStingAz = az;
                        ls.pendingStingHasActorLoc = hasALoc;
                    } else {
                        ls.pendingStingKind = 0u;
                        ls.pendingStingMs = tMs;
                        ls.pendingStingActor.clear();
                        ls.pendingStingWeapon.clear();
                        ls.pendingStingHasActorLoc = false;
                    }
                } else if (isReactCSGas) {
                    // Distinguish Pepper-Ball (CSBallBase) from CS Gas Grenade!
                    AActor* gasContainer = readFirstParmActor();
                    bool isPball = false;
                    if (IsValidPtr(gasContainer)) {
                        UClass* gcls = g_fnGetClass(reinterpret_cast<const UObject*>(gasContainer));
                        if (IsValidPtr(gcls)) {
                            const auto& gco = GetClassOffsets(gcls);
                            isPball = (gco.gadgetKind == "pepper_ball");
                        }
                    }
                    ls.pendingGasIsPepperBall = isPball;
                    ls.pendingGasMs = tMs;
                    if (isPball) {
                        AActor* atkPawn = nullptr;
                        std::string aid, wep;
                        float ax = 0, ay = 0, az = 0;
                        bool hasALoc = false;
                        ResolveAnyAttackerPawn(gasContainer, atkPawn, aid, wep, ax, ay, az, hasALoc);
                        ls.pendingGasActor = aid;
                        ls.pendingGasWeapon = "Pepper-ball";
                        ls.pendingGasAx = ax; ls.pendingGasAy = ay; ls.pendingGasAz = az;
                        ls.pendingGasHasActorLoc = hasALoc;
                    } else {
                        ls.pendingGasActor.clear();
                        ls.pendingGasWeapon.clear();
                        ls.pendingGasHasActorLoc = false;
                    }
                } else if (isReactPepperSpray) {
                    AActor* sprayActor = readFirstParmActor();
                    AActor* atkPawn = nullptr;
                    std::string aid, wep;
                    float ax = 0, ay = 0, az = 0;
                    bool hasALoc = false;
                    ResolveAnyAttackerPawn(sprayActor, atkPawn, aid, wep, ax, ay, az, hasALoc);
                    ls.pendingPepperMs = tMs;
                    ls.pendingPepperActor = aid;
                    ls.pendingPepperWeapon = wep.empty() ? "Pepper Spray" : wep;
                    ls.pendingPepperAx = ax; ls.pendingPepperAy = ay; ls.pendingPepperAz = az;
                    ls.pendingPepperHasActorLoc = hasALoc;
                }
            }
        }
        return;
    }

    // 1g. C++ Physics event Touch(Actor Other):
    //     - VIPGoalBase::Touch(Other) & ItemGoalBase::Touch(Other) -> authoritative PVP vip_extract / briefcase_goal!
    //     - TripleBatonProjectile & launched GL grenades -> direct-hit attribution!
    if (isTouch) {
        const auto& pco = GetClassOffsets(objCls);
        if (pco.isVipGoal && !g_sess.vipExtractEmitted &&
            g_sess.mpEndTailStartQpc == 0 && !g_sess.spEndTriggeredByProcEv) {
            AActor* other = readFirstParmActor();
            if (IsValidPtr(other) && g_fnGetClass) {
                UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(other));
                if (IsValidPtr(ocls)) {
                    const auto& oco = GetClassOffsets(ocls);
                    if (oco.isSwatPlayer) {
                        const std::string uid = LookupActorUnitId(other);
                        bool isVip = (oco.offVipBool >= 0 && oco.maskVipBool && ReadBoolProp(other, oco.offVipBool, oco.maskVipBool));
                        if (!isVip && !uid.empty()) {
                            auto idxIt = g_sess.unitIdxById.find(uid);
                            if (idxIt != g_sess.unitIdxById.end() && idxIt->second < g_sess.arch->units.size()) {
                                isVip = g_sess.arch->units[idxIt->second].vip;
                            }
                        }
                        const int32_t hp = (oco.offHealth >= 0) ? ReadInt32(other, oco.offHealth) : 100;
                        const bool isArr = (oco.offArrested >= 0 && oco.maskArrested && ReadBoolProp(other, oco.offArrested, oco.maskArrested));
                        const bool isIncap = (oco.offIsIncapacitated >= 0 && oco.maskIsIncapacitated && ReadBoolProp(other, oco.offIsIncapacitated, oco.maskIsIncapacitated));
                        if (isVip && hp > 0 && !isArr && !isIncap) {
                            g_sess.vipExtractEmitted = true;
                            const FVector gloc = ReadVec(reinterpret_cast<AActor*>(self), pco.offLoc);
                            ReplayEvent ev{};
                            ev.tMs = tMs;
                            ev.type = "vip_extract";
                            ev.actorId = uid;
                            ev.x = gloc.X; ev.y = gloc.Y; ev.z = gloc.Z;
                            g_sess.arch->events.push_back(std::move(ev));
                        }
                    }
                }
            }
            return;
        }
        if (pco.isItemGoal && !g_sess.briefcaseGoalEmitted &&
            g_sess.mpEndTailStartQpc == 0 && !g_sess.spEndTriggeredByProcEv) {
            AActor* other = readFirstParmActor();
            if (IsValidPtr(other) && g_fnGetClass) {
                UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(other));
                if (IsValidPtr(ocls)) {
                    const auto& oco = GetClassOffsets(ocls);
                    if (oco.isSwatPlayer) {
                        const std::string uid = LookupActorUnitId(other);
                        const bool hasItem = (oco.offHasItem >= 0 && oco.maskHasItem != 0)
                            ? ReadBoolProp(other, oco.offHasItem, oco.maskHasItem)
                            : (!uid.empty() && uid == g_sess.briefcaseHolderId);
                        const int32_t hp = (oco.offHealth >= 0) ? ReadInt32(other, oco.offHealth) : 100;
                        const bool isArr = (oco.offArrested >= 0 && oco.maskArrested && ReadBoolProp(other, oco.offArrested, oco.maskArrested));
                        const bool isIncap = (oco.offIsIncapacitated >= 0 && oco.maskIsIncapacitated && ReadBoolProp(other, oco.offIsIncapacitated, oco.maskIsIncapacitated));
                        if (hasItem && hp > 0 && !isArr && !isIncap) {
                            g_sess.briefcaseGoalEmitted = true;
                            const FVector gloc = ReadVec(reinterpret_cast<AActor*>(self), pco.offLoc);
                            ReplayEvent ev{};
                            ev.tMs = tMs;
                            ev.type = "briefcase_goal";
                            ev.actorId = !uid.empty() ? uid : g_sess.briefcaseHolderId;
                            ev.x = gloc.X; ev.y = gloc.Y; ev.z = gloc.Z;
                            g_sess.arch->events.push_back(std::move(ev));
                        }
                    }
                }
            }
            return;
        }
        const bool isFiredGlProj = (pco.isProjectile && pco.offWasFired >= 0 && pco.maskWasFired &&
                                    ReadBoolProp(self, pco.offWasFired, pco.maskWasFired));
        if (pco.isProjectile && (pco.gadgetKind == "baton" || ContainsAsciiI(pco.className, "_HK69") || isFiredGlProj)) {
            AActor* other = readFirstParmActor();
            if (IsValidPtr(other) && g_fnGetClass) {
                UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(other));
                if (IsValidPtr(ocls)) {
                    const auto& oco = GetClassOffsets(ocls);
                    if (oco.isSwatPlayer || oco.isSwatOfficer || oco.isSwatEnemy || oco.isSwatHostage) {
                        AActor* owner = (pco.offOwner >= 0) ? static_cast<AActor*>(ReadPtr(self, pco.offOwner)) : nullptr;
                        if (other != owner) {
                            const std::string vid = LookupActorUnitId(other);
                            if (!vid.empty()) {
                                AActor* atkPawn = nullptr;
                                std::string aid, wep;
                                float ax = 0.0f, ay = 0.0f, az = 0.0f;
                                bool hasALoc = false;
                                ResolveAnyAttackerPawn(reinterpret_cast<AActor*>(self), atkPawn, aid, wep, ax, ay, az, hasALoc);
                                auto& ls = g_sess.unitLast[vid];
                                ls.pendingStingKind = 2u;
                                ls.pendingStingMs = tMs;
                                ls.pendingStingActor = aid;
                                const bool rawProjName = wep.empty() || ContainsAsciiI(wep, "Projectile");
                                ls.pendingStingWeapon = (pco.gadgetKind == "baton")
                                    ? (rawProjName ? "\xE4\xB8\x89\xE8\x81\x94\xE6\xA9\xA1\xE8\x83\xB6\xE5\xBC\xB9" : wep)
                                    : (rawProjName ? "GL Direct Hit" : wep);
                                ls.pendingStingAx = ax; ls.pendingStingAy = ay; ls.pendingStingAz = az;
                                ls.pendingStingHasActorLoc = hasALoc;
                            }
                        }
                    }
                }
            }
        }
        return;
    }

    // 2. Grenade detonation (Flashbang / Ninebang / CS Gas / Stinger / Frag / Baton / VIPGrenade)
    if (isDetonated && g_cfg.recordGadgets) {
        const auto& co = GetClassOffsets(objCls);
        if (!co.isProjectile || co.gadgetKind.empty()) return;
        AActor* proj = reinterpret_cast<AActor*>(self);
        if (co.gadgetKind == "pepper_ball") {
            UpdatePepperBallSpecsFromActor(proj, co, tMs);
            return;
        }
        const FVector loc = ReadVec(proj, co.offLoc);
        if (!std::isfinite(loc.X) || !std::isfinite(loc.Y)) return;

        auto pit = g_sess.projByPtr.find(proj);
        if (pit != g_sess.projByPtr.end() && pit->second < g_sess.arch->projectiles.size()) {
            ProjectileTrack& pt = g_sess.arch->projectiles[pit->second];
            if (IsRecycledProjectilePtr(pt, proj, co, loc, tMs)) {
                // Genuine recycled heap address (different UObject::Name.Index) detonating a brand-new throw!
                pt.actorPtr = nullptr;
                pt.active = false;
                g_sess.projByPtr.erase(pit);
            } else if (pt.detonateMs >= 0) {
                // Same grenade instance (e.g. Ninebang bangs #2..#9 or duplicate Detonated call) -> ignore!
                return;
            } else {
                ReadProjectileSpecs(proj, co, pt);
                EmitProjectileDetonation(pt, g_sess.level, proj, loc, tMs);
                return;
            }
        }
        // Detonated before SampleWorldTick discovered it (or recycled ptr): register in projByPtr so SampleWorldTick
        // never re-registers the lingering hidden actor during its post-detonation Sleep(3.0)!
        ProjectileTrack pt{};
        pt.id = "G" + std::to_string(g_sess.nextProjSeq++);
        pt.startMs = tMs;
        pt.actorPtr = proj;
        pt.actorNameIdx = ReadInt32(proj, 0x20);
        {
            int32_t pleaf = -2; uint8_t pzn = 0u;
            if (ReadActorRegion(proj, co, pleaf, pzn)) {
                pt.regionLeaf = pleaf;
                pt.regionZone = (pleaf >= 0 && pzn > 0) ? pzn : 0u;
            }
        }
        AActor* inst = (co.offInstigator >= 0) ? static_cast<AActor*>(ReadPtr(proj, co.offInstigator)) : nullptr;
        if (!IsValidPtr(inst) && co.offOwner >= 0) inst = static_cast<AActor*>(ReadPtr(proj, co.offOwner));
        pt.throwerId = LookupActorUnitId(inst);
        ProjectileSourceKind srcK = ProjectileSourceKind::HandThrow;
        ResolveProjectileKindAndSource(proj, co, inst, pt.throwerId, tMs, pt.kind, srcK);
        ReadProjectileSpecs(proj, co, pt);
        EmitProjectileDetonation(pt, g_sess.level, proj, loc, tMs);
        const size_t newIdx = g_sess.arch->projectiles.size();
        g_sess.arch->projectiles.push_back(std::move(pt));
        g_sess.projByPtr[proj] = newIdx;
        return;
    }

    // 2b. Toolkit defusal progress & completion on BombBase / BoobyTrap (zero-lag progress ring!)
    if (isToolkitBegan || isToolkitStop || isToolkitDone) {
        const auto& co = GetClassOffsets(objCls);
        if (isToolkitDone && co.isDeployedWedge) {
            g_sess.forceInvRefresh = true;
            return;
        }
        if (!co.isBomb && !co.isBoobyTrap) return;
        AActor* targetActor = reinterpret_cast<AActor*>(self);
        std::string tid = RegisterTrapOrBomb(targetActor, co, "");
        if (tid.empty()) return;
        auto tit = g_sess.liveTraps.find(tid);
        if (tit == g_sess.liveTraps.end()) return;
        TrapSnapshot& tr = tit->second;
        UpdateTrapLiveLocation(tr);

        AActor* userPawn = readFirstParmActor();
        std::string userId = LookupActorUnitId(userPawn);

        ReplayEvent ev{};
        ev.tMs = tMs;
        ev.targetId = tr.id;
        ev.doorId = tr.doorId;
        ev.actorId = userId;
        ev.gadget = tr.kind;
        ev.text = tr.label;
        ev.x = tr.x; ev.y = tr.y; ev.z = tr.z;
        if (isToolkitBegan) {
            ev.type = "toolkit_start";
            ev.duration = tr.qualifySec;
        } else if (isToolkitStop) {
            ev.type = "toolkit_stop";
        } else {
            if (tr.disarmed) return;
            tr.disarmed = true;
            tr.active = false;
            DisableLinkedZonesForTrap(tr.id, tMs);
            ev.type = tr.isBomb ? "bomb_defused" : "trap_disarm";
        }
        g_sess.arch->events.push_back(std::move(ev));
        return;
    }

    // 2c. Instant BoobyTrap trigger (Door trap / World trap / Laser trap)
    if (isTrapTrig) {
        const auto& co = GetClassOffsets(objCls);
        if (!co.isBoobyTrap) return;
        AActor* trapActor = reinterpret_cast<AActor*>(self);
        std::string tid = RegisterTrapOrBomb(trapActor, co, "");
        if (tid.empty()) return;
        auto tit = g_sess.liveTraps.find(tid);
        if (tit == g_sess.liveTraps.end()) return;
        TrapSnapshot& tr = tit->second;
        if (tr.tripped || tr.disarmed || !tr.active) return;
        UpdateTrapLiveLocation(tr);
        tr.tripped = true;
        tr.active = false;
        DisableLinkedZonesForTrap(tr.id, tMs);

        AActor* opener = readFirstParmActor();
        ReplayEvent ev{};
        ev.tMs = tMs;
        ev.type = "trap_trigger";
        ev.targetId = tr.id;
        ev.doorId = tr.doorId;
        ev.actorId = LookupActorUnitId(opener);
        ev.gadget = tr.kind;
        ev.text = tr.label;
        ev.x = tr.x; ev.y = tr.y; ev.z = tr.z;
        const float rawRad = (tr.kind == "alarm") ? 360.0f
            : ((tr.radius >= 20.0f) ? tr.radius : (tr.kind == "flash" ? 500.0f : 320.0f));
        const uint8_t trDropOff = ReadRwoDropOffFromReactions(tr.reactionPtrs);
        const float effRad = (tr.kind == "alarm" || tr.kind == "flash") ? rawRad : EffectiveRwoBlastRadius(rawRad, trDropOff);
        ev.radius = effRad;
        if (tr.kind != "alarm") {
            // Never artificially skip the attached door's DoorModel: on frame-0 OnTriggeredByDoor instant detonations,
            // DoorModel is still at 0 deg closed and Reaction_DamageRadius::DealDamage() strictly occludes foreign Zones!
            ev.blastPoly = ComputeRwoBlastOcclusionPoly(g_sess.level, trapActor,
                                                        {tr.x, tr.y, tr.z}, effRad, 0.0f, 0.0f,
                                                        false, &ev.effZ, &ev.hasEffZ,
                                                        tr.regionZone, tr.regionLeaf);
        }
        g_sess.arch->events.push_back(std::move(ev));
        return;
    }

    // 2d. Universal scripted explosion capture (Reaction_DamageRadius::execute & ActionKillAll::execute)
    if (isExecute) {
        const auto& co = GetClassOffsets(objCls);
        if (co.isReactionDmgRad) {
            AActor* owner = readFirstParmActor();
            if (!IsValidPtr(owner) || !g_fnGetClass) return;
            UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(owner));
            if (!IsValidPtr(ocls)) return;
            const auto& oco = GetClassOffsets(ocls);
            const FVector loc = ReadVec(owner, oco.offLoc);
            if (!std::isfinite(loc.X) || !std::isfinite(loc.Y)) return;
            float rad = (co.offReactionRadius >= 0) ? ReadFloat(self, co.offReactionRadius) : 0.0f;
            if (rad < 25.0f || rad > 3000.0f) return;

            // If Owner is already a registered BoobyTrap that emitted trap_trigger, skip duplicate!
            int32_t execCachedLeaf = -2;
            uint8_t execCachedZone = 0u;
            {
                int32_t leaf = -2;
                uint8_t zn = 0u;
                if (ReadActorRegion(owner, oco, leaf, zn)) {
                    execCachedLeaf = leaf;
                    execCachedZone = (leaf >= 0 && zn > 0) ? zn : 0u;
                }
            }
            auto tpit = g_sess.trapIdByPtr.find(owner);
            if (tpit != g_sess.trapIdByPtr.end()) {
                auto lit = g_sess.liveTraps.find(tpit->second);
                if (lit != g_sess.liveTraps.end()) {
                    if (lit->second.tripped) return;
                    if (execCachedZone == 0 && lit->second.regionZone > 0) execCachedZone = lit->second.regionZone;
                    if (execCachedLeaf < 0 && lit->second.regionLeaf >= 0) execCachedLeaf = lit->second.regionLeaf;
                }
            }
            ExplosivePropSnapshot* matchedProp = nullptr;
            {
                auto ppit = g_sess.propIdByPtr.find(owner);
                if (ppit != g_sess.propIdByPtr.end()) {
                    auto lpit = g_sess.liveProps.find(ppit->second);
                    if (lpit != g_sess.liveProps.end()) {
                        if (lpit->second.exploded) return; // Already emitted prop_explode!
                        matchedProp = &lpit->second;
                        if (execCachedZone == 0) execCachedZone = lpit->second.regionZone;
                        if (execCachedLeaf == -2 || (execCachedLeaf < 0 && lpit->second.regionLeaf >= 0)) {
                            execCachedLeaf = lpit->second.regionLeaf;
                        }
                    }
                }
            }
            if (matchedProp) {
                // Skip if UE2 Reaction_DamageRadius::Execute() is about to early-return on same-tick LastExecuteTime!
                if (co.offReactionLastExec >= 0) {
                    const float lex = ReadFloat(self, co.offReactionLastExec);
                    float liveTs = g_sess.lastLevelTimeSec;
                    if (IsValidPtr(g_sess.lastLevelInfo) && g_fnGetClass) {
                        UClass* licls = g_fnGetClass(reinterpret_cast<const UObject*>(g_sess.lastLevelInfo));
                        if (IsValidPtr(licls)) {
                            const auto& lico = GetClassOffsets(licls);
                            if (lico.offTimeSeconds >= 0) {
                                const float tsNow = ReadFloat(g_sess.lastLevelInfo, lico.offTimeSeconds);
                                if (std::isfinite(tsNow) && tsNow > 0.01f) liveTs = tsNow;
                            }
                        }
                    }
                    if (liveTs > 0.01f && lex > 0.01f && std::fabs(lex - liveTs) < 0.002f) {
                        return;
                    }
                }
                // If DamageAlternateOrigin is set, defer to PollLiveTrapsAndZonesFast which resolves DamageSource's exact alternate origin!
                if (co.offReactionAltOrigin >= 0 && ReadInt32(self, co.offReactionAltOrigin) != 0) {
                    return;
                }
                matchedProp->exploded = true;
                ReplayEvent pev{};
                pev.tMs = tMs;
                pev.type = "prop_explode";
                pev.targetId = matchedProp->id;
                // Execute(Actor Owner, Actor Other): read real instigator from parms[1] (Other) BEFORE fallback to DamageInstigator!
                if (IsValidPtr(parms) && IsReadableRange(parms, sizeof(void*) * 2)) {
                    AActor* otherArg = reinterpret_cast<AActor* const*>(parms)[1];
                    if (IsValidPtr(otherArg)) pev.actorId = LookupActorUnitId(otherArg);
                }
                if (pev.actorId.empty() && co.offReactionInstigator >= 0) {
                    AActor* inst = static_cast<AActor*>(ReadPtr(self, co.offReactionInstigator));
                    pev.actorId = LookupActorUnitId(inst);
                }
                pev.gadget = matchedProp->kind;
                pev.text = matchedProp->label;
                pev.x = loc.X; pev.y = loc.Y; pev.z = loc.Z;
                const uint8_t execDropOff = (co.offReactionDropOff >= 0) ? ReadByte(self, co.offReactionDropOff) : 1u;
                const float reachRad = EffectiveRwoBlastRadius(rad, execDropOff);
                pev.radius = reachRad;
                pev.duration = matchedProp->duration;
                AActor* execIgnore = IsActorLive(owner, oco) ? owner : nullptr;
                pev.blastPoly = ComputeRwoBlastOcclusionPoly(g_sess.level, execIgnore, loc, reachRad, 0.0f, 0.0f,
                                                             false, &pev.effZ, &pev.hasEffZ,
                                                             execCachedZone, execCachedLeaf);
                g_sess.arch->events.push_back(std::move(pev));
                return;
            }
            // Deduplicate dense multi-pipebomb cluster blasts within 200ms & 70 UU
            const auto& evs = g_sess.arch->events;
            for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
                if (tMs - it->tMs > 200) break;
                if ((it->type == "script_blast" || it->type == "trap_trigger" || it->type == "prop_explode") &&
                    std::hypot(it->x - loc.X, it->y - loc.Y) <= 70.0f &&
                    std::fabs(it->z - loc.Z) <= 90.0f) {
                    return;
                }
            }
            ReplayEvent bev{};
            bev.tMs = tMs;
            bev.type = "script_blast";
            bev.gadget = ContainsAsciiI(oco.className, "Nuke") ? "nuke" : "explosive";
            bev.text = GetObjNameUtf8(reinterpret_cast<const UObject*>(owner));
            bev.x = loc.X; bev.y = loc.Y; bev.z = loc.Z;
            const uint8_t execDropOff = (co.offReactionDropOff >= 0) ? ReadByte(self, co.offReactionDropOff) : 1u;
            const float reachRad = EffectiveRwoBlastRadius(rad, execDropOff);
            bev.radius = reachRad;
            AActor* execIgnore = IsActorLive(owner, oco) ? owner : nullptr;
            bev.blastPoly = ComputeRwoBlastOcclusionPoly(g_sess.level, execIgnore, loc, reachRad, 0.0f, 0.0f,
                                                         false, &bev.effZ, &bev.hasEffZ,
                                                         execCachedZone, execCachedLeaf);
            g_sess.arch->events.push_back(std::move(bev));
            return;
        }
        if (co.isActionKillAll) {
            // Avoid spamming if a script_blast was just emitted at the exact same moment
            const auto& evs = g_sess.arch->events;
            for (auto it = evs.rbegin(); it != evs.rend(); ++it) {
                if (tMs - it->tMs > 500) break;
                if (it->type == "script_blast" && it->gadget == "nuke") return;
            }
            ReplayEvent kev{};
            kev.tMs = tMs;
            kev.type = "script_blast";
            kev.gadget = "nuke";
            kev.text = "Mission Trap Detonated";
            kev.radius = 1200.0f;
            if (!g_sess.arch->initialTraps.empty()) {
                const auto& t0 = g_sess.arch->initialTraps.front();
                kev.x = t0.x; kev.y = t0.y; kev.z = t0.z;
            }
            g_sess.arch->events.push_back(std::move(kev));
            return;
        }
        return;
    }

    // 3. Weapon fire / Pepper Spray / Pepperball / Taser / Breaching / HK69 GL / RPG / SuicideVest
    if (isTraceFire || isBallisticFire) {
        const auto& wco = GetClassOffsets(objCls);
        // SniperRifle fires synchronously before our post-tick sampler, which builds the exact path from FarMoveActor Ammo impacts!
        if (wco.isSniperRifle) return;
        AActor* wep = reinterpret_cast<AActor*>(self);
        AActor* owner = (wco.offOwner >= 0) ? static_cast<AActor*>(ReadPtr(wep, wco.offOwner)) : nullptr;
        if (!IsValidPtr(owner) && wco.offInstigator >= 0) {
            owner = static_cast<AActor*>(ReadPtr(wep, wco.offInstigator));
        }
        if (!IsValidPtr(owner)) return;

        std::string actorId = LookupActorUnitId(owner);
        if (actorId.empty()) return;

        std::string wepName = FriendlyEquipmentName(self);
        const std::string effGadget = !wco.gadgetKind.empty() ? wco.gadgetKind : ClassifyGadgetClass(wepName);
        const int32_t minGap = (effGadget == "pepper_spray") ? 450 : 16;
        const int32_t prevFireMs = g_sess.lastFireEventMs[actorId];
        if (prevFireMs > 0 && (tMs - prevFireMs) < minGap) return;

        UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(owner));
        if (!IsValidPtr(ocls)) return;
        const auto& oco = GetClassOffsets(ocls);
        const FVector loc = ReadVec(owner, oco.offLoc);
        if (!std::isfinite(loc.X) || !std::isfinite(loc.Y)) return;
        const FRotator rot = ReadRot(owner, oco.offRot);
        const float yawDeg = static_cast<float>(rot.Yaw & 65535) * (360.0f / 65536.0f);

        // Defer ALL TraceFire emissions until IMMEDIATELY AFTER g_origProcessEvent!
        // Reason: g_origProcessEvent executes the actual engine raytrace, FarMoveActor(Ammo.SetLocation),
        // Taser.probes[] updates, and ReactToBeingTased() — running BuildFireEvent BEFORE g_origProcessEvent
        // missed the current shot's exact impact/penetration/ricochet nodes AND Taser probe locations!
        if (isTraceFire && outPendingTrace) {
            outPendingTrace->active = true;
            outPendingTrace->wepObj = self;
            outPendingTrace->owner = owner;
            outPendingTrace->actorId = actorId;
            outPendingTrace->wepName = std::move(wepName);
            outPendingTrace->effGadget = (effGadget == "taser" || wco.isTaserClass) ? std::string("taser") : effGadget;
            outPendingTrace->loc = loc;
            outPendingTrace->yawDeg = yawDeg;
            outPendingTrace->tMs = tMs;
            outPendingTrace->qpcBefore = QpcNow();
            outPendingTrace->isTaser = (effGadget == "taser" || wco.isTaserClass);
            if (outPendingTrace->isTaser) {
                outPendingTrace->preProbeCount = ReadTaserProbesSnapshot(self, wco, outPendingTrace->preProbes);
            }
            // FRTE2 SwatWeaponFR::TraceFire cancels AI SwatEnemy backward shots (BodyFwd Dot FireDir < 0 when !bPlayerShot)
            // BEFORE Super.TraceFire(). Mark checkFrCancel so post-hook verifies actual FarMoveActor impacts!
            if (wco.isSwatWeaponFR && oco.isSwatEnemy) {
                bool bPlayerShot = false;
                if (oco.offCurrentWeaponTarget >= 0) {
                    AActor* aimTgt = static_cast<AActor*>(ReadPtr(owner, oco.offCurrentWeaponTarget));
                    if (IsValidPtr(aimTgt)) {
                        UClass* atCls = g_fnGetClass(reinterpret_cast<const UObject*>(aimTgt));
                        if (IsValidPtr(atCls)) {
                            const auto& atCo = GetClassOffsets(atCls);
                            if ((atCo.isSwatPlayer || atCo.isSwatOfficer || atCo.isSwatHostage) && !atCo.isSwatEnemy) {
                                bPlayerShot = true;
                            }
                        }
                    }
                }
                if (!bPlayerShot) {
                    const int32_t aimOff = (oco.offAnimAimRot >= 0) ? oco.offAnimAimRot : oco.offLastAimRot;
                    if (aimOff >= 0) {
                        const FRotator aimRot = ReadRot(owner, aimOff);
                        const float bodyRad = static_cast<float>(rot.Yaw & 65535) * (6.28318530717958647692f / 65536.0f);
                        const float fireRad = static_cast<float>(aimRot.Yaw & 65535) * (6.28318530717958647692f / 65536.0f);
                        const float dot2d = std::cos(bodyRad) * std::cos(fireRad) + std::sin(bodyRad) * std::sin(fireRad);
                        if (dot2d < 0.0f) {
                            outPendingTrace->checkFrCancel = true;
                        }
                    }
                }
            }
            return;
        }

        FVector bfStart{}, bfEnd{};
        const FVector* pBfStart = nullptr;
        const FVector* pBfEnd = nullptr;
        if (isBallisticFire && IsValidPtr(parms) && IsReadableRange(parms, sizeof(FVector) * 2)) {
            bfStart = ReadVec(parms, 0);
            bfEnd = ReadVec(parms, static_cast<int32_t>(sizeof(FVector)));
            pBfStart = &bfStart;
            pBfEnd = &bfEnd;
        }
        std::vector<FVector> rawImpacts;
        bool pairedEarlyCloud = false;
        ReplayEvent fev = BuildFireEvent(g_sess.level, owner, oco, actorId, loc, yawDeg, self, wco, wepName, effGadget, tMs, pBfStart, pBfEnd, &rawImpacts, nullptr, nullptr, &pairedEarlyCloud);
        if (!fev.type.empty()) {
            g_sess.lastFireEventMs[actorId] = tMs;
            g_sess.lastPeFireTickSeq[actorId] = g_levelTickSeq;
            const size_t evIdx = g_sess.arch->events.size();
            const bool isPb = (fev.type == "pepper_ball");
            RecordNonLethalShotIfNeeded(tMs, actorId, self, wco, wepName, effGadget, fev, rawImpacts);
            g_sess.arch->events.push_back(std::move(fev));
            if (isPb && !pairedEarlyCloud) {
                auto& q = g_sess.pendingPepperFireIdx[actorId];
                q.push_back(evIdx);
                while (q.size() > 24) q.pop_front();
                if (g_sess.forceProjDiscoverTicks < 4) g_sess.forceProjDiscoverTicks = 4;
            }
        }
    }
}

static void HandleFarMoveActorAmmo(AActor* actor, float destX, float destY, float destZ) {
    if (!g_sess.arch || !g_sess.clockAnchored || !g_cfg.recordFireTracers) return;
    if (!IsValidPtr(actor) || !g_fnGetClass) return;
    if (!std::isfinite(destX) || !std::isfinite(destY) || !std::isfinite(destZ)) return;
    // Reject uninitialized (0,0,0) ExitLocation sentinels (e.g. HandleDoorImpact calling Ammo.SetLocation(ExitLocation)!)
    if (std::fabs(destX) < 0.05f && std::fabs(destY) < 0.05f && std::fabs(destZ) < 0.05f) return;
    UClass* cls = g_fnGetClass(reinterpret_cast<const UObject*>(actor));
    if (!IsValidPtr(cls)) return;
    // 2-slot L1 non-ammo UClass* fast-reject cache (~99.5% of FarMoveActor calls are Pawns/Projectiles/Movers!)
    static thread_local uint32_t s_nonAmmoEpoch = 0;
    static thread_local UClass* s_nonAmmoCls0 = nullptr;
    static thread_local UClass* s_nonAmmoCls1 = nullptr;
    if (s_nonAmmoEpoch != g_roundCacheEpoch) {
        s_nonAmmoEpoch = g_roundCacheEpoch;
        s_nonAmmoCls0 = nullptr;
        s_nonAmmoCls1 = nullptr;
    }
    if (cls == s_nonAmmoCls0 || cls == s_nonAmmoCls1) return;

    const auto& co = GetClassOffsets(cls);
    if (!co.isAmmo) {
        s_nonAmmoCls1 = s_nonAmmoCls0;
        s_nonAmmoCls0 = cls;
        return;
    }
    if (IsCurrentLevelChanging()) return;

    AActor* wep = (co.offOwner >= 0) ? static_cast<AActor*>(ReadPtr(actor, co.offOwner)) : nullptr;
    if (!IsValidPtr(wep)) return;
    UClass* wcls = g_fnGetClass(reinterpret_cast<const UObject*>(wep));
    if (!IsValidPtr(wcls)) return;
    const auto& wco = GetClassOffsets(wcls);
    AActor* shooter = (wco.offOwner >= 0) ? static_cast<AActor*>(ReadPtr(wep, wco.offOwner)) : nullptr;
    if (!IsValidPtr(shooter) && wco.offInstigator >= 0) {
        shooter = static_cast<AActor*>(ReadPtr(wep, wco.offInstigator));
    }
    if (!IsValidPtr(shooter)) return;

    std::string actorId = LookupActorUnitId(shooter);
    if (actorId.empty()) return;

    const int64_t nowQpc = QpcNow();
    const uint64_t curTickSeq = g_levelTickSeq;
    auto& vec = g_sess.ammoImpacts[actorId];
    // Reset ONLY when starting a new tick after a stale cluster (>40ms or >=64 prior-tick points).
    // Within the SAME tick, cap at 128 and DROP overflow rather than clearing so Bounce #0 (pts[0]) is NEVER wiped!
    if (!vec.empty()) {
        const bool prevTick = (vec.back().tickSeq != curTickSeq);
        if (prevTick && (QpcUs(nowQpc - vec.back().qpc) > 40000 || vec.size() >= 64)) {
            vec.clear();
        } else if (vec.size() >= 128) {
            return;
        }
    }
    vec.push_back({nowQpc, curTickSeq, CurRoundMs(), static_cast<void*>(wep), ReadInt32(wep, 0x20), destX, destY, destZ});
}

static int32_t __attribute__((thiscall)) DetourFarMoveActor(
    ULevel* self, AActor* actor, float destX, float destY, float destZ,
    int32_t bTest, int32_t bNoCheck, int32_t bNoFail) {
    const int32_t ret = g_origFarMoveActor
        ? g_origFarMoveActor(self, actor, destX, destY, destZ, bTest, bNoCheck, bNoFail)
        : 0;
    if (bTest == 0 && !g_inRecorder && !g_recShuttingDown.load(std::memory_order_acquire) &&
        g_breakerState.load(std::memory_order_acquire) == kBreakerClosed &&
        g_sess.clockAnchored && self == g_sess.level) {
        WinLockGuard slk(g_sessionLock);
        if (!g_recShuttingDown.load(std::memory_order_acquire) && g_sess.arch && g_sess.clockAnchored) {
            volatile uint32_t guardMark = 0;
            g_inRecorderGuardEsp = reinterpret_cast<uintptr_t>(&guardMark);
            g_inRecorder = true;
            GuardedRun("ULevel::FarMoveActor", [&]() {
                HandleFarMoveActorAmmo(actor, destX, destY, destZ);
            });
            g_inRecorder = false;
            g_inRecorderGuardEsp = 0;
        }
    }
    return ret;
}

static __attribute__((noinline)) void RunProcessEventPreInstant(UObject* self, UFunction* fn, void* parms, PeHookId hookId) {
    WinLockGuard slk(g_sessionLock);
    if (g_recShuttingDown.load(std::memory_order_acquire)) return;
    volatile uint32_t guardMark = 0;
    g_inRecorderGuardEsp = reinterpret_cast<uintptr_t>(&guardMark);
    g_inRecorder = true;
    GuardedRun("UObject::ProcessEvent", [&]() {
        HandleProcessEventInstant(self, fn, parms, hookId, nullptr, nullptr);
    });
    g_inRecorder = false;
    g_inRecorderGuardEsp = 0;
}

static __attribute__((noinline)) void DetourProcessEventPostDoorRpc(UObject* self, UFunction* fn, void* parms, void* result) {
    PendingDoorRpcSnap pendingDoorRpc{};
    if (!g_inRecorder && !g_recShuttingDown.load(std::memory_order_acquire) &&
        g_breakerState.load(std::memory_order_acquire) == kBreakerClosed) {
        WinLockGuard slk(g_sessionLock);
        if (!g_recShuttingDown.load(std::memory_order_acquire) && g_sess.arch) {
            volatile uint32_t guardMark = 0;
            g_inRecorderGuardEsp = reinterpret_cast<uintptr_t>(&guardMark);
            g_inRecorder = true;
            GuardedRun("UObject::ProcessEvent", [&]() {
                HandleProcessEventInstant(self, fn, parms, PeHookId::DoorRpc, nullptr, &pendingDoorRpc);
            });
            g_inRecorder = false;
            g_inRecorderGuardEsp = 0;
        }
    }
    AActor* prevDoorRpcPawn = g_activeDoorRpcPawn;
    if (pendingDoorRpc.active) {
        g_activeDoorRpcPawn = pendingDoorRpc.pawn;
        ++g_activeDoorRpcDepth;
    }
    if (g_origProcessEvent) {
        g_origProcessEvent(self, fn, parms, result);
    }
    if (pendingDoorRpc.active) {
        if (g_activeDoorRpcDepth > 0) --g_activeDoorRpcDepth;
        g_activeDoorRpcPawn = prevDoorRpcPawn;
    }
    if (pendingDoorRpc.active && pendingDoorRpc.nearCount > 0 && !g_inRecorder &&
        !g_recShuttingDown.load(std::memory_order_acquire) &&
        g_breakerState.load(std::memory_order_acquire) == kBreakerClosed) {
        WinLockGuard slk(g_sessionLock);
        if (!g_recShuttingDown.load(std::memory_order_acquire) && g_sess.arch && !IsCurrentLevelChanging()) {
            volatile uint32_t guardMark = 0;
            g_inRecorderGuardEsp = reinterpret_cast<uintptr_t>(&guardMark);
            g_inRecorder = true;
            GuardedRun("UObject::ProcessEventPostDoorRpc", [&]() {
                if (!g_fnGetClass) return;
                for (int i = 0; i < pendingDoorRpc.nearCount; ++i) {
                    const auto& slot = pendingDoorRpc.nearDoors[i];
                    if (!IsValidPtr(slot.ptr) || !IsReadableRange(slot.ptr, 0x28)) continue;
                    if (ReadInt32(slot.ptr, 0x20) != slot.nameIdx) continue;
                    UClass* dcls = g_fnGetClass(reinterpret_cast<const UObject*>(slot.ptr));
                    if (!IsValidPtr(dcls)) continue;
                    const auto& dco = GetClassOffsets(dcls);
                    if (!dco.isDoor) continue;
                    const uint8_t curP = (dco.offDoorCurPos >= 0) ? ReadByte(slot.ptr, dco.offDoorCurPos) : 0u;
                    const uint8_t pendP = (dco.offDoorPendPos >= 0) ? ReadByte(slot.ptr, dco.offDoorPendPos) : 0u;
                    const uint8_t desP = (dco.offDoorDesPos >= 0) ? ReadByte(slot.ptr, dco.offDoorDesPos) : 0u;
                    if (curP != slot.curPos || pendP != slot.pendPos || desP != slot.desPos) {
                        g_sess.pendingDoorInteract[slot.ptr] = {pendingDoorRpc.tMs, slot.nameIdx, pendingDoorRpc.actorId};
                    }
                }
            });
            g_inRecorder = false;
            g_inRecorderGuardEsp = 0;
        }
    }
}

static __attribute__((noinline)) void DetourProcessEventPostTraceFire(UObject* self, UFunction* fn, void* parms, void* result) {
    PendingTraceFire pendingTrace{};
    if (!g_inRecorder && !g_recShuttingDown.load(std::memory_order_acquire) &&
        g_breakerState.load(std::memory_order_acquire) == kBreakerClosed) {
        WinLockGuard slk(g_sessionLock);
        if (!g_recShuttingDown.load(std::memory_order_acquire) && g_sess.arch) {
            volatile uint32_t guardMark = 0;
            g_inRecorderGuardEsp = reinterpret_cast<uintptr_t>(&guardMark);
            g_inRecorder = true;
            GuardedRun("UObject::ProcessEvent", [&]() {
                HandleProcessEventInstant(self, fn, parms, PeHookId::TraceFire, &pendingTrace, nullptr);
            });
            g_inRecorder = false;
            g_inRecorderGuardEsp = 0;
        }
    }
    const bool trackTaserCap = (pendingTrace.active && pendingTrace.isTaser);
    if (trackTaserCap) {
        if (g_activeTaserCaptureDepth == 0) g_activeTaserVictim = nullptr;
        ++g_activeTaserCaptureDepth;
    }
    if (g_origProcessEvent) {
        g_origProcessEvent(self, fn, parms, result);
    }
    AActor* capturedTaserVictim = nullptr;
    if (trackTaserCap) {
        capturedTaserVictim = g_activeTaserVictim;
        if (g_activeTaserCaptureDepth > 0) --g_activeTaserCaptureDepth;
        if (g_activeTaserCaptureDepth == 0) g_activeTaserVictim = nullptr;
    }
    if (pendingTrace.active && !g_inRecorder &&
        !g_recShuttingDown.load(std::memory_order_acquire) &&
        g_breakerState.load(std::memory_order_acquire) == kBreakerClosed) {
        WinLockGuard slk(g_sessionLock);
        if (g_recShuttingDown.load(std::memory_order_acquire) || !g_sess.arch || IsCurrentLevelChanging()) return;
        volatile uint32_t guardMark = 0;
        g_inRecorderGuardEsp = reinterpret_cast<uintptr_t>(&guardMark);
        g_inRecorder = true;
        GuardedRun("UObject::ProcessEventPostTraceFire", [&]() {
            if (!IsValidPtr(pendingTrace.owner) || !IsValidPtr(pendingTrace.wepObj) || !g_fnGetClass) return;
            if (pendingTrace.checkFrCancel) {
                auto ait = g_sess.ammoImpacts.find(pendingTrace.actorId);
                const bool sawRealShot = (ait != g_sess.ammoImpacts.end() && !ait->second.empty() &&
                                          ait->second.back().qpc >= pendingTrace.qpcBefore);
                if (!sawRealShot) return;
            }
            UClass* ocls = g_fnGetClass(reinterpret_cast<const UObject*>(pendingTrace.owner));
            UClass* wcls = g_fnGetClass(pendingTrace.wepObj);
            if (!IsValidPtr(ocls) || !IsValidPtr(wcls)) return;
            const auto& oco = GetClassOffsets(ocls);
            const auto& wco = GetClassOffsets(wcls);

            FVector authHit{};
            bool hasAuthHit = false;
            if (pendingTrace.isTaser) {
                const float tRange = ReadWeaponLiveRange(pendingTrace.wepObj, wco, 40.0f, 100000.0f, 336.0f);
                float pitchDeg = 0.0f, aimYawDeg = pendingTrace.yawDeg, eyeH = 56.0f;
                ReadShooterAim3D(pendingTrace.owner, oco, pendingTrace.yawDeg, pitchDeg, aimYawDeg, eyeH);
                const FVector muzzle{pendingTrace.loc.X, pendingTrace.loc.Y, pendingTrace.loc.Z + eyeH};
                const float kDeg2Rad = 3.14159265358979323846f / 180.0f;
                const float cp = std::cos(pitchDeg * kDeg2Rad);
                const float ax = cp * std::cos(aimYawDeg * kDeg2Rad);
                const float ay = cp * std::sin(aimYawDeg * kDeg2Rad);
                const float az = std::sin(pitchDeg * kDeg2Rad);

                // Select authoritative engine hit point from post-TraceFire Taser.probes[0..N-1]
                TaserProbeSnap postProbes[kMaxTaserProbeSnaps]{};
                const int postN = ReadTaserProbesSnapshot(pendingTrace.wepObj, wco, postProbes);
                int bestPrio = -1;
                float bestDist = 1e9f;
                for (int i = 0; i < postN; ++i) {
                    if (!postProbes[i].valid) continue;
                    const FVector& tl = postProbes[i].targetLoc;
                    const float vx = tl.X - muzzle.X, vy = tl.Y - muzzle.Y, vz = tl.Z - muzzle.Z;
                    const float dist = std::sqrt(vx * vx + vy * vy + vz * vz);
                    const bool isConfirmedVictimProbe = (IsValidPtr(capturedTaserVictim) && postProbes[i].victim == capturedTaserVictim);
                    const float maxProbeDist = isConfirmedVictimProbe ? std::max(tRange + 160.0f, 5000.0f) : (tRange + 128.0f);
                    if (dist < 4.0f || dist > maxProbeDist) continue;
                    const float dot = (vx * ax + vy * ay + vz * az) / dist;
                    if (dot < (isConfirmedVictimProbe ? 0.25f : 0.45f)) continue;

                    bool changed = (i >= pendingTrace.preProbeCount) || !pendingTrace.preProbes[i].valid;
                    if (!changed) {
                        const FVector& oldTl = pendingTrace.preProbes[i].targetLoc;
                        const float dMove = std::sqrt(
                            (tl.X - oldTl.X) * (tl.X - oldTl.X) +
                            (tl.Y - oldTl.Y) * (tl.Y - oldTl.Y) +
                            (tl.Z - oldTl.Z) * (tl.Z - oldTl.Z));
                        if (dMove > 0.25f || postProbes[i].victim != pendingTrace.preProbes[i].victim) {
                            changed = true;
                        }
                    }
                    if (!changed && postProbes[i].victim == nullptr) continue;

                    int prio = 1; // fresh miss / air endpoint
                    if (IsValidPtr(capturedTaserVictim) && postProbes[i].victim == capturedTaserVictim) {
                        prio = 4; // exact hit on the synchronously tased victim!
                    } else if (IsValidPtr(postProbes[i].victim)) {
                        UClass* vcls = g_fnGetClass(reinterpret_cast<const UObject*>(postProbes[i].victim));
                        if (IsValidPtr(vcls)) {
                            const auto& vco = GetClassOffsets(vcls);
                            if (vco.isSwatEnemy || vco.isSwatPlayer || vco.isSwatOfficer || vco.isSwatHostage) {
                                prio = 3; // hit pawn (including FRTE2 ceramic-blocked probe!)
                            } else {
                                prio = 2; // hit solid geometry / closed door / glass / shield
                            }
                        } else {
                            prio = 2;
                        }
                    }
                    if (changed) prio += 10; // Freshly updated probe ALWAYS outranks unchanged prior-shot probes!
                    if (prio > bestPrio || (prio == bestPrio && dist < bestDist)) {
                        bestPrio = prio;
                        bestDist = dist;
                        authHit = tl;
                        hasAuthHit = true;
                    }
                }
            }

            std::vector<FVector> rawImpacts;
            bool pairedEarlyCloud = false;
            ReplayEvent fev = BuildFireEvent(
                g_sess.level, pendingTrace.owner, oco, pendingTrace.actorId,
                pendingTrace.loc, pendingTrace.yawDeg, pendingTrace.wepObj, wco,
                pendingTrace.wepName, pendingTrace.effGadget, pendingTrace.tMs,
                nullptr, nullptr, &rawImpacts,
                hasAuthHit ? &authHit : nullptr, capturedTaserVictim, &pairedEarlyCloud);
            if (!fev.type.empty()) {
                g_sess.lastFireEventMs[pendingTrace.actorId] = pendingTrace.tMs;
                g_sess.lastPeFireTickSeq[pendingTrace.actorId] = g_levelTickSeq;
                const size_t evIdx = g_sess.arch->events.size();
                const bool isPb = (fev.type == "pepper_ball");
                RecordNonLethalShotIfNeeded(pendingTrace.tMs, pendingTrace.actorId,
                                            pendingTrace.wepObj, wco, pendingTrace.wepName,
                                            pendingTrace.effGadget, fev, rawImpacts);
                g_sess.arch->events.push_back(std::move(fev));
                if (isPb && !pairedEarlyCloud) {
                    auto& q = g_sess.pendingPepperFireIdx[pendingTrace.actorId];
                    q.push_back(evIdx);
                    while (q.size() > 24) q.pop_front();
                    if (g_sess.forceProjDiscoverTicks < 4) g_sess.forceProjDiscoverTicks = 4;
                }
            }
        });
        g_inRecorder = false;
        g_inRecorderGuardEsp = 0;
    }
}

// Thin hot-path ProcessEvent trampoline (~32B stack frame, ~4ns fast-reject via 512-entry L1 FName::Index cache!):
// 99.95% of UE2 ProcessEvent calls bypass GuardedRun/setjmp/SafeGetNameW/_wcsicmp completely while lifecycle hooks
// (PreLevelChange / Destroyed / MissionEnded / PreQuickRoundRestart) remain active even when !g_sess.arch!
static void __attribute__((thiscall)) DetourProcessEvent(UObject* self, UFunction* fn, void* parms, void* result) {
    if (!g_inRecorder && !g_recShuttingDown.load(std::memory_order_acquire) &&
        g_breakerState.load(std::memory_order_acquire) == kBreakerClosed &&
        IsValidPtr(fn) && IsValidPtr(self)) {
        const int32_t fnNameIdx = ReadInt32(fn, 0x20);
        PeHookId hookId = PeHookId::Ignore;
        if (fnNameIdx > 0) {
            const auto& slot = g_peNameCache[static_cast<uint32_t>(fnNameIdx) & 511u];
            if (slot.nameIdx == fnNameIdx) {
                hookId = slot.hookId;
            } else {
                hookId = ClassifyAndCachePeFunction(fn, fnNameIdx);
            }
        } else {
            hookId = ClassifyAndCachePeFunction(fn, 0);
        }

        if (hookId != PeHookId::Ignore &&
            (g_sess.arch != nullptr || IsLifecyclePeHook(hookId)) &&
            !(hookId == PeHookId::DoorRpcSubcall && g_activeDoorRpcDepth <= 0)) {
            if (hookId == PeHookId::TraceFire) {
                DetourProcessEventPostTraceFire(self, fn, parms, result);
                return;
            }
            if (hookId == PeHookId::DoorRpc) {
                DetourProcessEventPostDoorRpc(self, fn, parms, result);
                return;
            }
            RunProcessEventPreInstant(self, fn, parms, hookId);
        }
    }
    if (g_origProcessEvent) {
        g_origProcessEvent(self, fn, parms, result);
    }
}

static BOOL WINAPI RecorderConsoleCtrlHandler(DWORD ctrlType) {
    if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_BREAK_EVENT ||
        ctrlType == CTRL_CLOSE_EVENT || ctrlType == CTRL_SHUTDOWN_EVENT) {
        // Runs on a dedicated OS console thread OUTSIDE the OS Loader Lock:
        // safely quiesce game thread, enqueue active round, and join g_writerThread to drain ALL pending rounds!
        g_recShuttingDown.store(true, std::memory_order_release);
        if (!g_exitFlushDone.exchange(true, std::memory_order_acq_rel)) {
            std::unique_ptr<RoundArchive> activeArch;
            {
                WinLockGuard slk(g_sessionLock);
                if (g_sess.arch) {
                    g_sess.arch->durationMs = CurRoundMs();
                    if (g_sess.clockAnchored &&
                        (g_sess.mpEndTailStartQpc != 0 || g_sess.spEndTriggeredByProcEv)) {
                        AppendRoundEndEventIfMissing(*g_sess.arch, g_sess.arch->durationMs);
                    }
                    if (g_sess.clockAnchored &&
                        g_sess.arch->durationMs >= static_cast<int32_t>(g_cfg.minRoundDurationSec * 1000.0f) &&
                        !g_sess.arch->units.empty() && g_sess.arch->frames.size() >= 2) {
                        activeArch = std::move(g_sess.arch);
                    } else {
                        g_sess.arch.reset();
                    }
                }
                ResetRoundEndTailState();
            }
            if (activeArch) {
                RecLog("Console shutdown: queueing active round (dur=%.1fs units=%zu frames=%zu)",
                       activeArch->durationMs * 0.001f, activeArch->units.size(), activeArch->frames.size());
                EnqueueRoundArchive(std::move(activeArch));
            }
            {
                WinLockGuard hlk(g_healthLock);
                g_health.recording = false;
                g_health.stopped = true;
            }
            SignalHealthWrite();
            if (g_writerThread) {
                g_writerStop.store(true, std::memory_order_release);
                if (g_writeEvent) SetEvent(g_writeEvent);
                WaitForSingleObject(g_writerThread, 4500);
            }
            WriteHealthJsonToDisk();
            CloseLog();
        }
    }
    return FALSE; // Allow server's own shutdown handler to proceed
}

static bool DetectRwoUsesSameZone() {
    auto scanFile = [](const std::wstring& path) -> int {
        FILE* fp = _wfopen(path.c_str(), L"rb");
        if (!fp) return -1;
        std::fseek(fp, 0, SEEK_END);
        const long sz = std::ftell(fp);
        std::fseek(fp, 0, SEEK_SET);
        if (sz <= 0 || sz > 4 * 1024 * 1024) {
            std::fclose(fp);
            return -1;
        }
        std::string buf(static_cast<size_t>(sz), '\0');
        const size_t rd = std::fread(&buf[0], 1, buf.size(), fp);
        std::fclose(fp);
        buf.resize(rd);
        const bool hasSameZone = (buf.find("Region.ZoneNumber == DamageSource.Region.ZoneNumber") != std::string::npos) ||
                                 (buf.find("ZoneNumber") != std::string::npos && buf.find("RadiusActors") != std::string::npos);
        return hasSameZone ? 1 : 0;
    };
    const int w = scanFile(GetWorkDirectory() + L"\\RWOSupport.u");
    if (w >= 0) return w == 1;
    const int d = scanFile(GetDllDirectory() + L"\\RWOSupport.u");
    return d == 1;
}

static bool DetectFlashUsesIndoorRadius() {
    auto scanFile = [](const std::wstring& path) -> int {
        FILE* fp = _wfopen(path.c_str(), L"rb");
        if (!fp) return -1;
        std::fseek(fp, 0, SEEK_END);
        const long sz = std::ftell(fp);
        std::fseek(fp, 0, SEEK_SET);
        if (sz <= 0 || sz > 16 * 1024 * 1024) {
            std::fclose(fp);
            return -1;
        }
        std::string buf(static_cast<size_t>(sz), '\0');
        const size_t rd = std::fread(&buf[0], 1, buf.size(), fp);
        std::fclose(fp);
        buf.resize(rd);
        // FR&BFHLR / SEF_FR / SEF-FRTE / FRTE2 FlashbangGrenadeProjectile::Detonated() declares local vector vCeilingChkr
        // and uses RadiusActors + SameZone when indoors; Vanilla / TSS (ContentExpansion) / SAS Mod ALWAYS use VisibleCollidingActors.
        const bool hasIndoorBypass = (buf.find("vCeilingChkr") != std::string::npos);
        return hasIndoorBypass ? 1 : 0;
    };
    const int w = scanFile(GetWorkDirectory() + L"\\SwatEquipment.u");
    if (w >= 0) return w == 1;
    const int d = scanFile(GetDllDirectory() + L"\\SwatEquipment.u");
    return d == 1;
}

// ============================================================================
// Lifecycle Entry Points
// ============================================================================
bool TryInstallRecorderHooks() {
    if (g_hooksInstalled.load(std::memory_order_acquire)) return true;
    WinLockGuard lk(g_hookLock);
    if (g_hooksInstalled.load(std::memory_order_acquire)) return true;

    HMODULE hCore = GetModuleHandleW(L"Core.dll");
    HMODULE hEngine = GetModuleHandleW(L"Engine.dll");
    if (!hCore || !hEngine) return false;

    g_fnGetName = reinterpret_cast<FnGetName>(GetProcAddress(hCore, "?GetName@UObject@@QBEPBGXZ"));
    g_fnGetOuter = reinterpret_cast<FnGetOuter>(GetProcAddress(hCore, "?GetOuter@UObject@@QBEPAV1@XZ"));
    g_fnGetClass = reinterpret_cast<FnGetClass>(GetProcAddress(hCore, "?GetClass@UObject@@QBEPAVUClass@@XZ"));
    g_fnIsA = reinterpret_cast<FnIsA>(GetProcAddress(hCore, "?IsA@UObject@@QBEHPAVUClass@@@Z"));
    g_fnUPropertyStaticClass = reinterpret_cast<FnStaticClass>(GetProcAddress(hCore, "?StaticClass@UProperty@@SAPAVUClass@@XZ"));
    g_fnUBoolPropertyStaticClass = reinterpret_cast<FnStaticClass>(GetProcAddress(hCore, "?StaticClass@UBoolProperty@@SAPAVUClass@@XZ"));
    g_fnFNameSafeString = reinterpret_cast<FnFNameSafeString>(GetProcAddress(hCore, "?SafeString@FName@@SAPBGW4EName@@@Z"));
    g_fnFNameGetMaxNames = reinterpret_cast<FnFNameGetMaxNames>(GetProcAddress(hCore, "?GetMaxNames@FName@@SAHXZ"));
    g_fnSingleLineCheck = reinterpret_cast<FnSingleLineCheck>(
        GetProcAddress(hEngine, "?SingleLineCheck@ULevel@@UAEHAAUFCheckResult@@PAVAActor@@ABVFVector@@2KV4@@Z"));
    g_fnPointRegion = reinterpret_cast<FnUModelPointRegion>(
        GetProcAddress(hEngine, "?PointRegion@UModel@@QBE?AUFPointRegion@@PAVAZoneInfo@@VFVector@@@Z"));
    g_fnMoverStaticClass = reinterpret_cast<FnStaticClass>(
        GetProcAddress(hEngine, "?StaticClass@AMover@@SAPAVUClass@@XZ"));
    g_fnSmGetRenderBBox = reinterpret_cast<FnPrimitiveGetRenderBBox>(
        GetProcAddress(hEngine, "?GetRenderBoundingBox@UStaticMesh@@UAE?AVFBox@@PBVAActor@@@Z"));
    g_fnModelGetRenderBBox = reinterpret_cast<FnPrimitiveGetRenderBBox>(
        GetProcAddress(hEngine, "?GetRenderBoundingBox@UModel@@UAE?AVFBox@@PBVAActor@@@Z"));
    g_rwoUsesSameZone = DetectRwoUsesSameZone();
    g_flashUsesIndoorRadius = DetectFlashUsesIndoorRadius();

    void* procTick = reinterpret_cast<void*>(GetProcAddress(hEngine, "?Tick@ULevel@@UAEXW4ELevelTick@@M@Z"));
    void* procFarMove = reinterpret_cast<void*>(GetProcAddress(hEngine, "?FarMoveActor@ULevel@@UAEHPAVAActor@@VFVector@@HHH@Z"));
    void* procPE = reinterpret_cast<void*>(GetProcAddress(hCore, "?ProcessEvent@UObject@@UAEXPAVUFunction@@PAX1@Z"));
    if (!g_fnGetName || !g_fnGetClass || !procTick || !procPE) {
        RecLog("Failed to resolve required UE2 exports (GetName=%p GetClass=%p Tick=%p PE=%p)",
               reinterpret_cast<void*>(g_fnGetName), reinterpret_cast<void*>(g_fnGetClass), procTick, procPE);
        return false;
    }

    if (!g_vehHandle) {
        g_vehHandle = AddVectoredExceptionHandler(1, &RecorderVehHandler);
    }

    // Start writer thread, console close handler & VEH handler BEFORE patching live engine functions
    g_processStartQpc.store(QpcNow(), std::memory_order_relaxed);
    StartWriterThread();
    SignalHealthWrite();
    SetConsoleCtrlHandler(&RecorderConsoleCtrlHandler, TRUE);

    void* prevTick = nullptr;
    if (!InstallChainedJmpDetour(g_patchLevelTick, static_cast<uint8_t*>(procTick),
                                 reinterpret_cast<void*>(&DetourLevelTick),
                                 *reinterpret_cast<void**>(&g_origLevelTick))) {
        RecLog("Failed to hook ULevel::Tick at %p (first byte=0x%02X)", procTick, static_cast<uint8_t*>(procTick)[0]);
        return false;
    }
    (void)prevTick;

    if (!InstallChainedJmpDetour(g_patchProcessEvent, static_cast<uint8_t*>(procPE),
                                 reinterpret_cast<void*>(&DetourProcessEvent),
                                 *reinterpret_cast<void**>(&g_origProcessEvent))) {
        RecLog("Warning: could not hook UObject::ProcessEvent (continuing with Tick-only polling)");
        g_origProcessEvent = reinterpret_cast<FnProcessEvent>(procPE);
    }

    if (procFarMove) {
        if (!InstallChainedJmpDetour(g_patchFarMoveActor, static_cast<uint8_t*>(procFarMove),
                                     reinterpret_cast<void*>(&DetourFarMoveActor),
                                     *reinterpret_cast<void**>(&g_origFarMoveActor))) {
            RecLog("Warning: could not hook ULevel::FarMoveActor (falling back to 3D raycast)");
            g_origFarMoveActor = nullptr;
        }
    }

    InstallStaticMeshCycleGuardRec(hEngine);

    int smGuardCount = 0;
    unsigned smGuardMask = 0;
    for (int i = 0; i < kSmGuardSlotCount; ++i) {
        if (g_patchSmCheckNodes[i].active) {
            ++smGuardCount;
            smGuardMask |= (1u << i);
        }
    }

    g_everInitialized.store(true, std::memory_order_release);
    g_hooksInstalled.store(true, std::memory_order_release);
    RecLog("Swat4ReplayRec (msimg32.dll) active: Instance='%s' ServerTag='%s' WorkDir='%s' DllDir='%s' Hz=%.1f Suspects=%d Hostages=%d Officers=%d Gadgets=%d Loadouts=%d SingleLineCheck=%p PointRegion=%p RwoSameZone=%d FlashIndoorRad=%d FarMoveActor=%p SmCycleGuard=%d/3(mask=0x%X off=0x%X depth=%d visits=%d) VEH=%p",
           WideToUtf8(g_cfg.instanceKey).c_str(), WideToUtf8(g_cfg.serverTag).c_str(),
           WideToUtf8(GetWorkDirectory()).c_str(), WideToUtf8(GetDllDirectory()).c_str(),
           g_cfg.sampleHz, g_cfg.recordSuspects ? 1 : 0, g_cfg.recordHostages ? 1 : 0,
           g_cfg.recordOfficers ? 1 : 0, g_cfg.recordGadgets ? 1 : 0,
           g_cfg.recordLoadouts ? 1 : 0, reinterpret_cast<void*>(g_fnSingleLineCheck),
           reinterpret_cast<void*>(g_fnPointRegion), g_rwoUsesSameZone ? 1 : 0,
           g_flashUsesIndoorRadius ? 1 : 0,
           reinterpret_cast<void*>(g_origFarMoveActor),
           smGuardCount, smGuardMask,
           g_smCollisionNodesOff >= 0 ? static_cast<unsigned>(g_smCollisionNodesOff) : 0u,
           kMaxSmDepth, kMaxSmVisits,
           g_vehHandle);
    return true;
}

void FlushActiveRoundOnExit() {
    // Called from DllMain(DLL_PROCESS_DETACH, lpReserved != nullptr) UNDER OS Loader Lock!
    // Never block on CRITICAL_SECTIONs that may have been held by terminated worker threads!
    g_recShuttingDown.store(true, std::memory_order_release);
    if (!g_everInitialized.load(std::memory_order_acquire)) return;
    if (g_exitFlushDone.exchange(true, std::memory_order_acq_rel)) return;

    std::deque<std::unique_ptr<RoundArchive>> pendingQueued;
    if (g_writeQueueLock.TryLock()) {
        pendingQueued.swap(g_writeQueue);
        g_writeQueueLock.Unlock();
    }

    std::unique_ptr<RoundArchive> activeArch;
    if (g_sessionLock.TryLock()) {
        if (g_sess.arch) {
            g_sess.arch->durationMs = CurRoundMs();
            if (g_sess.clockAnchored &&
                (g_sess.mpEndTailStartQpc != 0 || g_sess.spEndTriggeredByProcEv)) {
                AppendRoundEndEventIfMissing(*g_sess.arch, g_sess.arch->durationMs);
            }
            if (g_sess.clockAnchored &&
                g_sess.arch->durationMs >= static_cast<int32_t>(g_cfg.minRoundDurationSec * 1000.0f) &&
                !g_sess.arch->units.empty() && g_sess.arch->frames.size() >= 2) {
                activeArch = std::move(g_sess.arch);
            } else {
                g_sess.arch.reset();
            }
        }
        ResetRoundEndTailState();
        g_sessionLock.Unlock();
    }

    // Only write if health/log locks are uncontended (prevents Loader-Lock deadlock if ExitProcess killed g_writerThread!)
    if (g_healthLock.TryLock()) {
        g_health.recording = false;
        g_health.stopped = true;
        g_healthLock.Unlock();
        if (g_logLock.TryLock()) {
            g_logLock.Unlock();
            for (auto& qa : pendingQueued) {
                if (qa) WriteRoundJsonToDisk(*qa);
            }
            if (activeArch) {
                WriteRoundJsonToDisk(*activeArch);
            }
            WriteHealthJsonToDisk();
            CloseLog();
        }
    }
}

void ShutdownRecorderHooks() {
    // Called from DllMain(DLL_PROCESS_DETACH, lpReserved == nullptr) under OS Loader Lock.
    // Remove detours cleanly without calling WaitForSingleObject on worker threads under Loader Lock!
    g_recShuttingDown.store(true, std::memory_order_release);
    if (!g_hookLock.TryLock()) return;
    for (int i = kSmGuardSlotCount - 1; i >= 0; --i) {
        RemoveDetour(g_patchSmCheckNodes[i]);
    }
    RemoveDetour(g_patchFarMoveActor);
    RemoveDetour(g_patchProcessEvent);
    RemoveDetour(g_patchLevelTick);
    g_writerStop.store(true, std::memory_order_release);
    if (g_writeEvent) SetEvent(g_writeEvent);
    if (g_vehHandle) {
        RemoveVectoredExceptionHandler(g_vehHandle);
        g_vehHandle = nullptr;
    }
    g_hooksInstalled.store(false, std::memory_order_release);
    g_hookLock.Unlock();
    FlushActiveRoundOnExit();
}

} // namespace swat4rec
