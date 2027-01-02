#include "scanner_hook.h"
#include "config.h"
#include "mover_geom.h"
#include "win_lock.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <deque>
#include <memory>
#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace swat4mapscan {

// ============================================================================
// Verified UE2 binary-compatible types across SWAT4 1.1, SWAT4X, SEF, FR, FRTE
// ============================================================================
struct UObject;
struct UClass;
struct UFunction;
struct APlayerController;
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

// Verified sizeof(FCheckResult) == 0x60 in Engine.dll; pad to 128 bytes for safety.
struct alignas(16) FCheckResult {
    FCheckResult* Next;   // +0x00
    AActor* Actor;        // +0x04
    FVector Location;     // +0x08
    FVector Normal;       // +0x14
    void* Primitive;      // +0x20
    float Time;           // +0x24
    uint8_t Tail[0x58];   // +0x28..0x7F
};

static_assert(offsetof(FCheckResult, Actor) == 0x04, "FCheckResult::Actor offset");
static_assert(offsetof(FCheckResult, Location) == 0x08, "FCheckResult::Location offset");
static_assert(offsetof(FCheckResult, Normal) == 0x14, "FCheckResult::Normal offset");
static_assert(offsetof(FCheckResult, Time) == 0x24, "FCheckResult::Time offset");

// UE2 Core.dll / Engine.dll exported function types (32-bit x86 MSVC __thiscall ABI)
using FnProcessEvent = void (__attribute__((thiscall)) *)(UObject* self, UFunction* fn, void* parms, void* result);
using FnGetName = const wchar_t* (__attribute__((thiscall)) *)(const UObject* self);
using FnGetOuter = UObject* (__attribute__((thiscall)) *)(const UObject* self);
using FnGetClass = UClass* (__attribute__((thiscall)) *)(const UObject* self);
using FnIsA = int32_t (__attribute__((thiscall)) *)(const UObject* self, UClass* someClass);
using FnFindFunction = UFunction* (__attribute__((thiscall)) *)(UObject* self, FName name, int32_t global);
using FnFNameCtor = void (__attribute__((thiscall)) *)(FName* self, const wchar_t* name, int32_t findType);
using FnFStringCtorW = void (__attribute__((thiscall)) *)(FString* self, const wchar_t* src);
using FnFStringDtor = void (__attribute__((thiscall)) *)(FString* self);
using FnStaticClass = UClass* (*)();
using FnFNameSafeString = const wchar_t* (*)(int32_t nameIndex);
using FnFNameGetMaxNames = int32_t (*)();
using FnPrimitiveGetRenderBBox = swat4mover::FBox* (__attribute__((thiscall)) *)(void* prim, swat4mover::FBox* outBox, const AActor* owner);
using FnPlayerTick = void (__attribute__((thiscall)) *)(APlayerController* self, float deltaTime);
using FnSingleLineCheck = int32_t (__attribute__((thiscall)) *)(
    ULevel* level, FCheckResult* hit, AActor* sourceActor,
    const FVector* end, const FVector* start, uint32_t traceFlags, FVector extent);
using FnStaticMeshCheckNode = int32_t (__attribute__((thiscall)) *)(void* checkObj, uint32_t nodeIdx);

constexpr int kSmGuardSlotCount = 3;
constexpr int32_t kMaxSmDepth = 256;
constexpr int32_t kMaxSmVisits = 8192;

// Verified UE2 reflection struct offsets (SWAT4 1.1 / SWAT4X / SEF / FR / FRTE)
constexpr int32_t kOff_UObject_Outer = 0x18;
constexpr int32_t kOff_UField_SuperField = 0x28;
constexpr int32_t kOff_UField_Next = 0x2C;
constexpr int32_t kOff_UStruct_Children = 0x40;
constexpr int32_t kOff_UProperty_Offset = 0x50;
constexpr int32_t kOff_UBoolProperty_BitMask = 0x74;

// Verified SWAT4 Engine.dll trace flags:
// TRACE_Level(0x4) | TRACE_LevelGeometry(0x80) = 0x0084
// Hits static BSP walls/floors/ceilings + StaticMesh fixed architecture/cover + BlockingVolume(bWorldGeometry=true),
// while automatically ignoring SwatDoor, DoorBufferVolume, TriggerVolume, PhysicsVolume, and Pawns!
constexpr uint32_t kTraceFlagsStaticWorld = 0x0084u;
// Fallback flags for rare custom maps using BlockingVolumePawnsOnly (bWorldGeometry=false) as stair ramps:
// TRACE_Level(0x4) | TRACE_LevelGeometry(0x80) | TRACE_Volumes(0x8) | TRACE_Blocking(0x40) = 0x00CC
constexpr uint32_t kTraceFlagsBlockingVolumes = 0x00CCu;
// Tiny non-zero extent (0.5 UU ~ 1 cm) forces UE2 SingleLineCheck onto the bBlockNonZeroExtentTraces path:
// hits BlockingVolume (bIsStairs=true stair ramps, fire-escape landings/railings) & shoot-through metal grating
// StaticMeshes (bBlockZeroExtentTraces=false, bBlockNonZeroExtentTraces=true) without snagging parallel walls!
constexpr FVector kWalkTraceExtent{0.5f, 0.5f, 0.5f};

struct ResolvedOffsets {
    bool valid = false;
    int32_t pcPawn = -1;
    int32_t pcHudPage = -1;
    int32_t hudChatPanel = -1;
    int32_t actorLoc = 0x174;
    int32_t actorRot = -1;
    int32_t actorXLevel = 0xB0;
    int32_t actorLevel = -1;
    int32_t actorDeleteMeOff = -1;
    uint32_t actorDeleteMeMask = 0;
    int32_t actorHiddenOff = -1;
    uint32_t actorHiddenMask = 0;
    int32_t actorColRadius = -1;
    int32_t actorColHeight = -1;
    int32_t actorRegion = -1;
    int32_t actorDrawType = -1;
    int32_t actorStaticMesh = -1;
    int32_t actorBrush = -1;
    int32_t actorDrawScale = -1;
    int32_t actorDrawScale3D = -1;
    int32_t actorPrePivot = -1;
    int32_t actorPhysics = -1;
    int32_t actorRotRate = -1;
    int32_t actorTag = -1;
    int32_t actorCollideOff = -1;
    uint32_t actorCollideMask = 0;
    int32_t actorBlockActorsOff = -1;
    uint32_t actorBlockActorsMask = 0;
    int32_t actorBlockPlayersOff = -1;
    uint32_t actorBlockPlayersMask = 0;
    int32_t actorWorldGeomOff = -1;
    uint32_t actorWorldGeomMask = 0;
    int32_t actorBlockZeroOff = -1;
    uint32_t actorBlockZeroMask = 0;
    int32_t actorBlockNonZeroOff = -1;
    uint32_t actorBlockNonZeroMask = 0;
    int32_t levelNavList = -1;
    int32_t levelTitle = -1;
    int32_t navNext = -1;
};

struct MoverClassOffsets {
    bool resolved = false;
    int32_t basePos = -1;
    int32_t baseRot = -1;
    int32_t keyPos = -1;
    int32_t keyRot = -1;
    int32_t numKeys = -1;
    int32_t keyNum = -1;
    int32_t moveTime = -1;
    int32_t stayOpenTime = -1;
    int32_t dmgTrigOff = -1;
    uint32_t dmgTrigMask = 0;
    int32_t trigOnceOff = -1;
    uint32_t trigOnceMask = 0;
};

struct DetourPatch {
    uint8_t* target = nullptr;
    uint8_t* trampoline = nullptr;
    uint8_t savedBytes[16] = {};
    size_t patchLen = 0;
    bool chained = false;
    bool active = false;
};

// ============================================================================
// Global state (game thread only after hook installation)
// ============================================================================
static WinLock g_hookLock;
static std::atomic<bool> g_hooksInstalled{false};
static bool g_configLoaded = false;
static ScanConfig g_cfg;

static FnProcessEvent g_fnProcessEvent = nullptr;
static FnGetName g_fnGetName = nullptr;
static FnGetOuter g_fnGetOuter = nullptr;
static FnGetClass g_fnGetClass = nullptr;
static FnIsA g_fnIsA = nullptr;
static FnFindFunction g_fnFindFunction = nullptr;
static FnFNameCtor g_fnFNameCtor = nullptr;
static FnFStringCtorW g_fnFStringCtorW = nullptr;
static FnFStringDtor g_fnFStringDtor = nullptr;
static FnStaticClass g_fnUPropertyStaticClass = nullptr;
static FnStaticClass g_fnUBoolPropertyStaticClass = nullptr;
static FnStaticClass g_fnMoverStaticClass = nullptr;
static FnFNameSafeString g_fnFNameSafeString = nullptr;
static FnFNameGetMaxNames g_fnFNameGetMaxNames = nullptr;
static FnPrimitiveGetRenderBBox g_fnSmGetRenderBBox = nullptr;
static FnPrimitiveGetRenderBBox g_fnModelGetRenderBBox = nullptr;
static FnPrimitiveGetRenderBBox g_fnSmGetCollisionBBox = nullptr;
static FnPrimitiveGetRenderBBox g_fnModelGetCollisionBBox = nullptr;
static FnSingleLineCheck g_fnSingleLineCheck = nullptr;

static DetourPatch g_patchPlayerTick;
static FnPlayerTick g_origPlayerTick = nullptr;
static DetourPatch g_patchSmCheckNodes[kSmGuardSlotCount];
static FnStaticMeshCheckNode g_origSmCheckNodes[kSmGuardSlotCount] = {};
static int32_t g_smCollisionNodesOff = -1;
static DWORD g_gameThreadId = 0;
static int32_t g_smCheckDepth[kSmGuardSlotCount] = {};
static int32_t g_smCheckVisits[kSmGuardSlotCount] = {};
static void* g_smStackCheckObj[kSmGuardSlotCount] = {};
static uint16_t g_smStackNodes[kSmGuardSlotCount][kMaxSmDepth] = {};
static bool g_inMapScan = false;
static std::atomic<uint64_t> g_smCycleGuardsHit{0};
static std::atomic<uint64_t> g_smCycleGuardsHitBySlot[kSmGuardSlotCount] = {};

// Scan-scoped O(1) cache of proven cyclic (UStaticMesh*, parentNodeIdx, childNodeIdx) back-edges.
// Cleared via RAII on scan entry & exit so freed UStaticMesh* pointers are never reused across map loads.
// Keying on the EXACT back-edge (parent -> child) instead of the node alone guarantees that even if a
// corrupted mesh includes root node 0 in a cycle alongside valid sibling children, 100% of valid triangles
// and sibling subtrees STILL execute normally while cutting repeat cycle walks from 8,192 nodes to ~2 ns!
class CyclicNodeCache {
public:
    static constexpr size_t kCap = 2048;
    static constexpr size_t kMask = kCap - 1;
    static constexpr size_t kMaxFill = 1536;

    void clear() noexcept {
        std::memset(keys_, 0, sizeof(keys_));
        count_ = 0;
    }

    static inline uint64_t MakeKey(const void* mesh, uint16_t parentIdx, uint16_t nodeIdx) noexcept {
        static_assert(sizeof(uintptr_t) == 4, "SWAT4 scanner targets Win32 x86");
        return (static_cast<uint64_t>(reinterpret_cast<uintptr_t>(mesh)) << 32) |
               (static_cast<uint64_t>(parentIdx) << 16) |
               static_cast<uint64_t>(nodeIdx);
    }

    static inline size_t HashKey(uint64_t k) noexcept {
        k ^= k >> 33;
        k *= 0xff51afd7ed558ccdULL;
        k ^= k >> 33;
        return static_cast<size_t>(k) & kMask;
    }

    bool contains(const void* mesh, uint16_t parentIdx, uint16_t nodeIdx) const noexcept {
        if (count_ == 0 || !mesh) return false;
        const uint64_t key = MakeKey(mesh, parentIdx, nodeIdx);
        size_t idx = HashKey(key);
        for (size_t step = 0; step < 16; ++step) {
            const uint64_t cur = keys_[idx];
            if (cur == 0) return false;
            if (cur == key) return true;
            idx = (idx + 1) & kMask;
        }
        return false;
    }

    void insert(const void* mesh, uint16_t parentIdx, uint16_t nodeIdx) noexcept {
        if (!mesh || count_ >= kMaxFill) return;
        const uint64_t key = MakeKey(mesh, parentIdx, nodeIdx);
        size_t idx = HashKey(key);
        for (size_t step = 0; step < 16; ++step) {
            const uint64_t cur = keys_[idx];
            if (cur == key) return;
            if (cur == 0) {
                keys_[idx] = key;
                ++count_;
                return;
            }
            idx = (idx + 1) & kMask;
        }
    }

    size_t size() const noexcept { return count_; }

private:
    uint64_t keys_[kCap] = {};
    size_t count_ = 0;
};

static CyclicNodeCache g_cyclicNodeCache;

struct ScanCycleCacheScope {
    ScanCycleCacheScope() noexcept {
        g_cyclicNodeCache.clear();
        g_inMapScan = true;
    }
    ~ScanCycleCacheScope() noexcept {
        g_inMapScan = false;
        g_cyclicNodeCache.clear();
    }
};

static ResolvedOffsets g_off;
static MoverClassOffsets g_moverOff;
static APlayerController* g_localPC = nullptr;
static ULevel* g_lastXLevel = nullptr;
static uint64_t g_levelEnteredMs = 0;
static bool g_levelAutoScanned = false;

static UFunction* g_fnClientMessage = nullptr;
static UFunction* g_fnGetHUDPage = nullptr;
static UFunction* g_fnConsoleCommand = nullptr;
static int32_t g_eventTypeNameIdx = 0;

static bool g_scanKeyWasDown = false;
static bool g_batchKeyWasDown = false;
static bool g_reloadKeyWasDown = false;

// Batch scan state (F10)
static bool g_batchActive = false;
static std::vector<std::string> g_batchMaps;
static size_t g_batchIdx = 0;
static bool g_batchWaitingTravel = false;
static ULevel* g_batchPrevLevel = nullptr;
static uint64_t g_batchTravelSentMs = 0;

// ============================================================================
// Safe memory helpers
// ============================================================================
static inline bool IsValidPtr(const void* p) noexcept {
    const uintptr_t v = reinterpret_cast<uintptr_t>(p);
    return v >= 0x10000u && v < 0xFFFE0000u;
}

static bool IsReadableRange(const void* ptr, size_t bytes) noexcept {
    if (!IsValidPtr(ptr) || bytes == 0) return false;
    const uintptr_t start = reinterpret_cast<uintptr_t>(ptr);
    const uintptr_t end = start + bytes;
    if (end < start) return false;

    uintptr_t cur = start;
    while (cur < end) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(cur), &mbi, sizeof(mbi)) == 0) {
            return false;
        }
        if (mbi.State != MEM_COMMIT) return false;
        const DWORD prot = mbi.Protect & 0xFFu;
        const bool readable = (prot == PAGE_READONLY ||
                               prot == PAGE_READWRITE ||
                               prot == PAGE_WRITECOPY ||
                               prot == PAGE_EXECUTE_READ ||
                               prot == PAGE_EXECUTE_READWRITE ||
                               prot == PAGE_EXECUTE_WRITECOPY);
        if (!readable || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
            return false;
        }
        const uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (regionEnd <= cur) return false;
        cur = regionEnd;
    }
    return true;
}

static inline void* ReadPtr(const void* base, int32_t offset) noexcept {
    if (!IsValidPtr(base) || offset < 0) return nullptr;
    void* val = nullptr;
    std::memcpy(&val, static_cast<const uint8_t*>(base) + offset, sizeof(val));
    return val;
}

static inline int32_t ReadInt32(const void* base, int32_t offset) noexcept {
    int32_t v = 0;
    if (!IsValidPtr(base) || offset < 0) return 0;
    std::memcpy(&v, static_cast<const uint8_t*>(base) + offset, sizeof(v));
    return v;
}

static inline uint8_t ReadByte(const void* base, int32_t offset) noexcept {
    if (!IsValidPtr(base) || offset < 0) return 0;
    return *(static_cast<const uint8_t*>(base) + offset);
}

static inline float ReadFloat(const void* base, int32_t offset) noexcept {
    float v = 0.0f;
    if (!IsValidPtr(base) || offset < 0) return 0.0f;
    std::memcpy(&v, static_cast<const uint8_t*>(base) + offset, sizeof(v));
    return v;
}

static inline FVector ReadVec(const void* base, int32_t offset) noexcept {
    FVector v{0.0f, 0.0f, 0.0f};
    if (!IsValidPtr(base) || offset < 0) return v;
    std::memcpy(&v, static_cast<const uint8_t*>(base) + offset, sizeof(v));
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

static std::string WideToUtf8(const wchar_t* w) {
    if (!w || !w[0]) return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) return std::string();
    std::string out(static_cast<size_t>(len - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &out[0], len, nullptr, nullptr);
    return out;
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (len <= 1) return std::wstring();
    std::wstring out(static_cast<size_t>(len - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &out[0], len);
    return out;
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

static std::string SanitizeFilename(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (unsigned char c : raw) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            out.push_back('_');
        }
    }
    while (!out.empty() && (out.back() == '.' || out.back() == '_')) out.pop_back();
    if (out.empty()) out = "UnknownMap";
    return out;
}

static bool IsCurrentProcessForeground() noexcept {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD fgPid = 0;
    GetWindowThreadProcessId(fg, &fgPid);
    return fgPid == GetCurrentProcessId();
}

static bool EnsureDirectoryTreeW(const std::wstring& dirPath) {
    if (dirPath.empty()) return false;
    if (CreateDirectoryW(dirPath.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS) {
        return true;
    }
    size_t pos = dirPath.find_last_of(L"\\/");
    if (pos != std::wstring::npos && pos > 2) {
        EnsureDirectoryTreeW(dirPath.substr(0, pos));
    }
    return CreateDirectoryW(dirPath.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

// ============================================================================
// Inline Detour Helpers
// ============================================================================
static bool IsAddressInModule(HMODULE mod, const uint8_t* addr) noexcept {
    if (!mod || !addr) return false;
    const auto* base = reinterpret_cast<const uint8_t*>(mod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    const uintptr_t lo = reinterpret_cast<uintptr_t>(base);
    const uintptr_t hi = lo + nt->OptionalHeader.SizeOfImage;
    const uintptr_t p = reinterpret_cast<uintptr_t>(addr);
    return p >= lo && p < hi;
}

static uint8_t* ResolveLocalJumpThunk(HMODULE mod, void* proc) noexcept {
    if (!proc) return nullptr;
    auto* p = static_cast<uint8_t*>(proc);
    for (int hop = 0; hop < 4; ++hop) {
        if (p[0] == 0xE9) {
            int32_t rel = 0;
            std::memcpy(&rel, p + 1, sizeof(rel));
            uint8_t* next = p + 5 + rel;
            if (!IsAddressInModule(mod, next)) break;
            p = next;
        } else {
            break;
        }
    }
    return p;
}

static bool InstallDetour(DetourPatch& patch, uint8_t* target, size_t stealLen, void* detourFn) {
    if (!target || stealLen < 5 || stealLen > 12 || !detourFn) return false;
    auto* tramp = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!tramp) return false;

    std::memcpy(patch.savedBytes, target, stealLen);
    std::memcpy(tramp, target, stealLen);
    tramp[stealLen] = 0xE9;
    int32_t backRel = static_cast<int32_t>((target + stealLen) - (tramp + stealLen + 5));
    std::memcpy(tramp + stealLen + 1, &backRel, sizeof(backRel));
    FlushInstructionCache(GetCurrentProcess(), tramp, stealLen + 5);

    DWORD oldProt = 0;
    if (!VirtualProtect(target, stealLen, PAGE_EXECUTE_READWRITE, &oldProt)) {
        VirtualFree(tramp, 0, MEM_RELEASE);
        return false;
    }
    target[0] = 0xE9;
    int32_t fwdRel = static_cast<int32_t>(static_cast<uint8_t*>(detourFn) - (target + 5));
    std::memcpy(target + 1, &fwdRel, sizeof(fwdRel));
    for (size_t i = 5; i < stealLen; ++i) target[i] = 0x90;

    DWORD dummy = 0;
    VirtualProtect(target, stealLen, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, stealLen);

    patch.target = target;
    patch.trampoline = tramp;
    patch.patchLen = stealLen;
    patch.chained = false;
    patch.active = true;
    return true;
}

// Chained detour over an existing external 5-byte relative JMP (0xE9 rel32),
// e.g. placed by ddraw.dll (Swat4Smooth) or msimg32.dll. Publishes outPrevTarget BEFORE
// atomically patching the rel32 displacement so concurrent callers never observe null.
static bool InstallChainedJmpDetour(DetourPatch& patch, uint8_t* target, void* detourFn, void*& outPrevTarget) {
    if (!target || !detourFn || target[0] != 0xE9) return false;

    int32_t oldRel = 0;
    std::memcpy(&oldRel, target + 1, sizeof(oldRel));
    uint8_t* prevTarget = target + 5 + oldRel;
    if (!IsValidPtr(prevTarget)) return false;

    std::memcpy(patch.savedBytes, target, 5);
    outPrevTarget = prevTarget;
    std::atomic_thread_fence(std::memory_order_release);

    DWORD oldProt = 0;
    if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &oldProt)) {
        outPrevTarget = nullptr;
        return false;
    }
    const LONG newRel = static_cast<LONG>(static_cast<uint8_t*>(detourFn) - (target + 5));
    InterlockedExchange(reinterpret_cast<volatile LONG*>(target + 1), newRel);
    DWORD dummy = 0;
    VirtualProtect(target, 5, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, 5);

    patch.target = target;
    patch.trampoline = nullptr;
    patch.patchLen = 5;
    patch.chained = true;
    patch.active = true;
    return true;
}

static void RemoveDetour(DetourPatch& patch) {
    if (!patch.active || !patch.target) return;
    DWORD oldProt = 0;
    if (VirtualProtect(patch.target, patch.patchLen, PAGE_EXECUTE_READWRITE, &oldProt)) {
        std::memcpy(patch.target, patch.savedBytes, patch.patchLen);
        DWORD dummy = 0;
        VirtualProtect(patch.target, patch.patchLen, oldProt, &dummy);
        FlushInstructionCache(GetCurrentProcess(), patch.target, patch.patchLen);
    }
    if (patch.trampoline) {
        VirtualFree(patch.trampoline, 0, MEM_RELEASE);
        patch.trampoline = nullptr;
    }
    patch.active = false;
}

// ============================================================================
// UE2 Reflection Helpers
// ============================================================================
static bool FindPropertyInClass(UClass* startClass, const wchar_t* propName,
                                int32_t& outOffset, uint32_t* outBitMask = nullptr) {
    if (!IsValidPtr(startClass) || !propName || !g_fnGetName || !g_fnIsA || !g_fnUPropertyStaticClass) {
        return false;
    }
    UClass* clsProp = g_fnUPropertyStaticClass();
    UClass* clsBool = g_fnUBoolPropertyStaticClass ? g_fnUBoolPropertyStaticClass() : nullptr;
    if (!IsValidPtr(clsProp)) return false;

    UObject* curStruct = reinterpret_cast<UObject*>(startClass);
    for (int depth = 0; depth < 32 && IsValidPtr(curStruct); ++depth) {
        UObject* field = static_cast<UObject*>(ReadPtr(curStruct, kOff_UStruct_Children));
        for (int steps = 0; steps < 4096 && IsValidPtr(field); ++steps) {
            if (g_fnIsA(field, clsProp)) {
                const wchar_t* name = g_fnGetName(field);
                if (name && _wcsicmp(name, propName) == 0) {
                    int32_t off = ReadInt32(field, kOff_UProperty_Offset);
                    if (off >= 0 && off < 0x4000) {
                        outOffset = off;
                        if (outBitMask) {
                            uint32_t mask = 0;
                            if (IsValidPtr(clsBool) && g_fnIsA(field, clsBool)) {
                                mask = static_cast<uint32_t>(ReadInt32(field, kOff_UBoolProperty_BitMask));
                            }
                            *outBitMask = mask;
                        }
                        return true;
                    }
                }
            }
            field = static_cast<UObject*>(ReadPtr(field, kOff_UField_Next));
        }
        curStruct = static_cast<UObject*>(ReadPtr(curStruct, kOff_UField_SuperField));
    }
    return false;
}

static bool ClassInheritsNameI(UClass* cls, const wchar_t* targetName) {
    if (!IsValidPtr(cls) || !targetName || !g_fnGetName) return false;
    UObject* cur = reinterpret_cast<UObject*>(cls);
    for (int depth = 0; depth < 32 && IsValidPtr(cur); ++depth) {
        const wchar_t* nm = g_fnGetName(cur);
        if (nm && _wcsicmp(nm, targetName) == 0) return true;
        cur = static_cast<UObject*>(ReadPtr(cur, kOff_UField_SuperField));
    }
    return false;
}

static bool ClassNameContainsI(UClass* cls, const wchar_t* needle) {
    if (!IsValidPtr(cls) || !needle || !g_fnGetName) return false;
    const wchar_t* nm = g_fnGetName(reinterpret_cast<const UObject*>(cls));
    if (!nm) return false;
    const size_t nlen = std::wcslen(needle);
    const size_t hlen = std::wcslen(nm);
    if (hlen < nlen) return false;
    for (size_t i = 0; i + nlen <= hlen; ++i) {
        bool ok = true;
        for (size_t j = 0; j < nlen; ++j) {
            wchar_t a = nm[i + j];
            wchar_t b = needle[j];
            if (a >= L'A' && a <= L'Z') a = static_cast<wchar_t>(a + 32);
            if (b >= L'A' && b <= L'Z') b = static_cast<wchar_t>(b + 32);
            if (a != b) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

static UFunction* FindUFunctionByName(UObject* obj, const wchar_t* name) {
    if (!IsValidPtr(obj) || !name || !g_fnFNameCtor || !g_fnFindFunction) return nullptr;
    FName fnName{0};
    g_fnFNameCtor(&fnName, name, 0 /* FNAME_Find */);
    if (fnName.Index == 0) return nullptr;
    UFunction* fn = g_fnFindFunction(obj, fnName, 1);
    if (!fn) fn = g_fnFindFunction(obj, fnName, 0);
    return fn;
}

static int32_t FindFNameIndex(const wchar_t* name) {
    if (!name || !g_fnFNameCtor) return 0;
    FName fnName{0};
    g_fnFNameCtor(&fnName, name, 0 /* FNAME_Find */);
    return fnName.Index;
}

static UObject* SafeGetOuter(UObject* obj) {
    if (!IsValidPtr(obj)) return nullptr;
    if (g_fnGetOuter) return g_fnGetOuter(obj);
    return static_cast<UObject*>(ReadPtr(obj, kOff_UObject_Outer));
}

static std::string ReadFStringProp(const void* obj, int32_t off) {
    if (!IsValidPtr(obj) || off < 0) return std::string();
    FString fs{};
    std::memcpy(&fs, static_cast<const uint8_t*>(obj) + off, sizeof(fs));
    if (!IsValidPtr(fs.Data) || fs.ArrayNum <= 1 || fs.ArrayNum > 1024) return std::string();
    if (!IsReadableRange(fs.Data, static_cast<size_t>(fs.ArrayNum) * sizeof(wchar_t))) return std::string();
    return WideToUtf8(fs.Data);
}

static std::string ReadFNameProp(const void* obj, int32_t off) {
    if (!IsValidPtr(obj) || off < 0 || !g_fnFNameSafeString) return std::string();
    const int32_t idx = ReadInt32(obj, off);
    if (idx <= 0) return std::string();
    if (g_fnFNameGetMaxNames) {
        const int32_t maxN = g_fnFNameGetMaxNames();
        if (maxN <= 0 || idx >= maxN) return std::string();
    } else if (idx > 500000) {
        return std::string();
    }
    const wchar_t* w = g_fnFNameSafeString(idx);
    if (!IsValidPtr(w) || !w[0]) return std::string();
    std::string s = WideToUtf8(w);
    if (s == "None" || s == "none") return std::string();
    return s;
}

static void EnsureMoverOffsetsResolved(UClass* moverCls) {
    if (g_moverOff.resolved || !IsValidPtr(moverCls)) return;
    MoverClassOffsets m{};
    FindPropertyInClass(moverCls, L"BasePos", m.basePos);
    FindPropertyInClass(moverCls, L"BaseRot", m.baseRot);
    FindPropertyInClass(moverCls, L"KeyPos", m.keyPos);
    FindPropertyInClass(moverCls, L"KeyRot", m.keyRot);
    FindPropertyInClass(moverCls, L"NumKeys", m.numKeys);
    FindPropertyInClass(moverCls, L"KeyNum", m.keyNum);
    FindPropertyInClass(moverCls, L"MoveTime", m.moveTime);
    FindPropertyInClass(moverCls, L"StayOpenTime", m.stayOpenTime);
    FindPropertyInClass(moverCls, L"bDamageTriggered", m.dmgTrigOff, &m.dmgTrigMask);
    FindPropertyInClass(moverCls, L"bTriggerOnceOnly", m.trigOnceOff, &m.trigOnceMask);
    m.resolved = true;
    g_moverOff = m;
    ScanLog("Resolved Mover offsets: BasePos=0x%X BaseRot=0x%X KeyPos=0x%X KeyRot=0x%X NumKeys=0x%X KeyNum=0x%X",
            m.basePos, m.baseRot, m.keyPos, m.keyRot, m.numKeys, m.keyNum);
}

static bool IsActorInSkyZone(AActor* a) noexcept {
    if (!IsValidPtr(a) || g_off.actorRegion < 0 || !g_fnGetClass) return false;
    void* zone = ReadPtr(a, g_off.actorRegion);
    if (!IsValidPtr(zone)) return false;
    UClass* zcls = g_fnGetClass(reinterpret_cast<const UObject*>(zone));
    return IsValidPtr(zcls) && ClassInheritsNameI(zcls, L"SkyZoneInfo");
}

static bool IsActorEmbeddedInSolidBsp(AActor* a) noexcept {
    if (!IsValidPtr(a) || g_off.actorRegion < 0) return false;
    const int32_t iLeaf = ReadInt32(a, g_off.actorRegion + 4);
    const uint8_t zoneNum = ReadByte(a, g_off.actorRegion + 8);
    return (iLeaf < 0 && zoneNum == 0);
}

static void EnsureOffsetsResolved(APlayerController* pc) {
    if (g_off.valid || !IsValidPtr(pc) || !g_fnGetClass) return;
    UClass* pcCls = g_fnGetClass(reinterpret_cast<const UObject*>(pc));
    if (!IsValidPtr(pcCls)) return;

    ResolvedOffsets r{};
    FindPropertyInClass(pcCls, L"Pawn", r.pcPawn);
    FindPropertyInClass(pcCls, L"Location", r.actorLoc);
    FindPropertyInClass(pcCls, L"Rotation", r.actorRot);
    FindPropertyInClass(pcCls, L"XLevel", r.actorXLevel);
    FindPropertyInClass(pcCls, L"Level", r.actorLevel);
    FindPropertyInClass(pcCls, L"bDeleteMe", r.actorDeleteMeOff, &r.actorDeleteMeMask);
    FindPropertyInClass(pcCls, L"bHidden", r.actorHiddenOff, &r.actorHiddenMask);
    FindPropertyInClass(pcCls, L"CollisionRadius", r.actorColRadius);
    FindPropertyInClass(pcCls, L"CollisionHeight", r.actorColHeight);
    FindPropertyInClass(pcCls, L"Region", r.actorRegion);
    FindPropertyInClass(pcCls, L"DrawType", r.actorDrawType);
    FindPropertyInClass(pcCls, L"StaticMesh", r.actorStaticMesh);
    FindPropertyInClass(pcCls, L"Brush", r.actorBrush);
    FindPropertyInClass(pcCls, L"DrawScale", r.actorDrawScale);
    FindPropertyInClass(pcCls, L"DrawScale3D", r.actorDrawScale3D);
    FindPropertyInClass(pcCls, L"PrePivot", r.actorPrePivot);
    FindPropertyInClass(pcCls, L"Physics", r.actorPhysics);
    FindPropertyInClass(pcCls, L"RotationRate", r.actorRotRate);
    FindPropertyInClass(pcCls, L"Tag", r.actorTag);
    FindPropertyInClass(pcCls, L"bCollideActors", r.actorCollideOff, &r.actorCollideMask);
    FindPropertyInClass(pcCls, L"bBlockActors", r.actorBlockActorsOff, &r.actorBlockActorsMask);
    FindPropertyInClass(pcCls, L"bBlockPlayers", r.actorBlockPlayersOff, &r.actorBlockPlayersMask);
    FindPropertyInClass(pcCls, L"bWorldGeometry", r.actorWorldGeomOff, &r.actorWorldGeomMask);
    FindPropertyInClass(pcCls, L"bBlockZeroExtentTraces", r.actorBlockZeroOff, &r.actorBlockZeroMask);
    FindPropertyInClass(pcCls, L"bBlockNonZeroExtentTraces", r.actorBlockNonZeroOff, &r.actorBlockNonZeroMask);

    AActor* levelInfo = (r.actorLevel >= 0) ? static_cast<AActor*>(ReadPtr(pc, r.actorLevel)) : nullptr;
    if (IsValidPtr(levelInfo)) {
        UClass* lvlCls = g_fnGetClass(reinterpret_cast<const UObject*>(levelInfo));
        if (IsValidPtr(lvlCls)) {
            FindPropertyInClass(lvlCls, L"NavigationPointList", r.levelNavList);
            FindPropertyInClass(lvlCls, L"Title", r.levelTitle);
        }
        if (r.levelNavList >= 0) {
            AActor* firstNav = static_cast<AActor*>(ReadPtr(levelInfo, r.levelNavList));
            if (IsValidPtr(firstNav)) {
                UClass* navCls = g_fnGetClass(reinterpret_cast<const UObject*>(firstNav));
                if (IsValidPtr(navCls)) {
                    FindPropertyInClass(navCls, L"nextNavigationPoint", r.navNext);
                }
            }
        }
    }

    r.valid = (r.actorXLevel >= 0 && r.actorLoc >= 0);
    g_off = r;

    ScanLog("Resolved UE2 offsets: valid=%d Pawn=0x%X Loc=0x%X Rot=0x%X XLevel=0x%X Level=0x%X NavList=0x%X NavNext=0x%X ColR=0x%X",
            r.valid ? 1 : 0, r.pcPawn, r.actorLoc, r.actorRot, r.actorXLevel, r.actorLevel,
            r.levelNavList, r.navNext, r.actorColRadius);
    FlushScanLog();
}

static void BindLocalPC(APlayerController* pc) {
    g_localPC = pc;
    UObject* pcObj = reinterpret_cast<UObject*>(pc);
    g_fnClientMessage = FindUFunctionByName(pcObj, L"ClientMessage");
    g_fnGetHUDPage = FindUFunctionByName(pcObj, L"GetHUDPage");
    g_fnConsoleCommand = FindUFunctionByName(pcObj, L"ConsoleCommand");
    g_eventTypeNameIdx = FindFNameIndex(L"Event");

    g_off.pcHudPage = -1;
    g_off.hudChatPanel = -1;
    if (g_fnGetClass) {
        UClass* pcCls = g_fnGetClass(pcObj);
        if (IsValidPtr(pcCls)) {
            int32_t hudOff = -1;
            if (FindPropertyInClass(pcCls, L"HUDPage", hudOff)) {
                g_off.pcHudPage = hudOff;
            }
        }
    }
    // Retry levelNavList / navNext once in a real match level
    if (g_off.actorLevel >= 0) {
        AActor* levelInfo = static_cast<AActor*>(ReadPtr(pc, g_off.actorLevel));
        if (IsValidPtr(levelInfo) && g_fnGetClass) {
            if (g_off.levelNavList < 0) {
                UClass* lvlCls = g_fnGetClass(reinterpret_cast<const UObject*>(levelInfo));
                if (IsValidPtr(lvlCls)) {
                    FindPropertyInClass(lvlCls, L"NavigationPointList", g_off.levelNavList);
                    FindPropertyInClass(lvlCls, L"Title", g_off.levelTitle);
                }
            }
            if (g_off.levelNavList >= 0 && g_off.navNext < 0) {
                AActor* firstNav = static_cast<AActor*>(ReadPtr(levelInfo, g_off.levelNavList));
                if (IsValidPtr(firstNav)) {
                    UClass* navCls = g_fnGetClass(reinterpret_cast<const UObject*>(firstNav));
                    if (IsValidPtr(navCls)) {
                        FindPropertyInClass(navCls, L"nextNavigationPoint", g_off.navNext);
                    }
                }
            }
        }
    }
}

static void SendHudChatText(APlayerController* pc, const wchar_t* text) {
    if (!g_cfg.showHudHint || !IsValidPtr(pc) || !text || !g_fnProcessEvent ||
        !g_fnFStringCtorW || !g_fnFStringDtor) {
        return;
    }

    UObject* hudPage = (g_off.pcHudPage >= 0) ? static_cast<UObject*>(ReadPtr(pc, g_off.pcHudPage)) : nullptr;
    if (!IsValidPtr(hudPage) && IsValidPtr(g_fnGetHUDPage)) {
        struct GetHudPageParms {
            UObject* ReturnValue;
            uint8_t pad[12];
        };
        GetHudPageParms hpParms{};
        g_fnProcessEvent(reinterpret_cast<UObject*>(pc), g_fnGetHUDPage, &hpParms, nullptr);
        hudPage = hpParms.ReturnValue;
    }

    if (IsValidPtr(hudPage)) {
        if (g_off.hudChatPanel < 0 && g_fnGetClass) {
            UClass* hudCls = g_fnGetClass(hudPage);
            if (IsValidPtr(hudCls)) {
                int32_t cpOff = -1;
                if (FindPropertyInClass(hudCls, L"ChatPanel", cpOff)) {
                    g_off.hudChatPanel = cpOff;
                }
            }
        }
        UObject* chatPanel = (g_off.hudChatPanel >= 0) ? static_cast<UObject*>(ReadPtr(hudPage, g_off.hudChatPanel)) : nullptr;
        if (IsValidPtr(chatPanel)) {
            UFunction* fnAddChat = FindUFunctionByName(chatPanel, L"AddChat");
            if (IsValidPtr(fnAddChat)) {
                struct AddChatParms {
                    FString NewText;
                    uint32_t newIsChat;
                    uint8_t pad[16];
                };
                AddChatParms parms{};
                g_fnFStringCtorW(&parms.NewText, text);
                parms.newIsChat = 1u;
                g_fnProcessEvent(chatPanel, fnAddChat, &parms, nullptr);
                g_fnFStringDtor(&parms.NewText);
                return;
            }
        }
    }

    if (IsValidPtr(g_fnClientMessage)) {
        struct ClientMessageParms {
            FString S;
            FName Type;
        };
        ClientMessageParms parms{};
        g_fnFStringCtorW(&parms.S, text);
        parms.Type.Index = g_eventTypeNameIdx;
        g_fnProcessEvent(reinterpret_cast<UObject*>(pc), g_fnClientMessage, &parms, nullptr);
        g_fnFStringDtor(&parms.S);
    }
}

static void ExecConsoleCmd(APlayerController* pc, const wchar_t* cmd) {
    if (!IsValidPtr(pc) || !cmd || !g_fnConsoleCommand || !g_fnProcessEvent ||
        !g_fnFStringCtorW || !g_fnFStringDtor) {
        return;
    }
    struct ConsoleCmdParms {
        FString Command;
        uint32_t bWriteToLog;
        FString ReturnValue;
        uint8_t pad[16];
    };
    ConsoleCmdParms parms{};
    g_fnFStringCtorW(&parms.Command, cmd);
    parms.bWriteToLog = 0;
    g_fnProcessEvent(reinterpret_cast<UObject*>(pc), g_fnConsoleCommand, &parms, nullptr);
    g_fnFStringDtor(&parms.Command);
    if (IsValidPtr(parms.ReturnValue.Data)) {
        g_fnFStringDtor(&parms.ReturnValue);
    }
}

// ============================================================================
// Runtime ULevel->Actors fingerprint discovery (zero hardcoded ULevel offsets!)
// UE2 invariant: ULevel::Actors is TArray<AActor*> where Actors[0] == LevelInfo
// and the local PlayerController appears in Actors[0..ArrayNum-1].
// ============================================================================
struct ActorArrayView {
    AActor** data = nullptr;
    int32_t count = 0;
    int32_t foundOffset = -1;
};

static ActorArrayView DiscoverLevelActorsArray(ULevel* xLevel, AActor* levelInfo, AActor* localPC) {
    ActorArrayView view{};
    if (!IsValidPtr(xLevel) || !IsValidPtr(levelInfo) || !IsValidPtr(localPC)) return view;
    if (!IsReadableRange(xLevel, 0x160)) return view;

    for (int32_t off = 0x20; off <= 0x140; off += 4) {
        void* dataPtr = ReadPtr(xLevel, off);
        int32_t num = ReadInt32(xLevel, off + 4);
        int32_t maxCap = ReadInt32(xLevel, off + 8);
        if (!IsValidPtr(dataPtr)) continue;
        if (num < 4 || num > 65536 || maxCap < num || maxCap > 131072) continue;
        if (!IsReadableRange(dataPtr, static_cast<size_t>(num) * sizeof(void*))) continue;

        auto** arr = static_cast<AActor**>(dataPtr);
        if (arr[0] != levelInfo) continue;

        bool foundPc = false;
        for (int32_t i = 0; i < num; ++i) {
            if (arr[i] == localPC) {
                foundPc = true;
                break;
            }
        }
        if (foundPc) {
            view.data = arr;
            view.count = num;
            view.foundOffset = off;
            return view;
        }
    }
    return view;
}

static std::string ResolveMapPackageName(ULevel* xLevel, AActor* levelInfo) {
    // Walk Outer chain to outermost package (e.g. "MP-FoodWall" or "SP-FairfaxResidence")
    auto walkOutermost = [](UObject* start) -> std::string {
        UObject* cur = start;
        UObject* lastValid = nullptr;
        for (int i = 0; i < 8 && IsValidPtr(cur); ++i) {
            lastValid = cur;
            UObject* outer = SafeGetOuter(cur);
            if (!IsValidPtr(outer) || outer == cur) break;
            cur = outer;
        }
        if (IsValidPtr(lastValid) && g_fnGetName) {
            const wchar_t* nm = g_fnGetName(lastValid);
            if (nm && nm[0] && _wcsicmp(nm, L"None") != 0 && _wcsicmp(nm, L"myLevel") != 0) {
                return WideToUtf8(nm);
            }
        }
        return std::string();
    };

    std::string pkg = walkOutermost(reinterpret_cast<UObject*>(xLevel));
    if (pkg.empty() && IsValidPtr(levelInfo)) {
        pkg = walkOutermost(reinterpret_cast<UObject*>(levelInfo));
    }
    if (pkg.empty() && IsValidPtr(levelInfo) && g_off.levelTitle >= 0) {
        pkg = ReadFStringProp(levelInfo, g_off.levelTitle);
    }
    if (pkg.empty()) pkg = "UnknownMap";
    return pkg;
}

static bool IsEntryOrMenuMap(const std::string& mapName) {
    if (mapName.empty()) return true;
    std::string low = mapName;
    for (char& c : low) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    }
    return (low == "entry" || low == "swat_gui" || low == "unknownmap");
}

// ============================================================================
// 2.5D Dual-Height BFS LiDAR Map Scanner
// ============================================================================
struct DoorModelRecord {
    char side = 'L';   // 'L' = LeftHingeDoorModel, 'R' = RightHingeDoorModel
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int32_t yaw = 0;
};

struct DoorRecord {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int32_t yaw = 0;
    float width = 64.0f;
    bool isDouble = false;
    bool isEmpty = false;
    bool isBroken = false;
    bool noDoor = false;
    bool hasModel = true;
    bool isOpen = false;
    int32_t openDir = 0; // 0 = closed, 1 = open_left, 2 = open_right
    bool isLocked = false;
    bool interactive = true;
    std::vector<DoorModelRecord> models;
    std::string name;
    std::string clsName;
};

static bool CallZeroArgBoolUFunc(UObject* obj, const wchar_t* fnName, bool& outVal) {
    if (!IsValidPtr(obj) || !fnName || !g_fnProcessEvent) return false;
    UFunction* fn = FindUFunctionByName(obj, fnName);
    if (!IsValidPtr(fn)) return false;
    struct BoolRetParms {
        uint32_t ReturnValue;
        uint8_t pad[48];
    };
    BoolRetParms parms{};
    g_fnProcessEvent(obj, fn, &parms, nullptr);
    outVal = (parms.ReturnValue != 0);
    return true;
}

static bool CallZeroArgFloatUFunc(UObject* obj, const wchar_t* fnName, float& outVal) {
    if (!IsValidPtr(obj) || !fnName || !g_fnProcessEvent) return false;
    UFunction* fn = FindUFunctionByName(obj, fnName);
    if (!IsValidPtr(fn)) return false;
    struct FloatRetParms {
        float ReturnValue;
        uint8_t pad[48];
    };
    FloatRetParms parms{};
    g_fnProcessEvent(obj, fn, &parms, nullptr);
    if (!std::isfinite(parms.ReturnValue)) return false;
    outVal = parms.ReturnValue;
    return true;
}

static bool IsLiveVisibleActorPtr(void* p) {
    if (!IsValidPtr(p)) return false;
    if (g_off.actorDeleteMeOff >= 0 && g_off.actorDeleteMeMask != 0 &&
        ReadBoolProp(p, g_off.actorDeleteMeOff, g_off.actorDeleteMeMask)) {
        return false;
    }
    if (g_off.actorHiddenOff >= 0 && g_off.actorHiddenMask != 0 &&
        ReadBoolProp(p, g_off.actorHiddenOff, g_off.actorHiddenMask)) {
        return false;
    }
    return true;
}

struct PoiRecord {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int32_t yaw = 0;
    std::string kind;
    std::string label;
};

struct MoverRecord {
    std::string id;
    std::string name;
    std::string tag;
    std::string clsName;
    swat4mover::MoverKind kind = swat4mover::MoverKind::None;
    int32_t pairGroup = 0;
    uint8_t keyNum = 0;
    uint8_t numKeys = 2;
    float moveTime = 1.0f;
    float stayOpenTime = 4.0f;
    bool triggerOnce = false;
    float moveDx = 0.0f;
    float moveDy = 0.0f;
    float moveDz = 0.0f;
    swat4mover::Obb2D liveObb{};
    std::vector<swat4mover::Obb2D> keyObbs;
};

struct CellRecord {
    int16_t gx = 0;         // Covers ±393,204 UU at step=12 (UE2 world is ±32,768 UU)
    int16_t gy = 0;
    float z = 0.0f;
    uint8_t wallMask = 0;   // bit0:+X, bit1:-X, bit2:+Y, bit3:-Y
    uint8_t coverMask = 0;  // bit0:+X, bit1:-X, bit2:+Y, bit3:-Y (low cover / windows)
    uint8_t openMask = 0;   // bit0:+X, bit1:-X, bit2:+Y, bit3:-Y (symmetric verified-passable edge cache)
    uint8_t pad = 0;
};
static_assert(sizeof(CellRecord) == 12, "CellRecord must stay compact (12 bytes) for 10M-cell 32-bit scans");

// Paged contiguous-block array: zero 2x reallocation spikes & safe 32-bit VA budgeting for up to 10M cells
template <typename T, size_t kBlockShift = 16>
class ChunkedArray {
public:
    static constexpr size_t kBlockSize = (size_t(1) << kBlockShift);
    static constexpr size_t kBlockMask = kBlockSize - 1;

    bool hasVirtualHeadroom(size_t minFreeBytes = 140u * 1024u * 1024u) const noexcept {
        MEMORYSTATUSEX ms{};
        ms.dwLength = sizeof(ms);
        if (!GlobalMemoryStatusEx(&ms)) return true;
        return ms.ullAvailVirtual >= minFreeBytes;
    }

    bool push_back(const T& val) {
        const size_t idx = count_;
        const size_t blk = idx >> kBlockShift;
        if (blk >= blocks_.size()) {
            if (!hasVirtualHeadroom()) return false;
            std::unique_ptr<T[]> mem(new (std::nothrow) T[kBlockSize]);
            if (!mem) return false;
            blocks_.push_back(std::move(mem));
        }
        blocks_[blk][idx & kBlockMask] = val;
        ++count_;
        return true;
    }

    T& operator[](size_t idx) noexcept { return blocks_[idx >> kBlockShift][idx & kBlockMask]; }
    const T& operator[](size_t idx) const noexcept { return blocks_[idx >> kBlockShift][idx & kBlockMask]; }
    size_t size() const noexcept { return count_; }
    bool empty() const noexcept { return count_ == 0; }

private:
    std::vector<std::unique_ptr<T[]>> blocks_;
    size_t count_ = 0;
};

// Compact 64x64 spatial tile page map: ~11x less memory than std::unordered_map<uint64_t, uint32_t> at 10M cells
class SpatialTileHeadMap {
public:
    static constexpr uint32_t kNoNext = 0xFFFFFFFFu;
    static constexpr size_t kTileElems = 64u * 64u;

    static inline int32_t FloorDiv64(int32_t v) noexcept {
        return (v >= 0) ? (v / 64) : -((-v + 63) / 64);
    }

    static inline uint32_t PackTile(int32_t tx, int32_t ty) noexcept {
        return (static_cast<uint32_t>(static_cast<uint16_t>(tx)) << 16) |
               static_cast<uint32_t>(static_cast<uint16_t>(ty));
    }

    uint32_t getHead(int32_t gx, int32_t gy) const noexcept {
        const int32_t tx = FloorDiv64(gx);
        const int32_t ty = FloorDiv64(gy);
        auto it = tiles_.find(PackTile(tx, ty));
        if (it == tiles_.end()) return kNoNext;
        const size_t lx = static_cast<size_t>(gx - tx * 64);
        const size_t ly = static_cast<size_t>(gy - ty * 64);
        return it->second[(ly << 6) | lx];
    }

    uint32_t* getOrCreateHeadSlot(int32_t gx, int32_t gy) {
        const int32_t tx = FloorDiv64(gx);
        const int32_t ty = FloorDiv64(gy);
        const uint32_t tk = PackTile(tx, ty);
        auto it = tiles_.find(tk);
        if (it == tiles_.end()) {
            std::unique_ptr<uint32_t[]> page(new (std::nothrow) uint32_t[kTileElems]);
            if (!page) return nullptr;
            std::memset(page.get(), 0xFF, kTileElems * sizeof(uint32_t));
            auto res = tiles_.emplace(tk, std::move(page));
            it = res.first;
        }
        const size_t lx = static_cast<size_t>(gx - tx * 64);
        const size_t ly = static_cast<size_t>(gy - ty * 64);
        return &it->second[(ly << 6) | lx];
    }

private:
    std::unordered_map<uint32_t, std::unique_ptr<uint32_t[]>> tiles_;
};

struct FindMainWinCtx {
    DWORD pid;
    HWND best;
};

static BOOL CALLBACK FindMainWinEnumProc(HWND hwnd, LPARAM lp) {
    auto* c = reinterpret_cast<FindMainWinCtx*>(lp);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != c->pid) return TRUE;
    if (!IsWindowVisible(hwnd)) return TRUE;
    if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
    c->best = hwnd;
    return FALSE;
}

static HWND FindProcessMainWindow() noexcept {
    FindMainWinCtx ctx{GetCurrentProcessId(), nullptr};
    EnumWindows(&FindMainWinEnumProc, reinterpret_cast<LPARAM>(&ctx));
    if (ctx.best) return ctx.best;
    HWND fg = GetForegroundWindow();
    if (fg) {
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid == ctx.pid) return fg;
    }
    return nullptr;
}

struct ScanWindowTitleScope {
    HWND hwnd = nullptr;
    wchar_t origTitle[256] = {};
    bool saved = false;
    explicit ScanWindowTitleScope(HWND h) : hwnd(h) {
        if (hwnd && GetWindowTextW(hwnd, origTitle, 255) > 0) {
            saved = true;
        }
    }
    void setProgress(const std::string& mapName, size_t cellCount, size_t maxCells, uint64_t elapsedMs) {
        if (!hwnd) return;
        wchar_t buf[256] = {};
        std::wstring wmap = Utf8ToWide(mapName);
        std::swprintf(buf, 255, L"[MapScan] %ls | %u / %u cells | %.1fs (ESC\x4E2D\x6B62)",
                      wmap.c_str(),
                      static_cast<unsigned>(cellCount),
                      static_cast<unsigned>(maxCells),
                      static_cast<double>(elapsedMs) * 0.001);
        SetWindowTextW(hwnd, buf);
    }
    ~ScanWindowTitleScope() {
        if (hwnd && saved) {
            SetWindowTextW(hwnd, origTitle);
        }
    }
};

static void PumpWindowKeepAlive(HWND mainWnd = nullptr) noexcept {
    // PeekMessageW(PM_NOREMOVE | PM_NOYIELD) resets Windows DWM's 5s "Not Responding" ghost-window timer
    // WITHOUT dispatching WM_PAINT or re-entering UE2's UWindowsViewport::ViewportWndProc / UGameEngine::Draw mid-Tick!
    // ValidateRect clears dirty paint regions cleanly so GUIController::NativePostRender never crashes after long scans.
    MSG msg{};
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE | PM_NOYIELD);
    if (mainWnd && IsWindow(mainWnd)) {
        ValidateRect(mainWnd, nullptr);
    }
}

struct WallHitRecord {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float nx = 0.0f, ny = 0.0f;
    uint8_t kind = 0; // 0 = full wall, 1 = low cover
};

static const char* SmGuardSlotName(int slot) noexcept {
    switch (slot) {
        case 0: return "LineCheckZero";
        case 1: return "LineCheckExtent";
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
        g_smStackCheckObj[Slot] = checkObj;
    }

    const uint16_t n16 = static_cast<uint16_t>(nodeIdx & 0xFFFFu);
    const uint16_t parent16 = (depth > 0 && depth <= kMaxSmDepth && g_smStackCheckObj[Slot] == checkObj)
        ? g_smStackNodes[Slot][depth - 1]
        : static_cast<uint16_t>(0xFFFFu);
    void* mesh = (n16 != 0xFFFFu && IsValidPtr(checkObj)) ? ReadPtr(checkObj, 0x08) : nullptr;

    // Fast O(1) scan-scoped bypass for already-proven cyclic (mesh, parent -> child) back-edges (~2 ns vs 8,192 walks)
    if (g_inMapScan && n16 != 0xFFFFu && IsValidPtr(mesh) && g_cyclicNodeCache.contains(mesh, parent16, n16)) {
        g_smCycleGuardsHitBySlot[Slot].fetch_add(1, std::memory_order_relaxed);
        g_smCycleGuardsHit.fetch_add(1, std::memory_order_relaxed);
        return 0;
    }

    // Active-call-stack cycle detection (zero overhead for normal depth < 12 trees):
    // In any acyclic collision BSP tree, a nodeIdx can NEVER appear twice simultaneously on the active call stack.
    if (n16 != 0xFFFFu && depth >= 12 && g_smStackCheckObj[Slot] == checkObj) {
        const int32_t lim = (depth < kMaxSmDepth) ? depth : kMaxSmDepth;
        for (int32_t i = 0; i < lim; ++i) {
            if (g_smStackNodes[Slot][i] == n16) {
                if (g_inMapScan && IsValidPtr(mesh)) {
                    g_cyclicNodeCache.insert(mesh, parent16, n16);
                }
                const uint64_t slotHits = g_smCycleGuardsHitBySlot[Slot].fetch_add(1, std::memory_order_relaxed) + 1;
                g_smCycleGuardsHit.fetch_add(1, std::memory_order_relaxed);
                if (slotHits == 1) {
                    ScanLog("SmCycleGuard[%s] intercepted cyclic StaticMesh collision edge (%u->%u depth=%d visits=%d)!",
                            SmGuardSlotName(Slot), static_cast<unsigned>(parent16), static_cast<unsigned>(n16), depth, visits);
                }
                return 0;
            }
        }
    }

    // Hard safety backstop against degenerate huge or corrupted trees across all 3 Engine.dll recursion entries.
    if (depth >= kMaxSmDepth || visits >= kMaxSmVisits) {
        if (g_inMapScan && n16 != 0xFFFFu && IsValidPtr(mesh) && depth >= kMaxSmDepth) {
            g_cyclicNodeCache.insert(mesh, parent16, n16);
        }
        const uint64_t slotHits = g_smCycleGuardsHitBySlot[Slot].fetch_add(1, std::memory_order_relaxed) + 1;
        g_smCycleGuardsHit.fetch_add(1, std::memory_order_relaxed);
        if (slotHits == 1) {
            ScanLog("SmCycleGuard[%s] intercepted cyclic StaticMesh collision tree (depth=%d visits=%d)!",
                    SmGuardSlotName(Slot), depth, visits);
        }
        return 0;
    }

    if (n16 != 0xFFFFu && g_smCollisionNodesOff > 0 && IsValidPtr(mesh)) {
        void* data = ReadPtr(mesh, g_smCollisionNodesOff);
        const int32_t num = ReadInt32(mesh, g_smCollisionNodesOff + 4);
        if (!IsValidPtr(data) || num <= 0 || static_cast<int32_t>(n16) >= num) {
            if (g_inMapScan) {
                g_cyclicNodeCache.insert(mesh, parent16, n16);
            }
            const uint64_t slotHits = g_smCycleGuardsHitBySlot[Slot].fetch_add(1, std::memory_order_relaxed) + 1;
            g_smCycleGuardsHit.fetch_add(1, std::memory_order_relaxed);
            if (slotHits == 1) {
                ScanLog("SmCycleGuard[%s] intercepted out-of-bounds StaticMesh node index (node=%u num=%d)!",
                        SmGuardSlotName(Slot), static_cast<unsigned>(n16), num);
            }
            return 0;
        }
    }

    if (depth >= 0 && depth < kMaxSmDepth && g_smStackCheckObj[Slot] == checkObj) {
        g_smStackNodes[Slot][depth] = n16;
    }
    ++depth;
    ++visits;
    const int32_t res = g_origSmCheckNodes[Slot](checkObj, nodeIdx);
    if (depth > 0) --depth;
    return res;
}

static bool ValidateStaticMeshCheckNodeThunkScan(HMODULE hEngine, uint8_t* calleeThunk, int32_t& outNodesOff) noexcept {
    if (!calleeThunk || !IsAddressInModule(hEngine, calleeThunk) || calleeThunk[0] != 0xE9) return false;
    uint8_t* realFn = ResolveLocalJumpThunk(hEngine, calleeThunk);
    if (!realFn || !IsAddressInModule(hEngine, realFn)) return false;

    // Bidirectional coexistence with msimg32.dll (Swat4ReplayRec): if calleeThunk already chains outside Engine.dll, accept.
    if (realFn == calleeThunk) {
        int32_t rel = 0;
        std::memcpy(&rel, calleeThunk + 1, sizeof(rel));
        uint8_t* extTarget = calleeThunk + 5 + rel;
        if (IsValidPtr(extTarget) && !IsAddressInModule(hEngine, extTarget)) {
            outNodesOff = -1;
            return true;
        }
        return false;
    }

    // Invariant 1: 16-bit INDEX_NONE (0xFFFF) check near function prologue
    bool hasIdxNoneCheck = false;
    for (size_t i = 0; i + 5 <= 64 && IsAddressInModule(hEngine, realFn + i + 4); ++i) {
        if (realFn[i] == 0x66 && realFn[i + 1] == 0x81 &&
            realFn[i + 2] >= 0xF8 && realFn[i + 2] <= 0xFF &&
            realFn[i + 3] == 0xFF && realFn[i + 4] == 0xFF) {
            hasIdxNoneCheck = true;
            break;
        }
    }
    if (!hasIdxNoneCheck) return false;

    // Invariant 2: CollisionNodes TArray offset (0x11C on Vanilla 1.1 & TSS)
    int32_t nodesOff = -1;
    for (size_t i = 0; i + 9 <= 128 && IsAddressInModule(hEngine, realFn + i + 8); ++i) {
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
        for (size_t i = 0; i + 6 <= 128 && IsAddressInModule(hEngine, realFn + i + 5); ++i) {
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

    // Invariant 3: Self-recursive call back to calleeThunk (or realFn)
    bool hasSelfCall = false;
    for (size_t i = 0; i + 5 <= 0x580 && IsAddressInModule(hEngine, realFn + i + 4); ++i) {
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

static uint8_t* FindStaticMeshCheckNodeThunkInFnScan(HMODULE hEngine, uint8_t* realCaller, size_t maxScan,
                                                     bool expectEhStateStore,
                                                     uint8_t* const* alreadyFound, int alreadyCount,
                                                     int32_t& outNodesOff) noexcept {
    if (!realCaller || !IsAddressInModule(hEngine, realCaller)) return nullptr;
    const size_t patLen = expectEhStateStore ? 13u : 9u;
    for (size_t i = 0; i + patLen <= maxScan && IsAddressInModule(hEngine, realCaller + i + patLen - 1); ++i) {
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
        if (ValidateStaticMeshCheckNodeThunkScan(hEngine, callee, nodesOff)) {
            outNodesOff = nodesOff;
            return callee;
        }
    }
    return nullptr;
}

static void InstallStaticMeshCycleGuard(HMODULE hEngine) {
    if (!hEngine) return;
    if (g_patchSmCheckNodes[0].active || g_patchSmCheckNodes[1].active || g_patchSmCheckNodes[2].active) return;

    uint8_t* thunks[kSmGuardSlotCount] = {};
    int foundCount = 0;
    uint8_t* foundList[kSmGuardSlotCount] = {};
    int32_t discoveredOff = -1;

    auto registerCandidate = [&](int slot, uint8_t* thunk, int32_t nodesOff) {
        if (!thunk) return;
        thunks[slot] = thunk;
        foundList[foundCount++] = thunk;
        if (discoveredOff < 0 && nodesOff > 0) discoveredOff = nodesOff;
    };

    if (void* procSmLC = reinterpret_cast<void*>(
            GetProcAddress(hEngine, "?LineCheck@UStaticMesh@@UAEHAAUFCheckResult@@PAVAActor@@ABVFVector@@22KK@Z"))) {
        uint8_t* realSmLC = ResolveLocalJumpThunk(hEngine, procSmLC);
        if (realSmLC && IsAddressInModule(hEngine, realSmLC)) {
            int32_t off0 = -1;
            uint8_t* t0 = FindStaticMeshCheckNodeThunkInFnScan(hEngine, realSmLC, 0x400, false, foundList, foundCount, off0);
            if (!t0) t0 = FindStaticMeshCheckNodeThunkInFnScan(hEngine, realSmLC, 0x400, true, foundList, foundCount, off0);
            registerCandidate(0, t0, off0);

            int32_t off1 = -1;
            uint8_t* t1 = FindStaticMeshCheckNodeThunkInFnScan(hEngine, realSmLC, 0x400, true, foundList, foundCount, off1);
            if (!t1) t1 = FindStaticMeshCheckNodeThunkInFnScan(hEngine, realSmLC, 0x400, false, foundList, foundCount, off1);
            registerCandidate(1, t1, off1);
        }
    }

    if (void* procSmPC = reinterpret_cast<void*>(
            GetProcAddress(hEngine, "?PointCheck@UStaticMesh@@UAEHAAUFCheckResult@@PAVAActor@@ABVFVector@@2K@Z"))) {
        uint8_t* realSmPC = ResolveLocalJumpThunk(hEngine, procSmPC);
        if (realSmPC && IsAddressInModule(hEngine, realSmPC)) {
            int32_t off2 = -1;
            uint8_t* t2 = FindStaticMeshCheckNodeThunkInFnScan(hEngine, realSmPC, 0x200, true, foundList, foundCount, off2);
            if (!t2) t2 = FindStaticMeshCheckNodeThunkInFnScan(hEngine, realSmPC, 0x200, false, foundList, foundCount, off2);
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
        void*& origSlot = reinterpret_cast<void*&>(g_origSmCheckNodes[i]);
        InstallChainedJmpDetour(g_patchSmCheckNodes[i], thunks[i], detours[i], origSlot);
    }
}

static bool LineTraceStatic(ULevel* xLevel, AActor* ignoreActor,
                            const FVector& start, const FVector& end,
                            FCheckResult& outHit) noexcept {
    outHit = {};
    outHit.Time = 1.0f;
    const FVector zeroExtent{0.0f, 0.0f, 0.0f};
    const int32_t isClear = g_fnSingleLineCheck(
        xLevel, &outHit, ignoreActor, &end, &start, kTraceFlagsStaticWorld, zeroExtent);
    return (isClear == 0 && outHit.Time < 1.0f);
}

static bool LineTraceWalkable(ULevel* xLevel, AActor* ignoreActor,
                              const FVector& start, const FVector& end,
                              FCheckResult& outHit,
                              uint32_t traceFlags = kTraceFlagsStaticWorld) noexcept {
    outHit = {};
    outHit.Time = 1.0f;
    const int32_t isClear = g_fnSingleLineCheck(
        xLevel, &outHit, ignoreActor, &end, &start, traceFlags, kWalkTraceExtent);
    return (isClear == 0 && outHit.Time < 1.0f);
}

// Spatial 64x64-UU tile index of BlockingVolumes (incl. BlockingVolumePawnsOnly) & shoot-through
// non-zero-only StaticMeshActors (bBlockZeroExtentTraces=false, bBlockNonZeroExtentTraces=true).
// Eliminates ~95-100% of slow non-zero-extent swept-box traces on open terrain & normal rooms while
// preserving 100% coverage of fire-escape metal gratings, BlockingVolume stair ramps, and invisible railings!
struct SpecialWalkIndex {
    bool globalSpecial = false;
    bool globalPawnsOnly = false;
    std::unordered_set<uint32_t> specialTiles;
    std::unordered_set<uint32_t> pawnsOnlyTiles;

    static inline int32_t TileCoord(float v) noexcept {
        return static_cast<int32_t>(std::floor(v * (1.0f / 64.0f)));
    }
    static inline uint32_t PackTile(int32_t tx, int32_t ty) noexcept {
        return (static_cast<uint32_t>(static_cast<uint16_t>(tx)) << 16) |
               static_cast<uint32_t>(static_cast<uint16_t>(ty));
    }

    void addWorldBox(float minX, float minY, float maxX, float maxY, bool isPawnsOnly) {
        if (!std::isfinite(minX) || !std::isfinite(minY) || !std::isfinite(maxX) || !std::isfinite(maxY) ||
            maxX < minX || maxY < minY || (maxX - minX) > 16000.0f || (maxY - minY) > 16000.0f) {
            globalSpecial = true;
            if (isPawnsOnly) globalPawnsOnly = true;
            return;
        }
        const int32_t tx0 = TileCoord(minX - 36.0f);
        const int32_t tx1 = TileCoord(maxX + 36.0f);
        const int32_t ty0 = TileCoord(minY - 36.0f);
        const int32_t ty1 = TileCoord(maxY + 36.0f);
        const int64_t area = static_cast<int64_t>(tx1 - tx0 + 1) * static_cast<int64_t>(ty1 - ty0 + 1);
        if (area <= 0 || area > 16384) {
            globalSpecial = true;
            if (isPawnsOnly) globalPawnsOnly = true;
            return;
        }
        for (int32_t tx = tx0; tx <= tx1; ++tx) {
            for (int32_t ty = ty0; ty <= ty1; ++ty) {
                const uint32_t key = PackTile(tx, ty);
                specialTiles.insert(key);
                if (isPawnsOnly) pawnsOnlyTiles.insert(key);
            }
        }
    }

    inline bool queryXY(float x, float y) const noexcept {
        if (globalSpecial) return true;
        if (specialTiles.empty()) return false;
        return specialTiles.find(PackTile(TileCoord(x), TileCoord(y))) != specialTiles.end();
    }

    inline bool queryPawnsOnlyXY(float x, float y) const noexcept {
        if (globalPawnsOnly) return true;
        if (pawnsOnlyTiles.empty()) return false;
        return pawnsOnlyTiles.find(PackTile(TileCoord(x), TileCoord(y))) != pawnsOnlyTiles.end();
    }
};

// Returns true iff `actor` is a genuine non-zero-only collision surface (BlockingVolume or
// bBlockZeroExtentTraces=false StaticMesh grating/glass). Normal BSP walls (LevelInfo/nullptr)
// and standard solid StaticMesh walls (bBlockZeroExtentTraces=true) return false so 0.5-UU box
// traces NEVER graze vertical wall seams or latch onto roof parapets!
static bool IsNonZeroOnlyActor(AActor* actor) noexcept {
    if (!IsValidPtr(actor)) return false;
    if (g_off.actorBlockZeroOff >= 0 && g_off.actorBlockZeroMask != 0) {
        if (!ReadBoolProp(actor, g_off.actorBlockZeroOff, g_off.actorBlockZeroMask)) {
            return true;
        }
    }
    if (g_fnGetClass) {
        UClass* cls = g_fnGetClass(reinterpret_cast<const UObject*>(actor));
        if (IsValidPtr(cls) && ClassInheritsNameI(cls, L"BlockingVolume")) {
            return true;
        }
    }
    return false;
}

static inline bool IsStaticMeshActorFast(AActor* actor) noexcept {
    return IsValidPtr(actor) && g_off.actorDrawType >= 0 && ReadByte(actor, g_off.actorDrawType) == 8u;
}

static bool FindFloorAt(ULevel* xLevel, AActor* ignoreActor,
                        float x, float y, float startZ, float minZ,
                        float& outFloorZ,
                        const SpecialWalkIndex& specialIdx) noexcept {
    const FVector start{x, y, startZ};
    const FVector end{x, y, minZ};
    FCheckResult hit0{};
    bool has0 = false;
    float z0 = -1e9f;
    if (LineTraceStatic(xLevel, ignoreActor, start, end, hit0) &&
        hit0.Time > 0.0005f && hit0.Normal.Z >= 0.55f && std::isfinite(hit0.Location.Z)) {
        has0 = true;
        z0 = hit0.Location.Z;
    }

    const bool nearSpecial = specialIdx.queryXY(x, y);
    const bool nearPawnsOnly = specialIdx.queryPawnsOnlyXY(x, y);

    // Ultra-fast path (95-100% of cells on open/standard maps): zero-extent already hit a floor
    // and no BlockingVolume or shoot-through grate overlaps this tile -> zero slow box sweeps!
    if (has0 && !nearSpecial) {
        outFloorZ = z0;
        return true;
    }

    // Non-zero extent floor probe catches BlockingVolume stairs/ramps (bIsStairs=true, bBlockZeroExtentTraces=false)
    // and shoot-through metal fire-escape / grating / glass StaticMesh decks (e.g. SP-Civil_Unrest Civ_FireEscape)!
    FCheckResult hit1{};
    bool has1 = false;
    float z1 = -1e9f;
    const FVector wStart{x, y, startZ + kWalkTraceExtent.Z};
    const FVector wEnd{x, y, minZ + kWalkTraceExtent.Z};
    if (nearSpecial || !has0) {
        if (LineTraceWalkable(xLevel, ignoreActor, wStart, wEnd, hit1, kTraceFlagsStaticWorld) &&
            hit1.Time > 0.0005f && hit1.Normal.Z >= 0.50f && std::isfinite(hit1.Location.Z)) {
            // Anti-wall-lip guard:
            // - Always accept genuine non-zero-only actors (BlockingVolume / bBlockZeroExtentTraces=false grates).
            // - When zero-extent missed completely (!has0), also accept StaticMesh decks (grating slots / broken meshes),
            //   while rejecting bare BSP wall-top/parapet grazes (LevelInfo) so 0.5-UU boxes never create fake roof-rim cells!
            if (IsNonZeroOnlyActor(hit1.Actor) || (!has0 && IsStaticMeshActorFast(hit1.Actor))) {
                has1 = true;
                z1 = hit1.Location.Z - kWalkTraceExtent.Z;
            }
        }
    }

    // Test BlockingVolumePawnsOnly (bWorldGeometry=false) on tiles overlapping a PawnsOnly BlockingVolume,
    // even when `has1` already hit a lower ground floor (catwalks/fire-escape stairs over lower ground!).
    if (nearPawnsOnly) {
        FCheckResult hitV{};
        if (LineTraceWalkable(xLevel, ignoreActor, wStart, wEnd, hitV, kTraceFlagsBlockingVolumes) &&
            hitV.Time > 0.0005f && hitV.Normal.Z >= 0.50f && std::isfinite(hitV.Location.Z) &&
            IsValidPtr(hitV.Actor) && g_fnGetClass) {
            UClass* acls = g_fnGetClass(reinterpret_cast<const UObject*>(hitV.Actor));
            if (IsValidPtr(acls) && ClassInheritsNameI(acls, L"BlockingVolume")) {
                const float zV = hitV.Location.Z - kWalkTraceExtent.Z;
                if (!has1 || zV > z1 + 2.0f) {
                    has1 = true;
                    z1 = zV;
                }
            }
        }
    }

    if (has0 && has1) {
        outFloorZ = (z1 > z0 + 6.0f) ? z1 : z0;
        return true;
    }
    if (has1) {
        outFloorZ = z1;
        return true;
    }
    if (has0) {
        outFloorZ = z0;
        return true;
    }
    return false;
}

static bool HasHeadroomAt(ULevel* xLevel, AActor* ignoreActor,
                          float x, float y, float floorZ, float headroomH) noexcept {
    const FVector start{x, y, floorZ + 16.0f};
    const FVector end{x, y, floorZ + headroomH};
    FCheckResult hit{};
    return !LineTraceStatic(xLevel, ignoreActor, start, end, hit);
}

struct ScanSummary {
    bool ok = false;
    bool truncated = false;
    bool aborted = false;
    std::string mapName;
    std::wstring outPath;
    size_t cellCount = 0;
    size_t maxCells = 0;
    size_t wallHitCount = 0;
    size_t doorCount = 0;
    size_t moverCount = 0;
    size_t seedCount = 0;
    uint32_t elapsedMs = 0;
    std::string error;
};

static bool ExtractMoverRecord(AActor* a, UClass* cls, MoverRecord& outRec, std::vector<FVector>& outApproachSeeds) {
    EnsureMoverOffsetsResolved(cls);
    if (g_moverOff.basePos < 0 || g_moverOff.keyPos < 0) return false;

    const uint8_t drawType = (g_off.actorDrawType >= 0) ? ReadByte(a, g_off.actorDrawType) : 8u;
    swat4mover::FBox localBox{};
    bool gotBox = false;
    if (drawType == 8u && g_off.actorStaticMesh >= 0 && g_fnSmGetRenderBBox) {
        void* sm = ReadPtr(a, g_off.actorStaticMesh);
        if (IsValidPtr(sm)) {
            g_fnSmGetRenderBBox(sm, &localBox, nullptr);
            gotBox = swat4mover::IsValidLocalBox(localBox);
        }
    }
    if (!gotBox && drawType == 3u && g_off.actorBrush >= 0 && g_fnModelGetRenderBBox) {
        void* br = ReadPtr(a, g_off.actorBrush);
        if (IsValidPtr(br)) {
            g_fnModelGetRenderBBox(br, &localBox, nullptr);
            gotBox = swat4mover::IsValidLocalBox(localBox);
        }
    }
    if (!gotBox && g_off.actorStaticMesh >= 0 && g_fnSmGetRenderBBox) {
        void* sm = ReadPtr(a, g_off.actorStaticMesh);
        if (IsValidPtr(sm)) {
            g_fnSmGetRenderBBox(sm, &localBox, nullptr);
            gotBox = swat4mover::IsValidLocalBox(localBox);
        }
    }
    if (!gotBox) return false;

    swat4mover::MoverInput in{};
    in.localBox = localBox;
    const FVector loc = ReadVec(a, g_off.actorLoc);
    const FRotator rot = (g_off.actorRot >= 0) ? ReadRot(a, g_off.actorRot) : FRotator{0, 0, 0};
    const FVector basePos = ReadVec(a, g_moverOff.basePos);
    const FRotator baseRot = (g_moverOff.baseRot >= 0) ? ReadRot(a, g_moverOff.baseRot) : FRotator{0, 0, 0};
    in.location = {loc.X, loc.Y, loc.Z};
    in.rotation = {rot.Pitch, rot.Yaw, rot.Roll};
    in.basePos = {basePos.X, basePos.Y, basePos.Z};
    in.baseRot = {baseRot.Pitch, baseRot.Yaw, baseRot.Roll};

    if (g_off.actorRotRate >= 0) {
        const FRotator rr = ReadRot(a, g_off.actorRotRate);
        in.rotationRate = {rr.Pitch, rr.Yaw, rr.Roll};
    }
    if (g_off.actorDrawScale >= 0) {
        in.drawScale = ReadFloat(a, g_off.actorDrawScale);
    }
    if (g_off.actorDrawScale3D >= 0) {
        const FVector ds3 = ReadVec(a, g_off.actorDrawScale3D);
        in.drawScale3D = {ds3.X, ds3.Y, ds3.Z};
    }
    if (g_off.actorPrePivot >= 0) {
        const FVector pp = ReadVec(a, g_off.actorPrePivot);
        in.prePivot = {pp.X, pp.Y, pp.Z};
    }
    if (g_off.actorPhysics >= 0) {
        in.physics = ReadByte(a, g_off.actorPhysics);
    }
    uint8_t numKeys = (g_moverOff.numKeys >= 0) ? ReadByte(a, g_moverOff.numKeys) : 2u;
    if (numKeys == 0) numKeys = 1;
    if (numKeys > 24) numKeys = 24;
    in.numKeys = numKeys;
    in.keyNum = (g_moverOff.keyNum >= 0) ? ReadByte(a, g_moverOff.keyNum) : 0u;
    if (in.keyNum >= numKeys) in.keyNum = 0;

    in.bHidden = (g_off.actorHiddenOff >= 0 && g_off.actorHiddenMask != 0)
        ? ReadBoolProp(a, g_off.actorHiddenOff, g_off.actorHiddenMask) : false;
    in.bCollideActors = (g_off.actorCollideOff >= 0 && g_off.actorCollideMask != 0)
        ? ReadBoolProp(a, g_off.actorCollideOff, g_off.actorCollideMask) : true;
    in.bBlockActors = (g_off.actorBlockActorsOff >= 0 && g_off.actorBlockActorsMask != 0)
        ? ReadBoolProp(a, g_off.actorBlockActorsOff, g_off.actorBlockActorsMask) : true;
    in.bBlockPlayers = (g_off.actorBlockPlayersOff >= 0 && g_off.actorBlockPlayersMask != 0)
        ? ReadBoolProp(a, g_off.actorBlockPlayersOff, g_off.actorBlockPlayersMask) : true;
    in.bDamageTriggered = (g_moverOff.dmgTrigOff >= 0 && g_moverOff.dmgTrigMask != 0)
        ? ReadBoolProp(a, g_moverOff.dmgTrigOff, g_moverOff.dmgTrigMask) : false;
    in.bTriggerOnceOnly = (g_moverOff.trigOnceOff >= 0 && g_moverOff.trigOnceMask != 0)
        ? ReadBoolProp(a, g_moverOff.trigOnceOff, g_moverOff.trigOnceMask) : false;
    in.bInSkyZone = IsActorInSkyZone(a);

    if (g_moverOff.moveTime >= 0) {
        const float mt = ReadFloat(a, g_moverOff.moveTime);
        if (std::isfinite(mt) && mt >= 0.0f && mt <= 600.0f) in.moveTime = mt;
    }
    if (g_moverOff.stayOpenTime >= 0) {
        const float st = ReadFloat(a, g_moverOff.stayOpenTime);
        if (std::isfinite(st) && st >= 0.0f && st <= 1e9f) in.stayOpenTime = st;
    }

    in.keyPos.resize(numKeys);
    in.keyRot.resize(numKeys);
    const bool canReadKp = IsReadableRange(static_cast<const uint8_t*>(static_cast<const void*>(a)) + g_moverOff.keyPos,
                                           static_cast<size_t>(numKeys) * sizeof(FVector));
    const bool canReadKr = (g_moverOff.keyRot >= 0) &&
                           IsReadableRange(static_cast<const uint8_t*>(static_cast<const void*>(a)) + g_moverOff.keyRot,
                                           static_cast<size_t>(numKeys) * sizeof(FRotator));
    for (uint8_t k = 0; k < numKeys; ++k) {
        if (canReadKp) {
            const FVector kp = ReadVec(a, g_moverOff.keyPos + static_cast<int32_t>(k) * 12);
            in.keyPos[k] = {kp.X, kp.Y, kp.Z};
        }
        if (canReadKr) {
            const FRotator kr = ReadRot(a, g_moverOff.keyRot + static_cast<int32_t>(k) * 12);
            in.keyRot[k] = {kr.Pitch, kr.Yaw, kr.Roll};
        }
    }

    const swat4mover::MoverEvalResult ev = swat4mover::EvaluateMover(in);
    if (!ev.accepted || ev.keyObbs.empty()) return false;

    const wchar_t* nm = g_fnGetName ? g_fnGetName(reinterpret_cast<const UObject*>(a)) : L"Mover";
    const wchar_t* cn = g_fnGetName ? g_fnGetName(reinterpret_cast<const UObject*>(cls)) : L"Mover";
    outRec.name = WideToUtf8(nm ? nm : L"Mover");
    outRec.clsName = WideToUtf8(cn ? cn : L"Mover");
    outRec.tag = (g_off.actorTag >= 0) ? ReadFNameProp(a, g_off.actorTag) : std::string();
    outRec.kind = ev.kind;
    outRec.keyNum = in.keyNum;
    outRec.numKeys = numKeys;
    outRec.moveTime = in.moveTime;
    outRec.stayOpenTime = in.stayOpenTime;
    outRec.triggerOnce = in.bTriggerOnceOnly;
    outRec.liveObb = ev.liveObb;
    outRec.keyObbs = ev.keyObbs;
    if (ev.keyObbs.size() >= 2) {
        outRec.moveDx = ev.keyObbs[1].cx - ev.keyObbs[0].cx;
        outRec.moveDy = ev.keyObbs[1].cy - ev.keyObbs[0].cy;
        outRec.moveDz = ev.keyObbs[1].zMin - ev.keyObbs[0].zMin;
    }

    // Generate approach seeds around closed/open doorway & lift landings so rooms behind Movers are always discovered!
    // IMPORTANT: For barrier Movers (SlideDoor / RotDoor / Gate), ONLY seed perpendicular front/back passage faces
    // (+/- vx * offPerp) — NEVER sideways along the door blade (+/- ux * offMaj), which lands inside hollow
    // sliding-door wall pockets and floods under-terrain void cavities (e.g. SP-Bunker Z=-400 +56,404 void cells)!
    const bool isBarrier = swat4mover::IsBarrierMoverKind(ev.kind);
    auto emitSeedsAroundObb = [&](const swat4mover::Obb2D& obb) {
        const float rad = obb.yawDeg * (swat4mover::kPi / 180.0f);
        const float ux = std::cos(rad), uy = std::sin(rad);
        const float vx = -uy, vy = ux;
        const float seedZ = obb.zMin + 48.0f;
        const float offPerp = obb.d * 0.5f + 44.0f;
        outApproachSeeds.push_back({obb.cx + vx * offPerp, obb.cy + vy * offPerp, seedZ});
        outApproachSeeds.push_back({obb.cx - vx * offPerp, obb.cy - vy * offPerp, seedZ});
        if (!isBarrier) {
            const float offMaj = obb.w * 0.5f + 44.0f;
            outApproachSeeds.push_back({obb.cx + ux * offMaj, obb.cy + uy * offMaj, seedZ});
            outApproachSeeds.push_back({obb.cx - ux * offMaj, obb.cy - uy * offMaj, seedZ});
        }
    };
    emitSeedsAroundObb(ev.keyObbs[0]);
    if (ev.keyObbs.size() >= 2 && (ev.kind == swat4mover::MoverKind::Elevator || ev.kind == swat4mover::MoverKind::Bridge)) {
        emitSeedsAroundObb(ev.keyObbs[1]);
    }
    return true;
}

static ScanSummary RunCurrentMapScan(APlayerController* pc) {
    ScanSummary sum{};
    const uint64_t t0 = GetTickCount64();

    if (!IsValidPtr(pc) || !g_off.valid || !g_fnSingleLineCheck) {
        sum.error = "UE2 offsets or SingleLineCheck unavailable";
        return sum;
    }

    ULevel* xLevel = static_cast<ULevel*>(ReadPtr(pc, g_off.actorXLevel));
    AActor* levelInfo = (g_off.actorLevel >= 0) ? static_cast<AActor*>(ReadPtr(pc, g_off.actorLevel)) : nullptr;
    AActor* pawn = (g_off.pcPawn >= 0) ? static_cast<AActor*>(ReadPtr(pc, g_off.pcPawn)) : nullptr;
    AActor* traceIgnore = IsValidPtr(pawn) ? pawn : reinterpret_cast<AActor*>(pc);
    if (!IsValidPtr(xLevel)) {
        sum.error = "XLevel is null";
        return sum;
    }

    const uint64_t smHitsBefore = g_smCycleGuardsHit.load(std::memory_order_relaxed);
    ScanCycleCacheScope scanCycleScope;

    sum.mapName = ResolveMapPackageName(xLevel, levelInfo);
    const std::string levelTitle = (IsValidPtr(levelInfo) && g_off.levelTitle >= 0)
        ? ReadFStringProp(levelInfo, g_off.levelTitle)
        : std::string();

    // 1. Collect world actors (NavigationPoints, PlayerStarts, Doors, Movers, Spawners, Pickups, Buttons, Ladders, Objectives)
    struct SeedPoint {
        FVector pos;
        bool allowDeepSnap; // true for core spawns/navs/objectives (e.g. a-hawkfinal high spawns); false for door/mover/aux seeds
    };
    std::vector<FVector> coreFencePts;
    std::vector<FVector> extraFencePts;
    std::vector<FVector> awarenessFencePts;
    std::vector<FVector> awarenessSeeds;
    std::vector<SeedPoint> rawSeeds;
    std::vector<FVector> navPoints;
    std::vector<DoorRecord> doors;
    std::vector<MoverRecord> movers;
    std::vector<PoiRecord> pois;
    SpecialWalkIndex specialWalkIdx;
    UClass* moverStaticCls = g_fnMoverStaticClass ? g_fnMoverStaticClass() : nullptr;

    ActorArrayView actors = DiscoverLevelActorsArray(xLevel, levelInfo, reinterpret_cast<AActor*>(pc));
    if (!(actors.data && actors.count > 0)) {
        // Fallback if actor array unavailable: enable non-zero walk checks globally (still protected by IsNonZeroOnlyActor!)
        specialWalkIdx.globalSpecial = true;
        specialWalkIdx.globalPawnsOnly = true;
    }
    ScanLog("Scan start map='%s' title='%s' actors=%d (ULevel+0x%X) step=%.1f maxCells=%d",
            sum.mapName.c_str(), levelTitle.c_str(), actors.count, actors.foundOffset, g_cfg.gridStep, g_cfg.maxCells);
    FlushScanLog();

    auto inspectActor = [&](AActor* a) {
        if (!IsValidPtr(a) || !g_fnGetClass) return;
        if (g_off.actorDeleteMeOff >= 0 && g_off.actorDeleteMeMask != 0 &&
            ReadBoolProp(a, g_off.actorDeleteMeOff, g_off.actorDeleteMeMask)) {
            return;
        }
        UClass* cls = g_fnGetClass(reinterpret_cast<const UObject*>(a));
        if (!IsValidPtr(cls)) return;
        const FVector loc = ReadVec(a, g_off.actorLoc);
        if (!std::isfinite(loc.X) || !std::isfinite(loc.Y) || !std::isfinite(loc.Z)) return;
        const FRotator rot = (g_off.actorRot >= 0) ? ReadRot(a, g_off.actorRot) : FRotator{0, 0, 0};

        // IMPORTANT: In SWAT4/UE2, SwatDoor inherits Engine.Door which inherits NavigationPoint!
        // Check doors FIRST before generic NavigationPoint so doors are never swallowed.
        const bool isDoorHelper = ClassNameContainsI(cls, L"DoorBuffer") || ClassNameContainsI(cls, L"AntiPortal");
        if (!isDoorHelper && (ClassInheritsNameI(cls, L"SwatDoor") || ClassInheritsNameI(cls, L"Door"))) {
            DoorRecord d{};
            d.x = loc.X; d.y = loc.Y; d.z = loc.Z;
            d.yaw = rot.Yaw & 65535;
            d.isDouble = ClassInheritsNameI(cls, L"SwatDoubleDoor") || ClassNameContainsI(cls, L"Double");

            const wchar_t* nm = g_fnGetName ? g_fnGetName(reinterpret_cast<const UObject*>(a)) : L"Door";
            const wchar_t* cn = g_fnGetName ? g_fnGetName(reinterpret_cast<const UObject*>(cls)) : L"SwatDoor";
            d.name = WideToUtf8(nm ? nm : L"Door");
            d.clsName = WideToUtf8(cn ? cn : L"SwatDoor");

            UObject* doorObj = reinterpret_cast<UObject*>(a);

            // Query official SWAT4 SwatDoor properties & UFunctions to distinguish real interactive
            // doors from empty doorways / removed door frames!
            float doorWidth = 0.0f;
            if (CallZeroArgFloatUFunc(doorObj, L"GetDoorwayWidth", doorWidth) &&
                doorWidth >= 24.0f && doorWidth <= 240.0f) {
                d.width = doorWidth;
            } else {
                d.width = d.isDouble ? 120.0f : 64.0f;
            }

            bool emptyRet = false;
            if (CallZeroArgBoolUFunc(doorObj, L"IsEmptyDoorway", emptyRet)) {
                d.isEmpty = emptyRet;
            }
            if (ClassNameContainsI(cls, L"WithoutDoor")) {
                d.isEmpty = true;
            }

            bool brokenRet = false;
            if (CallZeroArgBoolUFunc(doorObj, L"IsBroken", brokenRet)) {
                d.isBroken = brokenRet;
            } else {
                int32_t offBroken = -1; uint32_t maskBroken = 0;
                if (FindPropertyInClass(cls, L"bIsBroken", offBroken, &maskBroken)) {
                    d.isBroken = ReadBoolProp(a, offBroken, maskBroken);
                }
            }

            int32_t offNoDoor = -1; uint32_t maskNoDoor = 0;
            if (FindPropertyInClass(cls, L"bNoDoor", offNoDoor, &maskNoDoor)) {
                d.noDoor = ReadBoolProp(a, offNoDoor, maskNoDoor);
            }

            bool openRet = false;
            if (CallZeroArgBoolUFunc(doorObj, L"IsOpen", openRet)) {
                d.isOpen = openRet;
            } else {
                int32_t offInitOpen = -1; uint32_t maskInitOpen = 0;
                if (FindPropertyInClass(cls, L"bWasInitiallyOpen", offInitOpen, &maskInitOpen)) {
                    d.isOpen = ReadBoolProp(a, offInitOpen, maskInitOpen);
                }
            }

            bool openLeftRet = false, openRightRet = false;
            const bool gotLeft = CallZeroArgBoolUFunc(doorObj, L"IsOpenLeft", openLeftRet);
            const bool gotRight = CallZeroArgBoolUFunc(doorObj, L"IsOpenRight", openRightRet);
            if (gotLeft && openLeftRet) {
                d.openDir = 1;
                d.isOpen = true;
            } else if (gotRight && openRightRet) {
                d.openDir = 2;
                d.isOpen = true;
            } else if (d.isOpen) {
                int32_t offOpenLeft = -1; uint32_t maskOpenLeft = 0;
                if (FindPropertyInClass(cls, L"bDoorOpenLeft", offOpenLeft, &maskOpenLeft)) {
                    d.openDir = ReadBoolProp(a, offOpenLeft, maskOpenLeft) ? 1 : 2;
                } else {
                    d.openDir = 1;
                }
            }

            bool lockedRet = false;
            if (CallZeroArgBoolUFunc(doorObj, L"IsLocked", lockedRet)) {
                d.isLocked = lockedRet;
            } else {
                int32_t offLocked = -1; uint32_t maskLocked = 0;
                if (FindPropertyInClass(cls, L"bIsLocked", offLocked, &maskLocked)) {
                    d.isLocked = ReadBoolProp(a, offLocked, maskLocked);
                }
            }

            // Check attached DoorModel pointers:
            // - DoubleDoor: capture LeftHingeDoorModel & RightHingeDoorModel into `d.models`.
            // - SingleDoor: inspect `DoorModel` ONLY to verify live visibility (`d.hasModel`); do NOT push
            //   SingleDoor.DoorModel into `d.models` because UE2 places its Actor.Location at the doorway CENTER
            //   (along=0), not the hinge (-w/2), which otherwise causes hinge-based wall carving to erase 45 UU of solid wall!
            int32_t offSingleModel = -1, offLeftModel = -1, offRightModel = -1;
            const bool hasSingleProp = FindPropertyInClass(cls, L"DoorModel", offSingleModel);
            const bool hasLeftProp = FindPropertyInClass(cls, L"LeftHingeDoorModel", offLeftModel);
            const bool hasRightProp = FindPropertyInClass(cls, L"RightHingeDoorModel", offRightModel);
            if (hasLeftProp || hasRightProp) {
                void* leftPtr = hasLeftProp ? ReadPtr(a, offLeftModel) : nullptr;
                void* rightPtr = hasRightProp ? ReadPtr(a, offRightModel) : nullptr;
                auto addDoorModelPtr = [&](char side, void* ptr, void* dupA) {
                    if (!ptr || ptr == dupA || !IsLiveVisibleActorPtr(ptr)) return;
                    const FVector ml = ReadVec(ptr, g_off.actorLoc);
                    const FRotator mr = (g_off.actorRot >= 0) ? ReadRot(ptr, g_off.actorRot) : FRotator{0, 0, 0};
                    if (std::isfinite(ml.X) && std::isfinite(ml.Y) && std::isfinite(ml.Z)) {
                        d.models.push_back({side, ml.X, ml.Y, ml.Z, mr.Yaw & 65535});
                    }
                };
                addDoorModelPtr('L', leftPtr, nullptr);
                addDoorModelPtr('R', rightPtr, leftPtr);
                if (d.models.size() >= 2) {
                    d.isDouble = true;
                }
                d.hasModel = !d.models.empty();
            } else if (hasSingleProp) {
                void* singlePtr = ReadPtr(a, offSingleModel);
                d.hasModel = IsLiveVisibleActorPtr(singlePtr);
            } else {
                d.hasModel = !d.isEmpty && !d.noDoor;
            }

            d.interactive = !d.isEmpty && !d.isBroken && !d.noDoor && d.hasModel;
            doors.push_back(d);

            if (!d.models.empty()) {
                ScanLog("  Door '%s' (%s) @ (%.0f,%.0f,%.0f) yaw=%d w=%.0f dbl=%d interactive=%d [empty=%d broken=%d noDoor=%d open=%d dir=%d locked=%d] m0=%c(%.0f,%.0f,yaw=%d) models=%zu",
                        d.name.c_str(), d.clsName.c_str(), d.x, d.y, d.z, d.yaw, d.width, d.isDouble ? 1 : 0,
                        d.interactive ? 1 : 0, d.isEmpty ? 1 : 0, d.isBroken ? 1 : 0,
                        d.noDoor ? 1 : 0, d.isOpen ? 1 : 0, d.openDir, d.isLocked ? 1 : 0,
                        d.models[0].side, d.models[0].x, d.models[0].y, d.models[0].yaw, d.models.size());
            } else {
                ScanLog("  Door '%s' (%s) @ (%.0f,%.0f,%.0f) yaw=%d w=%.0f dbl=%d interactive=%d [empty=%d broken=%d noDoor=%d open=%d dir=%d locked=%d] models=0",
                        d.name.c_str(), d.clsName.c_str(), d.x, d.y, d.z, d.yaw, d.width, d.isDouble ? 1 : 0,
                        d.interactive ? 1 : 0, d.isEmpty ? 1 : 0, d.isBroken ? 1 : 0,
                        d.noDoor ? 1 : 0, d.isOpen ? 1 : 0, d.openDir, d.isLocked ? 1 : 0);
            }

            // Seed both perpendicular room sides of every doorway (40 UU standard + 68 UU for thick bunker/vault walls)
            // plus doorway center. NEVER seed along the door leaf (+/- (fx,fy)*68) which lands inside flanking wall cavities!
            constexpr float kRotToRad = 3.14159265358979323846f / 32768.0f;
            const float rad = static_cast<float>(d.yaw) * kRotToRad;
            const float fx = std::cos(rad);
            const float fy = std::sin(rad);
            rawSeeds.push_back({{d.x, d.y, d.z + 16.0f}, false});
            static constexpr float kDoorSeedDists[2] = { 40.0f, 68.0f };
            for (float dd : kDoorSeedDists) {
                rawSeeds.push_back({{d.x - fy * dd, d.y + fx * dd, d.z + 16.0f}, false});
                rawSeeds.push_back({{d.x + fy * dd, d.y - fx * dd, d.z + 16.0f}, false});
            }
            coreFencePts.push_back(loc);
            return;
        }

        // Check UE2 Engine.Mover (electric sliding doors, rolling gates, rotating/sliding bridges, elevators)
        const bool isMover = (IsValidPtr(moverStaticCls) && g_fnIsA(reinterpret_cast<const UObject*>(a), moverStaticCls)) ||
                             ClassInheritsNameI(cls, L"Mover");
        if (isMover) {
            MoverRecord mr{};
            std::vector<FVector> mSeeds;
            if (ExtractMoverRecord(a, cls, mr, mSeeds)) {
                for (const auto& ms : mSeeds) rawSeeds.push_back({ms, false});
                for (const auto& obb : mr.keyObbs) {
                    const float halfSpan = std::max(obb.w, obb.d) * 0.5f;
                    extraFencePts.push_back({obb.cx - halfSpan, obb.cy - halfSpan, obb.zMin});
                    extraFencePts.push_back({obb.cx + halfSpan, obb.cy + halfSpan, obb.zMax});
                }
                movers.push_back(std::move(mr));
            }
            return;
        }

        // Check spawns independently (SwatMPStartPoint / SwatStartPointBase may not inherit NavigationPoint)
        if (ClassInheritsNameI(cls, L"PlayerStart") ||
            ClassInheritsNameI(cls, L"SwatStartPointBase") ||
            ClassInheritsNameI(cls, L"SwatMPStartPoint") ||
            ClassNameContainsI(cls, L"StartPoint")) {
            PoiRecord p{};
            p.x = loc.X; p.y = loc.Y; p.z = loc.Z;
            p.yaw = rot.Yaw & 65535;
            p.kind = "spawn";
            const wchar_t* nm = g_fnGetName ? g_fnGetName(reinterpret_cast<const UObject*>(a)) : L"";
            const wchar_t* cn = g_fnGetName ? g_fnGetName(reinterpret_cast<const UObject*>(cls)) : L"PlayerStart";
            std::string label = WideToUtf8(cn ? cn : L"PlayerStart");
            std::string inst = WideToUtf8(nm ? nm : L"");
            if (!inst.empty() && inst != label) label += ":" + inst;
            p.label = label;
            pois.push_back(p);
            rawSeeds.push_back({loc, true});
            navPoints.push_back(loc);
            coreFencePts.push_back(loc);
            return;
        }

        if (ClassInheritsNameI(cls, L"BombBase") ||
            ClassInheritsNameI(cls, L"VIPGoalBase") ||
            ClassNameContainsI(cls, L"BombBase") ||
            ClassNameContainsI(cls, L"VIPGoal") ||
            ClassNameContainsI(cls, L"Briefcase")) {
            PoiRecord p{};
            p.x = loc.X; p.y = loc.Y; p.z = loc.Z;
            p.yaw = rot.Yaw & 65535;
            p.kind = ClassNameContainsI(cls, L"Bomb") ? "bomb"
                   : (ClassNameContainsI(cls, L"VIP") ? "vip_goal" : "objective");
            const wchar_t* nm = g_fnGetName ? g_fnGetName(reinterpret_cast<const UObject*>(a)) : L"POI";
            p.label = WideToUtf8(nm ? nm : L"POI");
            pois.push_back(p);
            rawSeeds.push_back({loc, true});
            coreFencePts.push_back(loc);
            return;
        }

        if (ClassInheritsNameI(cls, L"NavigationPoint")) {
            rawSeeds.push_back({loc, true});
            navPoints.push_back(loc);
            coreFencePts.push_back(loc);
            return;
        }

        // Expanded gameplay seeds (eliminates fence-clipped maps & unseeded-room maps across the corpus!)
        if (ClassInheritsNameI(cls, L"SpawnerBase") ||
            ClassInheritsNameI(cls, L"EnemySpawner") ||
            ClassInheritsNameI(cls, L"HostageSpawner") ||
            ClassInheritsNameI(cls, L"MPSpawner") ||
            ClassInheritsNameI(cls, L"HandheldEquipmentPickup") ||
            ClassNameContainsI(cls, L"Training_Button") ||
            ClassNameContainsI(cls, L"TrainingButton") ||
            ClassInheritsNameI(cls, L"UseTrigger") ||
            ClassNameContainsI(cls, L"PopupRWO")) {
            if (!IsActorInSkyZone(a)) {
                rawSeeds.push_back({loc, false});
                if (!IsActorEmbeddedInSolidBsp(a)) {
                    extraFencePts.push_back(loc);
                }
            }
            return;
        }

        if (ClassInheritsNameI(cls, L"LadderVolume")) {
            if (!IsActorInSkyZone(a)) {
                float halfH = (g_off.actorColHeight >= 0) ? ReadFloat(a, g_off.actorColHeight) : 96.0f;
                if (!std::isfinite(halfH) || halfH < 32.0f || halfH > 1024.0f) halfH = 96.0f;
                rawSeeds.push_back({{loc.X, loc.Y, loc.Z - halfH + 32.0f}, true});
                rawSeeds.push_back({{loc.X, loc.Y, loc.Z + halfH + 32.0f}, true});
                extraFencePts.push_back(loc);
            }
            return;
        }

        // Index BlockingVolumes (both bWorldGeometry=true and BlockingVolumePawnsOnly) & shoot-through
        // non-zero-only StaticMeshActors (e.g. metal fire-escape gratings) into O(1) 64x64 tile sets.
        const bool isBlockingVol = ClassInheritsNameI(cls, L"BlockingVolume");
        const bool bCollide = (g_off.actorCollideOff < 0 || g_off.actorCollideMask == 0) ||
                              ReadBoolProp(a, g_off.actorCollideOff, g_off.actorCollideMask);
        const bool bBlkZero = (g_off.actorBlockZeroOff < 0 || g_off.actorBlockZeroMask == 0) ||
                              ReadBoolProp(a, g_off.actorBlockZeroOff, g_off.actorBlockZeroMask);
        const bool bBlkNonZero = (g_off.actorBlockNonZeroOff < 0 || g_off.actorBlockNonZeroMask == 0) ||
                                 ReadBoolProp(a, g_off.actorBlockNonZeroOff, g_off.actorBlockNonZeroMask);
        const bool bWorldGeom = (g_off.actorWorldGeomOff >= 0 && g_off.actorWorldGeomMask != 0) &&
                                ReadBoolProp(a, g_off.actorWorldGeomOff, g_off.actorWorldGeomMask);
        const bool isShootThroughWorldMesh = !isBlockingVol && bCollide && bWorldGeom && !bBlkZero && bBlkNonZero &&
                                             IsStaticMeshActorFast(a);
        if ((isBlockingVol && bCollide && bBlkNonZero) || isShootThroughWorldMesh) {
            if (!IsActorInSkyZone(a)) {
                const bool isPawnsOnly = isBlockingVol && !bWorldGeom;
                swat4mover::FBox worldBox{};
                bool gotWorldBox = false;
                if (isBlockingVol && g_off.actorBrush >= 0 && g_fnModelGetCollisionBBox) {
                    void* br = ReadPtr(a, g_off.actorBrush);
                    if (IsValidPtr(br)) {
                        g_fnModelGetCollisionBBox(br, &worldBox, a);
                        gotWorldBox = (worldBox.isValid != 0 &&
                                       swat4mover::IsFiniteVec(worldBox.min) &&
                                       swat4mover::IsFiniteVec(worldBox.max) &&
                                       worldBox.max.x >= worldBox.min.x &&
                                       worldBox.max.y >= worldBox.min.y);
                    }
                } else if (isShootThroughWorldMesh && g_off.actorStaticMesh >= 0 && g_fnSmGetCollisionBBox) {
                    void* sm = ReadPtr(a, g_off.actorStaticMesh);
                    if (IsValidPtr(sm)) {
                        g_fnSmGetCollisionBBox(sm, &worldBox, a);
                        gotWorldBox = (worldBox.isValid != 0 &&
                                       swat4mover::IsFiniteVec(worldBox.min) &&
                                       swat4mover::IsFiniteVec(worldBox.max) &&
                                       worldBox.max.x >= worldBox.min.x &&
                                       worldBox.max.y >= worldBox.min.y);
                    }
                }
                if (gotWorldBox) {
                    specialWalkIdx.addWorldBox(worldBox.min.x, worldBox.min.y, worldBox.max.x, worldBox.max.y, isPawnsOnly);
                } else {
                    specialWalkIdx.globalSpecial = true;
                    if (isPawnsOnly) specialWalkIdx.globalPawnsOnly = true;
                }
            }
            return;
        }

        if (ClassInheritsNameI(cls, L"AwarenessPoint")) {
            if (!IsActorInSkyZone(a) && !IsActorEmbeddedInSolidBsp(a)) {
                awarenessSeeds.push_back(loc);
                awarenessFencePts.push_back(loc);
            }
            return;
        }
    };

    if (actors.data && actors.count > 0) {
        for (int32_t i = 0; i < actors.count; ++i) {
            inspectActor(actors.data[i]);
        }
    } else if (IsValidPtr(levelInfo) && g_off.levelNavList >= 0 && g_off.navNext >= 0) {
        // Fallback: walk LevelInfo.NavigationPointList reflected linked list
        AActor* nav = static_cast<AActor*>(ReadPtr(levelInfo, g_off.levelNavList));
        for (int guard = 0; guard < 16384 && IsValidPtr(nav); ++guard) {
            const FVector loc = ReadVec(nav, g_off.actorLoc);
            if (std::isfinite(loc.X) && std::isfinite(loc.Y) && std::isfinite(loc.Z)) {
                rawSeeds.push_back({loc, true});
                navPoints.push_back(loc);
                coreFencePts.push_back(loc);
            }
            nav = static_cast<AActor*>(ReadPtr(nav, g_off.navNext));
        }
    }

    // Always include current player/camera location as fallback seed
    if (IsValidPtr(pawn)) {
        const FVector pl = ReadVec(pawn, g_off.actorLoc);
        rawSeeds.push_back({pl, true});
        coreFencePts.push_back(pl);
    } else {
        const FVector cl = ReadVec(pc, g_off.actorLoc);
        rawSeeds.push_back({cl, true});
        coreFencePts.push_back(cl);
    }

    if (rawSeeds.empty()) {
        sum.error = "No seed points found in level";
        return sum;
    }

    // Compute outlier-protected spatial bounding fence around all gameplay seeds, doors, spawners, pickups & tactical Movers
    std::vector<FVector> fallbackCorePts;
    if (coreFencePts.empty()) {
        fallbackCorePts.reserve(rawSeeds.size());
        for (const auto& s : rawSeeds) fallbackCorePts.push_back(s.pos);
    }
    const std::vector<FVector>& basePts = !coreFencePts.empty() ? coreFencePts : fallbackCorePts;
    float coreMinX = basePts[0].X, coreMaxX = basePts[0].X;
    float coreMinY = basePts[0].Y, coreMaxY = basePts[0].Y;
    float coreMinZ = basePts[0].Z, coreMaxZ = basePts[0].Z;
    for (const auto& s : basePts) {
        if (s.X < coreMinX) coreMinX = s.X;
        if (s.X > coreMaxX) coreMaxX = s.X;
        if (s.Y < coreMinY) coreMinY = s.Y;
        if (s.Y > coreMaxY) coreMaxY = s.Y;
        if (s.Z < coreMinZ) coreMinZ = s.Z;
        if (s.Z > coreMaxZ) coreMaxZ = s.Z;
    }
    float minX = coreMinX, maxX = coreMaxX;
    float minY = coreMinY, maxY = coreMaxY;
    float minZ = coreMinZ, maxZ = coreMaxZ;
    auto expandFenceClamped = [&](const FVector& s, float maxOutlierXY, float maxOutlierZ) {
        if (!std::isfinite(s.X) || !std::isfinite(s.Y) || !std::isfinite(s.Z)) return;
        if (s.X < coreMinX - maxOutlierXY || s.X > coreMaxX + maxOutlierXY ||
            s.Y < coreMinY - maxOutlierXY || s.Y > coreMaxY + maxOutlierXY ||
            s.Z < coreMinZ - maxOutlierZ || s.Z > coreMaxZ + maxOutlierZ) {
            return;
        }
        if (s.X < minX) minX = s.X;
        if (s.X > maxX) maxX = s.X;
        if (s.Y < minY) minY = s.Y;
        if (s.Y > maxY) maxY = s.Y;
        if (s.Z < minZ) minZ = s.Z;
        if (s.Z > maxZ) maxZ = s.Z;
    };
    for (const auto& s : extraFencePts) expandFenceClamped(s, 3200.0f, 960.0f);
    for (const auto& s : awarenessFencePts) expandFenceClamped(s, 2000.0f, 320.0f);
    // Only admit AwarenessPoint seeds within playable Z range (prevents sky/rooftop look-at markers seeding Z=1101 roofs!)
    for (const auto& s : awarenessSeeds) {
        if (s.Z >= coreMinZ - 240.0f && s.Z <= coreMaxZ + 320.0f &&
            s.X >= coreMinX - 2000.0f && s.X <= coreMaxX + 2000.0f &&
            s.Y >= coreMinY - 2000.0f && s.Y <= coreMaxY + 2000.0f) {
            rawSeeds.push_back({s, false});
        }
    }

    const float pad = g_cfg.boundPadding;
    const float fenceMinX = minX - pad;
    const float fenceMaxX = maxX + pad;
    const float fenceMinY = minY - pad;
    const float fenceMaxY = maxY + pad;
    const float fenceMinZ = minZ - 640.0f;
    const float fenceMaxZ = maxZ + 640.0f;

    // 2. 2.5D BFS Flood Fill + Exact SWAT4 Eye-Height Static World LiDAR
    // Verified from SwatPawn.ini:
    //   Standing eye height = CollisionHeight(64) + BaseEyeHeight(48) = 112 UU
    //   Crouched eye height = CrouchHeight(45) + CrouchEyeHeight(35)  = 80 UU
    //   Crouched body height = 2 * CrouchHeight(45)                   = 90 UU
    const float step = g_cfg.gridStep;
    const float invStep = 1.0f / step;
    const float layerBin = g_cfg.floorLayerBin;
    const float standEyeH = g_cfg.standEyeHeight;
    const float crouchEyeH = g_cfg.crouchEyeHeight;
    const float loH = g_cfg.lowRayHeight;
    const float midBodyH = (loH + crouchEyeH) * 0.5f; // ~53 UU waist/chest body collision probe
    const float headroomH = g_cfg.headroomHeight;
    const float wallLookAhead = g_cfg.wallLookAhead;
    const float maxStepUp = g_cfg.maxStepUp;
    const float maxDropDown = g_cfg.maxDropDown;
    const size_t maxCells = static_cast<size_t>(g_cfg.maxCells);

    constexpr uint32_t kNoNext = SpatialTileHeadMap::kNoNext;
    ChunkedArray<CellRecord, 16> cells;
    ChunkedArray<uint32_t, 16> cellNext;
    std::vector<WallHitRecord> wallHits;
    wallHits.reserve(32768);
    std::unordered_set<uint64_t> hitDedup;
    hitDedup.reserve(32768);
    auto pushWallHitUnique = [&](float x, float y, float zVal, float nx, float ny, uint8_t kind) {
        // Quantize to ~4 UU x 4 UU x 48 UU + kind to avoid redundant points from look-ahead probes
        const int32_t qx = static_cast<int32_t>(std::lround(x * 0.25f));
        const int32_t qy = static_cast<int32_t>(std::lround(y * 0.25f));
        const int32_t qz = static_cast<int32_t>(std::lround(zVal / 48.0f));
        const uint64_t hKey = (static_cast<uint64_t>(static_cast<uint32_t>(qx) & 0xFFFFFu) << 44) |
                              (static_cast<uint64_t>(static_cast<uint32_t>(qy) & 0xFFFFFu) << 24) |
                              (static_cast<uint64_t>(static_cast<uint32_t>(qz) & 0xFFFFu) << 8) |
                              static_cast<uint64_t>(kind);
        if (hitDedup.insert(hKey).second) {
            wallHits.push_back({x, y, zVal, nx, ny, kind});
        }
    };
    SpatialTileHeadMap xyTiles;
    std::deque<uint32_t> bfsQ;
    bool hitMaxCells = false;
    bool hitMemGuard = false;
    bool abortedByUser = false;
    ScanWindowTitleScope titleScope(FindProcessMainWindow());
    titleScope.setProgress(sum.mapName, 0, maxCells, 0);

    // O(1) lookup for an already-visited neighbor cell within legal vertical step range [z - maxDropDown, z + maxStepUp]
    auto findVisitedNeighborInStep = [&](int32_t gx, int32_t gy, float baseZ) -> int32_t {
        if (gx < -32767 || gx > 32767 || gy < -32767 || gy > 32767) return -1;
        uint32_t bestIdx = kNoNext;
        float bestAbsDz = 1e9f;
        for (uint32_t idx = xyTiles.getHead(gx, gy); idx != kNoNext; idx = cellNext[idx]) {
            const float dz = cells[idx].z - baseZ;
            if (dz <= maxStepUp && dz >= -maxDropDown) {
                const float adz = std::fabs(dz);
                if (adz < bestAbsDz) {
                    bestAbsDz = adz;
                    bestIdx = idx;
                }
            }
        }
        return (bestIdx != kNoNext) ? static_cast<int32_t>(bestIdx) : -1;
    };

    auto tryInsertCell = [&](int32_t gx, int32_t gy, float floorZ) -> int32_t {
        if (gx < -32767 || gx > 32767 || gy < -32767 || gy > 32767) return -1;
        const float cx = (static_cast<float>(gx) + 0.5f) * step;
        const float cy = (static_cast<float>(gy) + 0.5f) * step;
        if (cx < fenceMinX || cx > fenceMaxX || cy < fenceMinY || cy > fenceMaxY ||
            floorZ < fenceMinZ || floorZ > fenceMaxZ) {
            return -1;
        }
        for (uint32_t idx = xyTiles.getHead(gx, gy); idx != kNoNext; idx = cellNext[idx]) {
            if (std::fabs(cells[idx].z - floorZ) < layerBin) {
                return -1; // Already visited on this floor layer
            }
        }
        if (cells.size() >= maxCells) {
            hitMaxCells = true;
            return -1;
        }
        uint32_t* headSlot = xyTiles.getOrCreateHeadSlot(gx, gy);
        if (!headSlot) {
            hitMaxCells = true;
            hitMemGuard = true;
            return -1;
        }
        const uint32_t newIdx = static_cast<uint32_t>(cells.size());
        CellRecord c{};
        c.gx = static_cast<int16_t>(gx);
        c.gy = static_cast<int16_t>(gy);
        c.z = floorZ;
        if (!cells.push_back(c)) {
            hitMaxCells = true;
            hitMemGuard = true;
            return -1;
        }
        if (!cellNext.push_back(*headSlot)) {
            hitMaxCells = true;
            hitMemGuard = true;
            return -1;
        }
        *headSlot = newIdx;
        bfsQ.push_back(newIdx);
        return static_cast<int32_t>(newIdx);
    };

    // Snap seeds onto real walkable floors:
    // - Core spawns/navs/objectives (`allowDeepSnap=true`) allow 2-stage snap down to -320 UU (for high spawns like a-hawkfinal)
    //   and 17-point jitter to rescue wall-touching spawns.
    // - Auxiliary door/mover/spawner/awareness seeds (`allowDeepSnap=false`) use tight 9-point jitter (+/-12 UU) and
    //   shallow vertical snap ([+24..-132 UU]) so wall-adjacent seeds NEVER fall through floor seams into under-map voids!
    static constexpr int32_t kJitterDx[17] = { 0,  1, -1,  0,  0,  1, -1,  1, -1,  2, -2,  0,  0,  2, -2,  2, -2 };
    static constexpr int32_t kJitterDy[17] = { 0,  0,  0,  1, -1,  1,  1, -1, -1,  0,  0,  2, -2,  2,  2, -2, -2 };
    size_t validSeeds = 0;
    for (const auto& sp : rawSeeds) {
        const FVector& s = sp.pos;
        const int32_t gx0 = static_cast<int32_t>(std::floor(s.X * invStep));
        const int32_t gy0 = static_cast<int32_t>(std::floor(s.Y * invStep));
        const int maxJitter = sp.allowDeepSnap ? 17 : 9;
        for (int ji = 0; ji < maxJitter; ++ji) {
            const int32_t gx = gx0 + kJitterDx[ji];
            const int32_t gy = gy0 + kJitterDy[ji];
            const float cx = (static_cast<float>(gx) + 0.5f) * step;
            const float cy = (static_cast<float>(gy) + 0.5f) * step;
            float floorZ = 0.0f;
            bool gotFl = false;
            if (sp.allowDeepSnap) {
                gotFl = FindFloorAt(xLevel, traceIgnore, cx, cy, s.Z + 36.0f, s.Z - 140.0f, floorZ, specialWalkIdx) ||
                        FindFloorAt(xLevel, traceIgnore, cx, cy, s.Z - 132.0f, s.Z - 320.0f, floorZ, specialWalkIdx);
            } else {
                gotFl = FindFloorAt(xLevel, traceIgnore, cx, cy, s.Z + 24.0f, s.Z - 132.0f, floorZ, specialWalkIdx);
            }
            if (gotFl && HasHeadroomAt(xLevel, traceIgnore, cx, cy, floorZ, headroomH)) {
                if (tryInsertCell(gx, gy, floorZ) >= 0) {
                    ++validSeeds;
                }
                break;
            }
        }
    }
    sum.seedCount = validSeeds;

    // Sanitize UE2 2D hit normal against ray direction:
    // A valid front-facing wall/cover hit must oppose the ray (dot <= -0.25, i.e. <= ~75 deg incidence).
    // UE2 BSP/StaticMesh grazing seams occasionally return a perpendicular normal (dot ~ 0),
    // which otherwise splits a straight wall into comb-like perpendicular ticks during vectorization.
    auto sanitizeHitNormal2D = [](float rawNx, float rawNy, float rayDx, float rayDy,
                                  float& outNx, float& outNy) noexcept -> bool {
        const float len = std::sqrt(rawNx * rawNx + rawNy * rawNy);
        if (len >= 0.35f) {
            const float nx = rawNx / len;
            const float ny = rawNy / len;
            if ((nx * rayDx + ny * rayDy) <= -0.25f) {
                outNx = nx;
                outNy = ny;
                return true;
            }
        }
        const float rLen = std::sqrt(rayDx * rayDx + rayDy * rayDy);
        if (rLen > 1e-4f) {
            outNx = -rayDx / rLen;
            outNy = -rayDy / rLen;
        } else {
            outNx = 1.0f;
            outNy = 0.0f;
        }
        return false;
    };

    // Helper: verify that a candidate wall surface point is a true full-height solid wall.
    // Fires 3 look-ahead rays: crouched (80 UU), standing (112 UU), and over-cabinet/fridge (156 UU)
    // so tall kitchen fridges / shelves / range hoods in front of a real wall never hide the main wall behind!
    auto probeLookAheadSolidWall = [&](float originX, float originY, float zVal, float dirX, float dirY) {
        if (wallLookAhead <= step) return;
        const float farX = originX + dirX * wallLookAhead;
        const float farY = originY + dirY * wallLookAhead;
        const float highWallH = standEyeH + 44.0f; // ~156 UU: clears tall fridges/shelves/hoods, hits true walls
        FCheckResult farStand{}, farCrouch{}, farUpper{};
        const bool fBlkS = LineTraceStatic(
            xLevel, traceIgnore, {originX, originY, zVal + standEyeH}, {farX, farY, zVal + standEyeH}, farStand);
        const bool fBlkC = LineTraceStatic(
            xLevel, traceIgnore, {originX, originY, zVal + crouchEyeH}, {farX, farY, zVal + crouchEyeH}, farCrouch);
        const bool fBlkU = LineTraceStatic(
            xLevel, traceIgnore, {originX, originY, zVal + highWallH}, {farX, farY, zVal + highWallH}, farUpper);
        if (!fBlkS && !fBlkC && !fBlkU) return;

        // Sort unique candidate planes from deepest to nearest (true structural wall sits behind appliances)
        const FCheckResult* cands[3] = { nullptr, nullptr, nullptr };
        int nCand = 0;
        if (fBlkU) cands[nCand++] = &farUpper;
        if (fBlkC) cands[nCand++] = &farCrouch;
        if (fBlkS) cands[nCand++] = &farStand;
        for (int a = 0; a < nCand; ++a) {
            for (int b = a + 1; b < nCand; ++b) {
                if (cands[b]->Time > cands[a]->Time) {
                    const FCheckResult* tmp = cands[a]; cands[a] = cands[b]; cands[b] = tmp;
                }
            }
        }

        for (int ci = 0; ci < nCand; ++ci) {
            const FCheckResult& c = *cands[ci];
            if (std::fabs(c.Normal.Z) >= 0.55f) continue;
            if (c.Location.X < fenceMinX || c.Location.X > fenceMaxX ||
                c.Location.Y < fenceMinY || c.Location.Y > fenceMaxY) {
                continue;
            }
            float ux = 0.0f, uy = 0.0f;
            sanitizeHitNormal2D(c.Normal.X, c.Normal.Y, dirX, dirY, ux, uy);
            const float sx = c.Location.X + ux * 9.0f;
            const float sy = c.Location.Y + uy * 9.0f;
            const float ex = c.Location.X - ux * 9.0f;
            const float ey = c.Location.Y - uy * 9.0f;
            FCheckResult vS{}, vC{}, vU{};
            const bool okS = LineTraceStatic(xLevel, traceIgnore, {sx, sy, zVal + standEyeH}, {ex, ey, zVal + standEyeH}, vS);
            const bool okC = okS && LineTraceStatic(xLevel, traceIgnore, {sx, sy, zVal + crouchEyeH}, {ex, ey, zVal + crouchEyeH}, vC);
            const float hitDist = c.Time * wallLookAhead;
            // For distant hits (> 110 UU), also require upper structural wall (144 UU) to block curb trash cans/cars
            const bool needUpper = (hitDist > 110.0f);
            const bool okU = !needUpper || (okC && LineTraceStatic(
                xLevel, traceIgnore, {sx, sy, zVal + standEyeH + 32.0f}, {ex, ey, zVal + standEyeH + 32.0f}, vU) &&
                std::fabs(vU.Normal.Z) < 0.55f);
            if (okS && okC && okU &&
                std::fabs(vS.Normal.Z) < 0.55f &&
                std::fabs(vC.Normal.Z) < 0.55f) {
                pushWallHitUnique(c.Location.X, c.Location.Y, zVal, ux, uy, 0);
                break;
            }
        }
    };

    static constexpr int32_t kDx[4] = { 1, -1, 0, 0 };
    static constexpr int32_t kDy[4] = { 0, 0, 1, -1 };

    uint64_t lastUiPumpMs = t0;
    uint64_t lastTitleMs = t0;
    uint64_t lastLogProgMs = t0;
    size_t poppedCount = 0;

    while (!bfsQ.empty()) {
        const uint32_t curIdx = bfsQ.front();
        bfsQ.pop_front();
        ++poppedCount;

        // Keep Windows responsive (anti-freeze), update live title-bar progress, and support ESC abort
        if ((poppedCount & 1023u) == 0u) {
            const uint64_t nowMs = GetTickCount64();
            if ((nowMs - lastUiPumpMs) >= 120) {
                lastUiPumpMs = nowMs;
                PumpWindowKeepAlive(titleScope.hwnd);
                if (((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0) && IsCurrentProcessForeground()) {
                    abortedByUser = true;
                    break;
                }
            }
            if ((nowMs - lastTitleMs) >= 350) {
                lastTitleMs = nowMs;
                titleScope.setProgress(sum.mapName, cells.size(), maxCells, nowMs - t0);
            }
            if ((nowMs - lastLogProgMs) >= 5000) {
                lastLogProgMs = nowMs;
                ScanLog("Scan progress map='%s': cells=%zu/%zu frontier=%zu walls=%zu elapsed=%ums",
                        sum.mapName.c_str(), cells.size(), maxCells, bfsQ.size(), wallHits.size(),
                        static_cast<unsigned>(nowMs - t0));
                FlushScanLog();
            }
        }

        const int32_t gx = cells[curIdx].gx;
        const int32_t gy = cells[curIdx].gy;
        const float z = cells[curIdx].z;
        const uint8_t preOpenMask = cells[curIdx].openMask;
        const float cx = (static_cast<float>(gx) + 0.5f) * step;
        const float cy = (static_cast<float>(gy) + 0.5f) * step;

        uint8_t wallMask = 0;
        uint8_t coverMask = 0;

        for (int dir = 0; dir < 4; ++dir) {
            // Optimization #1 (zero side effects): symmetric edge already verified fully clear from the neighbor!
            if ((preOpenMask & static_cast<uint8_t>(1u << dir)) != 0u) {
                continue;
            }

            const int32_t ngx = gx + kDx[dir];
            const int32_t ngy = gy + kDy[dir];
            const float nx = (static_cast<float>(ngx) + 0.5f) * step;
            const float ny = (static_cast<float>(ngy) + 0.5f) * step;

            // (A) Dual player LOS check at real SWAT4 standing (112 UU) & crouched (80 UU) eye heights!
            // - Both blocked -> true solid wall / full sightline blocker (kind = 0)
            // - Either sightline open -> sightline-permeable obstacle if unwalkable (bar counter, trash cans, cars, windows -> kind = 1)
            FCheckResult hitStand{}, hitCrouch{};
            const bool blockedStand = LineTraceStatic(
                xLevel, traceIgnore, {cx, cy, z + standEyeH}, {nx, ny, z + standEyeH}, hitStand);
            const bool blockedCrouch = LineTraceStatic(
                xLevel, traceIgnore, {cx, cy, z + crouchEyeH}, {nx, ny, z + crouchEyeH}, hitCrouch);

            if (blockedStand && blockedCrouch) {
                wallMask |= static_cast<uint8_t>(1u << dir);
                const float rdx = static_cast<float>(kDx[dir]);
                const float rdy = static_cast<float>(kDy[dir]);
                float snx = 0.0f, sny = 0.0f;
                const bool crouchVert = (std::fabs(hitCrouch.Normal.Z) < 0.65f);
                const bool standVert = (std::fabs(hitStand.Normal.Z) < 0.65f);
                if (crouchVert && sanitizeHitNormal2D(hitCrouch.Normal.X, hitCrouch.Normal.Y, rdx, rdy, snx, sny)) {
                    pushWallHitUnique(hitCrouch.Location.X, hitCrouch.Location.Y, z, snx, sny, 0);
                } else if (standVert && sanitizeHitNormal2D(hitStand.Normal.X, hitStand.Normal.Y, rdx, rdy, snx, sny)) {
                    pushWallHitUnique(hitStand.Location.X, hitStand.Location.Y, z, snx, sny, 0);
                } else if (crouchVert || standVert) {
                    const FCheckResult& bestHit = crouchVert ? hitCrouch : hitStand;
                    sanitizeHitNormal2D(bestHit.Normal.X, bestHit.Normal.Y, rdx, rdy, snx, sny);
                    pushWallHitUnique(bestHit.Location.X, bestHit.Location.Y, z, snx, sny, 0);
                }
                continue;
            }

            // (B) Optimization #2 (zero side effects): if neighbor cell already exists on this step-reachable floor,
            // reuse its verified floorZ & headroom instead of repeating FindFloorAt + HasHeadroomAt vertical traces!
            float nFloorZ = 0.0f;
            bool stepAndHeadroomOk = false;
            const int32_t existingNbIdx = findVisitedNeighborInStep(ngx, ngy, z);
            if (existingNbIdx >= 0) {
                nFloorZ = cells[static_cast<size_t>(existingNbIdx)].z;
                stepAndHeadroomOk = true;
            } else {
                const bool hasFloor = FindFloorAt(
                    xLevel, traceIgnore, nx, ny,
                    z + maxStepUp + 16.0f, z - maxDropDown - 8.0f, nFloorZ, specialWalkIdx);
                const float dz = hasFloor ? (nFloorZ - z) : -9999.0f;
                const bool stepOk = hasFloor && (dz <= maxStepUp) && (dz >= -maxDropDown);
                stepAndHeadroomOk = stepOk && HasHeadroomAt(xLevel, traceIgnore, nx, ny, nFloorZ, headroomH);
            }

            // (C) Full crouched-body walkability check (knee 26 UU, torso 53 UU, crouched head 82 UU)
            // Fast path: pure zero-extent LineTraceStatic everywhere outside BlockingVolume / shoot-through grate tiles.
            // On special tiles, also test LineTraceWalkable strictly filtered to IsNonZeroOnlyActor() so invisible
            // railings/barriers render cleanly as coverMask WITHOUT ever clipping parallel solid walls (0.5 UU seam bug)!
            const bool checkSpecialHoriz = specialWalkIdx.queryXY(cx, cy) || specialWalkIdx.queryXY(nx, ny);
            bool passable = false;
            if (stepAndHeadroomOk) {
                const float zTop = (nFloorZ > z) ? nFloorZ : z;
                auto blockedHorizAt = [&](float hZ, FCheckResult& outH) noexcept -> bool {
                    if (LineTraceStatic(xLevel, traceIgnore, {cx, cy, zTop + hZ}, {nx, ny, zTop + hZ}, outH)) {
                        return true;
                    }
                    if (checkSpecialHoriz &&
                        LineTraceWalkable(xLevel, traceIgnore, {cx, cy, zTop + hZ}, {nx, ny, zTop + hZ}, outH) &&
                        IsNonZeroOnlyActor(outH.Actor)) {
                        return true;
                    }
                    return false;
                };
                FCheckResult hKnee{}, hMid{}, hHead{};
                const bool blkKnee = blockedHorizAt(loH, hKnee);
                const bool blkMid = !blkKnee && blockedHorizAt(midBodyH, hMid);
                const bool blkHead = (!blkKnee && !blkMid) && blockedHorizAt(crouchEyeH + 2.0f, hHead);
                if (!blkKnee && !blkMid && !blkHead) {
                    passable = true;
                }
            }

            if (passable) {
                const int32_t nbIdx = (existingNbIdx >= 0) ? existingNbIdx : tryInsertCell(ngx, ngy, nFloorZ);
                if (nbIdx >= 0) {
                    cells[curIdx].openMask |= static_cast<uint8_t>(1u << dir);
                    // Only cache the reverse edge as symmetric-open when the step is reversible (<= maxStepUp);
                    // steep 25..44 UU drop-downs are one-way and must NOT suppress lower-side wall/railing checks!
                    if (std::fabs(nFloorZ - z) <= maxStepUp) {
                        cells[static_cast<size_t>(nbIdx)].openMask |= static_cast<uint8_t>(1u << (dir ^ 1));
                    }
                }
            } else {
                // Unwalkable, yet at least one player sightline (standing 112 UU or crouched 80 UU) sees across!
                // Classify as sightline-open cover / counter / trash cans / car / window sill / railing (kind = 1).
                coverMask |= static_cast<uint8_t>(1u << dir);
                FCheckResult hitCov{};
                bool gotCovHit = false;
                const float probeHeights[3] = { loH, midBodyH, crouchEyeH };
                for (float ph : probeHeights) {
                    const bool covHit =
                        LineTraceStatic(xLevel, traceIgnore, {cx, cy, z + ph}, {nx, ny, z + ph}, hitCov) ||
                        (checkSpecialHoriz &&
                         LineTraceWalkable(xLevel, traceIgnore, {cx, cy, z + ph}, {nx, ny, z + ph}, hitCov) &&
                         IsNonZeroOnlyActor(hitCov.Actor));
                    if (covHit && std::fabs(hitCov.Normal.Z) < 0.72f) {
                        gotCovHit = true;
                        break;
                    }
                }
                if (gotCovHit) {
                    float cnx = 0.0f, cny = 0.0f;
                    sanitizeHitNormal2D(hitCov.Normal.X, hitCov.Normal.Y,
                                        static_cast<float>(kDx[dir]), static_cast<float>(kDy[dir]), cnx, cny);
                    pushWallHitUnique(hitCov.Location.X, hitCov.Location.Y, z, cnx, cny, 1);
                } else {
                    pushWallHitUnique(
                        (cx + nx) * 0.5f, (cy + ny) * 0.5f, z,
                        static_cast<float>(-kDx[dir]), static_cast<float>(-kDy[dir]), 1);
                }

                // (D) Deep solid-wall look-ahead with local dual-height verification (handles hoods/cabinets/stoves)
                probeLookAheadSolidWall(cx, cy, z, static_cast<float>(kDx[dir]), static_cast<float>(kDy[dir]));
            }
        }

        // (E) Diagonal corner look-ahead when adjacent cover directions meet (fills L-shaped counter corners!)
        if (coverMask != 0 && wallLookAhead > step) {
            static constexpr float kInvSqrt2 = 0.70710678f;
            if ((coverMask & 1u) && (coverMask & 4u)) probeLookAheadSolidWall(cx, cy, z,  kInvSqrt2,  kInvSqrt2);
            if ((coverMask & 1u) && (coverMask & 8u)) probeLookAheadSolidWall(cx, cy, z,  kInvSqrt2, -kInvSqrt2);
            if ((coverMask & 2u) && (coverMask & 4u)) probeLookAheadSolidWall(cx, cy, z, -kInvSqrt2,  kInvSqrt2);
            if ((coverMask & 2u) && (coverMask & 8u)) probeLookAheadSolidWall(cx, cy, z, -kInvSqrt2, -kInvSqrt2);
        }

        cells[curIdx].wallMask = wallMask;
        cells[curIdx].coverMask = coverMask;
    }

    if (abortedByUser) {
        sum.aborted = true;
        sum.cellCount = cells.size();
        sum.maxCells = maxCells;
        sum.elapsedMs = static_cast<uint32_t>(GetTickCount64() - t0);
        sum.error = "Aborted by ESC";
        ScanLog("Scan ABORTED by ESC map='%s': cells=%zu/%zu elapsed=%ums",
                sum.mapName.c_str(), sum.cellCount, sum.maxCells, sum.elapsedMs);
        FlushScanLog();
        return sum;
    }

    // Stage 3 Mover post-BFS cleanup:
    //   (a) Playable-hull proximity check against scanned cells (drops off-map submarines / 492-UU chandeliers)
    //   (b) Co-moving elevator ceiling-trim dedup (drops flat lights welded to elevator roofs)
    //   (c) Deterministic sort by UE2 object name + double-leaf sliding door pairing + M1..MN IDs
    if (!movers.empty()) {
        auto hasNearbyScannedCell = [&](float px, float py, float zMin, float zMax) -> bool {
            const int32_t cgx = static_cast<int32_t>(std::floor(px * invStep));
            const int32_t cgy = static_cast<int32_t>(std::floor(py * invStep));
            const int32_t rCells = static_cast<int32_t>(std::ceil(320.0f * invStep));
            const int32_t stride = (rCells > 10) ? 2 : 1;
            for (int32_t dx = -rCells; dx <= rCells; dx += stride) {
                for (int32_t dy = -rCells; dy <= rCells; dy += stride) {
                    for (uint32_t idx = xyTiles.getHead(cgx + dx, cgy + dy); idx != kNoNext; idx = cellNext[idx]) {
                        const float cz = cells[idx].z;
                        if (cz >= zMin - 220.0f && cz <= zMax + 160.0f) {
                            return true;
                        }
                    }
                }
            }
            return false;
        };

        std::vector<MoverRecord> keptMovers;
        keptMovers.reserve(movers.size());
        for (auto& m : movers) {
            bool nearPlayable = false;
            for (const auto& obb : m.keyObbs) {
                const float rad = obb.yawDeg * (swat4mover::kPi / 180.0f);
                const float ux = std::cos(rad) * (obb.w * 0.5f);
                const float uy = std::sin(rad) * (obb.w * 0.5f);
                if (hasNearbyScannedCell(obb.cx, obb.cy, obb.zMin, obb.zMax) ||
                    hasNearbyScannedCell(obb.cx + ux, obb.cy + uy, obb.zMin, obb.zMax) ||
                    hasNearbyScannedCell(obb.cx - ux, obb.cy - uy, obb.zMin, obb.zMax)) {
                    nearPlayable = true;
                    break;
                }
            }
            if (nearPlayable) keptMovers.push_back(std::move(m));
        }

        // Remove co-moving flat elevator ceiling-trim fixtures (h <= 24 UU inside taller Elevator cabin)
        std::vector<MoverRecord> dedupMovers;
        dedupMovers.reserve(keptMovers.size());
        for (size_t i = 0; i < keptMovers.size(); ++i) {
            const auto& m = keptMovers[i];
            bool isCeilingTrim = false;
            if (!m.keyObbs.empty() && m.keyObbs[0].h <= 24.0f) {
                for (size_t j = 0; j < keptMovers.size(); ++j) {
                    if (i == j) continue;
                    const auto& c = keptMovers[j];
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
            if (!isCeilingTrim) dedupMovers.push_back(m);
        }

        std::sort(dedupMovers.begin(), dedupMovers.end(), [](const MoverRecord& a, const MoverRecord& b) {
            return a.name < b.name;
        });

        std::vector<swat4mover::PairCandidate> pairCands;
        pairCands.reserve(dedupMovers.size());
        for (const auto& m : dedupMovers) {
            swat4mover::PairCandidate pcCand{};
            pcCand.kind = m.kind;
            pcCand.obb0 = m.keyObbs[0];
            pcCand.moveDx = m.moveDx;
            pcCand.moveDy = m.moveDy;
            pairCands.push_back(pcCand);
        }
        swat4mover::AssignDoubleSlidingPairs(pairCands);
        for (size_t i = 0; i < dedupMovers.size(); ++i) {
            dedupMovers[i].pairGroup = pairCands[i].pairGroup;
            char idBuf[24] = {};
            std::snprintf(idBuf, sizeof(idBuf), "M%u", static_cast<unsigned>(i + 1));
            dedupMovers[i].id = idBuf;
        }
        movers.swap(dedupMovers);
    }

    // 3. Write compact scan JSON directly to disk (pump window during huge multi-million cell writes!)
    if (hitMemGuard) {
        ScanLog("Notice: 32-bit virtual memory safety guard stopped BFS early at %zu cells to prevent OOM.", cells.size());
    }
    const std::wstring outDir = ResolvePathRelativeToDll(g_cfg.outputDir);
    EnsureDirectoryTreeW(outDir);
    const std::string safeMap = SanitizeFilename(sum.mapName);
    const std::wstring outPath = outDir + L"\\" + Utf8ToWide(safeMap) + L".scan.json";

    FILE* fp = _wfopen(outPath.c_str(), L"wb");
    if (!fp) {
        sum.error = "Failed to open output scan.json for writing";
        return sum;
    }

    // Fast buffered writing
    std::vector<char> ioBuf(1 << 18);
    std::setvbuf(fp, ioBuf.data(), _IOFBF, ioBuf.size());

    std::fprintf(fp, "{\n");
    std::fprintf(fp, "  \"format\": \"swat4-lidar-scan-v1\",\n");
    std::fprintf(fp, "  \"map\": \"%s\",\n", JsonEscape(sum.mapName).c_str());
    std::fprintf(fp, "  \"title\": \"%s\",\n", JsonEscape(levelTitle).c_str());
    std::fprintf(fp, "  \"grid_step\": %.2f,\n", step);
    std::fprintf(fp, "  \"floor_layer_bin\": %.2f,\n", layerBin);
    std::fprintf(fp, "  \"low_ray_height\": %.2f,\n", loH);
    std::fprintf(fp, "  \"crouch_eye_height\": %.2f,\n", crouchEyeH);
    std::fprintf(fp, "  \"stand_eye_height\": %.2f,\n", standEyeH);
    std::fprintf(fp, "  \"headroom_height\": %.2f,\n", headroomH);
    std::fprintf(fp, "  \"max_cells\": %zu,\n", maxCells);
    std::fprintf(fp, "  \"truncated\": %s,\n", hitMaxCells ? "true" : "false");
    std::fprintf(fp, "  \"trace_flags\": %u,\n", kTraceFlagsStaticWorld);

    // Doors (with full interactive / open_dir / live hinge DoorModel pose)
    std::fprintf(fp, "  \"doors\": [\n");
    for (size_t i = 0; i < doors.size(); ++i) {
        const auto& d = doors[i];
        std::fprintf(fp, "    {\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,\"yaw\":%d,\"w\":%.1f,\"dbl\":%d,\"interactive\":%d,\"empty\":%d,\"broken\":%d,\"no_door\":%d,\"has_model\":%d,\"open\":%d,\"open_dir\":%d,\"locked\":%d,\"models\":[",
                     d.x, d.y, d.z, d.yaw, d.width, d.isDouble ? 1 : 0,
                     d.interactive ? 1 : 0, d.isEmpty ? 1 : 0, d.isBroken ? 1 : 0,
                     d.noDoor ? 1 : 0, d.hasModel ? 1 : 0, d.isOpen ? 1 : 0, d.openDir, d.isLocked ? 1 : 0);
        for (size_t j = 0; j < d.models.size(); ++j) {
            const auto& m = d.models[j];
            std::fprintf(fp, "%s{\"side\":\"%c\",\"x\":%.1f,\"y\":%.1f,\"yaw\":%d}",
                         (j > 0) ? "," : "", m.side, m.x, m.y, m.yaw);
        }
        std::fprintf(fp, "],\"name\":\"%s\",\"cls\":\"%s\"}%s\n",
                     JsonEscape(d.name).c_str(), JsonEscape(d.clsName).c_str(),
                     (i + 1 < doors.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // Interactive tactical Movers (electric sliding doors, rolling gates, rotating/sliding bridges, elevators)
    std::fprintf(fp, "  \"movers\": [\n");
    for (size_t i = 0; i < movers.size(); ++i) {
        const auto& m = movers[i];
        const auto& ob = m.liveObb;
        std::fprintf(fp, "    {\"id\":\"%s\",\"name\":\"%s\",\"tag\":\"%s\",\"cls\":\"%s\",\"kind\":\"%s\",\"pair\":%d,"
                         "\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,\"z_min\":%.1f,\"z_max\":%.1f,\"yaw\":%.1f,\"w\":%.1f,\"d\":%.1f,\"h\":%.1f,"
                         "\"key\":%u,\"num_keys\":%u,\"move_time\":%.2f,\"stay_open\":%.1f,\"once\":%d,\"keys\":[",
                     JsonEscape(m.id).c_str(), JsonEscape(m.name).c_str(), JsonEscape(m.tag).c_str(),
                     JsonEscape(m.clsName).c_str(), swat4mover::MoverKindName(m.kind), m.pairGroup,
                     ob.cx, ob.cy, (ob.zMin + ob.zMax) * 0.5f, ob.zMin, ob.zMax, ob.yawDeg, ob.w, ob.d, ob.h,
                     static_cast<unsigned>(m.keyNum), static_cast<unsigned>(m.numKeys),
                     m.moveTime, m.stayOpenTime, m.triggerOnce ? 1 : 0);
        for (size_t k = 0; k < m.keyObbs.size(); ++k) {
            const auto& ko = m.keyObbs[k];
            std::fprintf(fp, "%s[%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f]",
                         (k > 0) ? "," : "", ko.cx, ko.cy, ko.zMin, ko.zMax, ko.yawDeg, ko.w, ko.d);
        }
        std::fprintf(fp, "]}%s\n", (i + 1 < movers.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // POIs (spawns, bombs, VIP goals)
    std::fprintf(fp, "  \"pois\": [\n");
    for (size_t i = 0; i < pois.size(); ++i) {
        const auto& p = pois[i];
        std::fprintf(fp, "    {\"kind\":\"%s\",\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,\"yaw\":%d,\"label\":\"%s\"}%s\n",
                     JsonEscape(p.kind).c_str(), p.x, p.y, p.z, p.yaw,
                     JsonEscape(p.label).c_str(),
                     (i + 1 < pois.size()) ? "," : "");
    }
    std::fprintf(fp, "  ],\n");

    // NavPoints (useful for floor clustering reference)
    std::fprintf(fp, "  \"nav_z\": [");
    for (size_t i = 0; i < navPoints.size(); ++i) {
        if (i > 0) std::fputc(',', fp);
        std::fprintf(fp, "%d", static_cast<int>(std::lround(navPoints[i].Z)));
    }
    std::fprintf(fp, "],\n");

    // Walkable cells: [gx, gy, z_int, wallMask, coverMask]
    std::fprintf(fp, "  \"cells\": [\n");
    for (size_t i = 0; i < cells.size(); ++i) {
        if ((i & 65535u) == 0u) {
            PumpWindowKeepAlive(titleScope.hwnd);
        }
        const auto& c = cells[i];
        std::fprintf(fp, "[%d,%d,%d,%u,%u]%s",
                     static_cast<int>(c.gx), static_cast<int>(c.gy), static_cast<int>(std::lround(c.z)),
                     static_cast<unsigned>(c.wallMask),
                     static_cast<unsigned>(c.coverMask),
                     (i + 1 < cells.size()) ? "," : "");
        if ((i & 31u) == 31u) std::fputc('\n', fp);
    }
    std::fprintf(fp, "\n  ],\n");

    // Exact ray-wall impact samples with surface normals: [x, y, z, nx, ny, kind]
    std::fprintf(fp, "  \"wall_hits\": [\n");
    for (size_t i = 0; i < wallHits.size(); ++i) {
        const auto& h = wallHits[i];
        std::fprintf(fp, "[%.1f,%.1f,%d,%.3f,%.3f,%u]%s",
                     h.x, h.y, static_cast<int>(std::lround(h.z)),
                     h.nx, h.ny, static_cast<unsigned>(h.kind),
                     (i + 1 < wallHits.size()) ? "," : "");
        if ((i & 15u) == 15u) std::fputc('\n', fp);
    }
    std::fprintf(fp, "\n  ]\n");
    std::fprintf(fp, "}\n");
    std::fclose(fp);

    sum.ok = true;
    sum.truncated = hitMaxCells;
    sum.outPath = outPath;
    sum.cellCount = cells.size();
    sum.maxCells = maxCells;
    sum.wallHitCount = wallHits.size();
    sum.doorCount = doors.size();
    sum.moverCount = movers.size();
    sum.elapsedMs = static_cast<uint32_t>(GetTickCount64() - t0);

    const uint64_t smHitsDelta = g_smCycleGuardsHit.load(std::memory_order_relaxed) - smHitsBefore;
    ScanLog("Scan complete map='%s': cells=%zu/%zu truncated=%d wallHits=%zu doors=%zu movers=%zu seeds=%zu smCycleGuards=%llu(cached=%zu) specialTiles=%zu(pawns=%zu,g=%d) elapsed=%ums -> %ls",
            sum.mapName.c_str(), sum.cellCount, sum.maxCells, sum.truncated ? 1 : 0,
            sum.wallHitCount, sum.doorCount, sum.moverCount, sum.seedCount,
            static_cast<unsigned long long>(smHitsDelta), g_cyclicNodeCache.size(),
            specialWalkIdx.specialTiles.size(), specialWalkIdx.pawnsOnlyTiles.size(),
            specialWalkIdx.globalSpecial ? 1 : 0,
            sum.elapsedMs, sum.outPath.c_str());
    FlushScanLog();
    return sum;
}

static bool LoadBatchMapList() {
    g_batchMaps.clear();
    const std::wstring listPath = ResolvePathRelativeToDll(g_cfg.batchMapList);
    FILE* fp = _wfopen(listPath.c_str(), L"rb");
    if (!fp) return false;
    char line[512] = {};
    while (std::fgets(line, sizeof(line), fp)) {
        std::string s(line);
        // Strip UTF-8 BOM if present
        if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF &&
            static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) {
            s.erase(0, 3);
        }
        size_t hashPos = s.find('#');
        if (hashPos != std::string::npos) s.resize(hashPos);
        size_t a = 0;
        while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
        size_t b = s.size();
        while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
        if (b > a) {
            std::string name = s.substr(a, b - a);
            // Strip optional .s4m extension
            if (name.size() > 4) {
                std::string tail = name.substr(name.size() - 4);
                for (char& c : tail) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
                if (tail == ".s4m") name.resize(name.size() - 4);
            }
            if (!name.empty()) g_batchMaps.push_back(name);
        }
    }
    std::fclose(fp);
    return !g_batchMaps.empty();
}

static void TravelToBatchMap(APlayerController* pc, size_t idx) {
    if (idx >= g_batchMaps.size()) {
        g_batchActive = false;
        g_batchWaitingTravel = false;
        SendHudChatText(pc, L"[c=66ff99][MapScan] Batch scan finished!");
        ScanLog("Batch scan completed (%zu maps).", g_batchMaps.size());
        FlushScanLog();
        return;
    }
    const std::string& target = g_batchMaps[idx];
    std::wstring cmd = L"open " + Utf8ToWide(target);
    g_batchPrevLevel = g_lastXLevel;
    g_batchWaitingTravel = true;
    g_batchTravelSentMs = GetTickCount64();
    ScanLog("Batch [%zu/%zu] traveling to '%s'...", idx + 1, g_batchMaps.size(), target.c_str());
    FlushScanLog();
    ExecConsoleCmd(pc, cmd.c_str());
}

// ============================================================================
// Hooked APlayerController::eventPlayerTick
// ============================================================================
static void __fastcall Hooked_PlayerTick(APlayerController* pc, void* /*edx*/, float deltaTime) {
    if (!IsValidPtr(pc)) {
        g_origPlayerTick(pc, deltaTime);
        return;
    }
    if (g_gameThreadId == 0) {
        g_gameThreadId = GetCurrentThreadId();
    }
    for (int i = 0; i < kSmGuardSlotCount; ++i) {
        g_smCheckDepth[i] = 0;
        g_smCheckVisits[i] = 0;
        g_smStackCheckObj[i] = nullptr;
    }

    if (!g_configLoaded) {
        g_configLoaded = true;
        g_cfg = LoadScanConfig(false);
        int activeSmGuards = 0;
        for (int i = 0; i < kSmGuardSlotCount; ++i) {
            if (g_patchSmCheckNodes[i].active) ++activeSmGuards;
        }
        ScanLog("Swat4MapScan (winmm.dll) active: Enabled=%d GridStep=%.1f MaxCells=%d ScanVK=0x%02X BatchVK=0x%02X ReloadVK=0x%02X AutoScan=%d HookMode=%s SingleLineCheck=%p SmCycleGuard=%d/%d(off=0x%X,maxD=%d,maxV=%d) MoverBBox=%d",
                g_cfg.enabled ? 1 : 0, g_cfg.gridStep, g_cfg.maxCells, g_cfg.scanVk, g_cfg.batchVk, g_cfg.reloadVk,
                g_cfg.autoScanOnLoad ? 1 : 0,
                g_patchPlayerTick.chained ? "chained-over-existing" : "direct-trampoline",
                reinterpret_cast<void*>(g_fnSingleLineCheck),
                activeSmGuards, kSmGuardSlotCount,
                g_smCollisionNodesOff >= 0 ? static_cast<unsigned>(g_smCollisionNodesOff) : 0u,
                kMaxSmDepth, kMaxSmVisits,
                (g_fnSmGetRenderBBox != nullptr) ? 1 : 0);
        FlushScanLog();
    }

    if (!g_off.valid) {
        EnsureOffsetsResolved(pc);
    }
    if (pc != g_localPC) {
        BindLocalPC(pc);
    }

    if (g_cfg.enabled && g_off.valid) {
        ULevel* curXLevel = static_cast<ULevel*>(ReadPtr(pc, g_off.actorXLevel));
        const uint64_t nowMs = GetTickCount64();

        // Detect map load / transition
        if (IsValidPtr(curXLevel) && curXLevel != g_lastXLevel) {
            g_lastXLevel = curXLevel;
            g_levelEnteredMs = nowMs;
            g_levelAutoScanned = false;
            if (g_batchActive && g_batchWaitingTravel && curXLevel != g_batchPrevLevel) {
                g_batchWaitingTravel = false;
            }
        }

        // Hotkey: F11 reload INI
        if (g_cfg.reloadVk > 0) {
            const bool down = ((GetAsyncKeyState(g_cfg.reloadVk) & 0x8000) != 0) && IsCurrentProcessForeground();
            if (down && !g_reloadKeyWasDown) {
                g_cfg = LoadScanConfig(true);
                wchar_t msg[192] = {};
                std::swprintf(msg, 192, L"[c=66ccff][MapScan] INI Reloaded (Step=%.0f UU, MaxCells=%d, Auto=%d)",
                              g_cfg.gridStep, g_cfg.maxCells, g_cfg.autoScanOnLoad ? 1 : 0);
                SendHudChatText(pc, msg);
            }
            g_reloadKeyWasDown = down;
        }

        // Hotkey: F9 scan current map immediately
        if (g_cfg.scanVk > 0) {
            const bool down = ((GetAsyncKeyState(g_cfg.scanVk) & 0x8000) != 0) && IsCurrentProcessForeground();
            if (down && !g_scanKeyWasDown) {
                ScanSummary s = RunCurrentMapScan(pc);
                wchar_t msg[220] = {};
                if (s.ok) {
                    std::wstring wmap = Utf8ToWide(s.mapName);
                    std::swprintf(msg, 220,
                                  s.truncated
                                      ? L"[c=ffcc44][MapScan] Saved %ls (%u cells TRUNCATED, %u doors, %u movers, %ums)"
                                      : L"[c=66ff99][MapScan] Saved %ls (%u cells, %u doors, %u movers, %ums)",
                                  wmap.c_str(),
                                  static_cast<unsigned>(s.cellCount),
                                  static_cast<unsigned>(s.doorCount),
                                  static_cast<unsigned>(s.moverCount),
                                  static_cast<unsigned>(s.elapsedMs));
                } else if (s.aborted) {
                    std::wstring wmap = Utf8ToWide(s.mapName);
                    std::swprintf(msg, 220, L"[c=ffaa55][MapScan] Aborted %ls by ESC (%u cells, %ums)",
                                  wmap.c_str(), static_cast<unsigned>(s.cellCount), static_cast<unsigned>(s.elapsedMs));
                } else {
                    std::wstring werr = Utf8ToWide(s.error);
                    std::swprintf(msg, 220, L"[c=ff6666][MapScan] Failed: %ls", werr.c_str());
                }
                SendHudChatText(pc, msg);
            }
            g_scanKeyWasDown = down;
        }

        // Hotkey: F10 toggle batch map scanner
        if (g_cfg.batchVk > 0) {
            const bool down = ((GetAsyncKeyState(g_cfg.batchVk) & 0x8000) != 0) && IsCurrentProcessForeground();
            if (down && !g_batchKeyWasDown) {
                if (g_batchActive) {
                    g_batchActive = false;
                    g_batchWaitingTravel = false;
                    SendHudChatText(pc, L"[c=ffaa55][MapScan] Batch scan stopped.");
                } else if (LoadBatchMapList()) {
                    g_batchActive = true;
                    g_batchIdx = 0;
                    wchar_t msg[160] = {};
                    std::swprintf(msg, 160, L"[c=66ccff][MapScan] Batch scan started (%u maps)...",
                                  static_cast<unsigned>(g_batchMaps.size()));
                    SendHudChatText(pc, msg);
                    TravelToBatchMap(pc, 0);
                } else {
                    SendHudChatText(pc, L"[c=ff6666][MapScan] batch_maps.txt not found or empty.");
                }
            }
            g_batchKeyWasDown = down;
        }

        // Auto-scan after map settles (either BatchMode or AutoScanOnLoad)
        const uint64_t delayMs = static_cast<uint64_t>(g_cfg.autoScanDelaySec * 1000.0f);
        if (g_batchActive) {
            if (g_batchWaitingTravel) {
                // Travel timeout safety (15s) -> skip missing map
                if ((nowMs - g_batchTravelSentMs) >= 15000) {
                    ScanLog("Batch map #%zu travel timeout, skipping.", g_batchIdx + 1);
                    FlushScanLog();
                    ++g_batchIdx;
                    TravelToBatchMap(pc, g_batchIdx);
                }
            } else if (!g_levelAutoScanned && (nowMs - g_levelEnteredMs) >= delayMs) {
                g_levelAutoScanned = true;
                ScanSummary bs = RunCurrentMapScan(pc);
                if (bs.aborted) {
                    g_batchActive = false;
                    g_batchWaitingTravel = false;
                    SendHudChatText(pc, L"[c=ffaa55][MapScan] Batch scan aborted by ESC.");
                } else {
                    ++g_batchIdx;
                    TravelToBatchMap(pc, g_batchIdx);
                }
            }
        } else if (g_cfg.autoScanOnLoad && !g_levelAutoScanned &&
                   IsValidPtr(curXLevel) && (nowMs - g_levelEnteredMs) >= delayMs) {
            AActor* levelInfo = (g_off.actorLevel >= 0) ? static_cast<AActor*>(ReadPtr(pc, g_off.actorLevel)) : nullptr;
            const std::string curName = ResolveMapPackageName(curXLevel, levelInfo);
            g_levelAutoScanned = true;
            if (!IsEntryOrMenuMap(curName)) {
                ScanSummary s = RunCurrentMapScan(pc);
                if (s.ok) {
                    wchar_t msg[220] = {};
                    std::wstring wmap = Utf8ToWide(s.mapName);
                    std::swprintf(msg, 220,
                                  s.truncated
                                      ? L"[c=ffcc44][MapScan] Auto-saved %ls (%u cells TRUNCATED, %u doors, %u movers, %ums)"
                                      : L"[c=66ff99][MapScan] Auto-saved %ls (%u cells, %u doors, %u movers, %ums)",
                                  wmap.c_str(),
                                  static_cast<unsigned>(s.cellCount),
                                  static_cast<unsigned>(s.doorCount),
                                  static_cast<unsigned>(s.moverCount),
                                  static_cast<unsigned>(s.elapsedMs));
                    SendHudChatText(pc, msg);
                }
            }
        }
    }

    g_origPlayerTick(pc, deltaTime);
}

static bool HasLocalDDrawProxy() {
    static int cached = -1;
    if (cached < 0) {
        std::wstring p = GetDllDirectory() + L"\\ddraw.dll";
        DWORD attr = GetFileAttributesW(p.c_str());
        cached = (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0) ? 1 : 0;
    }
    return cached == 1;
}

// ============================================================================
// Public Hook Lifecycle (coexistence-safe with ddraw.dll & dinput8.dll)
// ============================================================================
bool TryInstallScannerHooksDeferred(uint64_t d3dLoadedMs) {
    if (g_hooksInstalled.load(std::memory_order_acquire)) return true;
    WinLockGuard lk(g_hookLock);
    if (g_hooksInstalled.load(std::memory_order_acquire)) return true;

    HMODULE hCore = GetModuleHandleW(L"Core.dll");
    HMODULE hEngine = GetModuleHandleW(L"Engine.dll");
    if (!hCore || !hEngine) return false;

    void* procPT = reinterpret_cast<void*>(GetProcAddress(hEngine, "?eventPlayerTick@APlayerController@@QAEXM@Z"));
    if (!procPT) return false;

    uint8_t* realPT = ResolveLocalJumpThunk(hEngine, procPT);
    if (!realPT) return false;

    // If local ddraw.dll (e.g. Swat4Smooth) sits in the same folder, yield briefly until it finishes
    // installing its prologue-checked detour (so realPT[0] becomes 0xE9), then chain cleanly on top!
    if (HasLocalDDrawProxy() && realPT[0] != 0xE9) {
        if ((GetTickCount64() - d3dLoadedMs) < 1500) {
            return false;
        }
    }

    g_fnProcessEvent = reinterpret_cast<FnProcessEvent>(GetProcAddress(hCore, "?ProcessEvent@UObject@@UAEXPAVUFunction@@PAX1@Z"));
    g_fnGetName = reinterpret_cast<FnGetName>(GetProcAddress(hCore, "?GetName@UObject@@QBEPBGXZ"));
    g_fnGetOuter = reinterpret_cast<FnGetOuter>(GetProcAddress(hCore, "?GetOuter@UObject@@QBEPAV1@XZ"));
    g_fnGetClass = reinterpret_cast<FnGetClass>(GetProcAddress(hCore, "?GetClass@UObject@@QBEPAVUClass@@XZ"));
    g_fnIsA = reinterpret_cast<FnIsA>(GetProcAddress(hCore, "?IsA@UObject@@QBEHPAVUClass@@@Z"));
    g_fnFindFunction = reinterpret_cast<FnFindFunction>(GetProcAddress(hCore, "?FindFunction@UObject@@QAEPAVUFunction@@VFName@@H@Z"));
    g_fnFNameCtor = reinterpret_cast<FnFNameCtor>(GetProcAddress(hCore, "??0FName@@QAE@PBGW4EFindName@@@Z"));
    g_fnFStringCtorW = reinterpret_cast<FnFStringCtorW>(GetProcAddress(hCore, "??0FString@@QAE@PBG@Z"));
    g_fnFStringDtor = reinterpret_cast<FnFStringDtor>(GetProcAddress(hCore, "??1FString@@QAE@XZ"));
    g_fnUPropertyStaticClass = reinterpret_cast<FnStaticClass>(GetProcAddress(hCore, "?StaticClass@UProperty@@SAPAVUClass@@XZ"));
    g_fnUBoolPropertyStaticClass = reinterpret_cast<FnStaticClass>(GetProcAddress(hCore, "?StaticClass@UBoolProperty@@SAPAVUClass@@XZ"));
    g_fnFNameSafeString = reinterpret_cast<FnFNameSafeString>(GetProcAddress(hCore, "?SafeString@FName@@SAPBGW4EName@@@Z"));
    g_fnFNameGetMaxNames = reinterpret_cast<FnFNameGetMaxNames>(GetProcAddress(hCore, "?GetMaxNames@FName@@SAHXZ"));
    g_fnMoverStaticClass = reinterpret_cast<FnStaticClass>(GetProcAddress(hEngine, "?StaticClass@AMover@@SAPAVUClass@@XZ"));
    g_fnSmGetRenderBBox = reinterpret_cast<FnPrimitiveGetRenderBBox>(
        GetProcAddress(hEngine, "?GetRenderBoundingBox@UStaticMesh@@UAE?AVFBox@@PBVAActor@@@Z"));
    g_fnModelGetRenderBBox = reinterpret_cast<FnPrimitiveGetRenderBBox>(
        GetProcAddress(hEngine, "?GetRenderBoundingBox@UModel@@UAE?AVFBox@@PBVAActor@@@Z"));
    g_fnSmGetCollisionBBox = reinterpret_cast<FnPrimitiveGetRenderBBox>(
        GetProcAddress(hEngine, "?GetCollisionBoundingBox@UStaticMesh@@UBE?AVFBox@@PBVAActor@@@Z"));
    g_fnModelGetCollisionBBox = reinterpret_cast<FnPrimitiveGetRenderBBox>(
        GetProcAddress(hEngine, "?GetCollisionBoundingBox@UModel@@UBE?AVFBox@@PBVAActor@@@Z"));
    g_fnSingleLineCheck = reinterpret_cast<FnSingleLineCheck>(
        GetProcAddress(hEngine, "?SingleLineCheck@ULevel@@UAEHAAUFCheckResult@@PAVAActor@@ABVFVector@@2KV4@@Z"));

    if (!g_fnGetName || !g_fnGetClass || !g_fnIsA || !g_fnFindFunction ||
        !g_fnFNameCtor || !g_fnUPropertyStaticClass || !g_fnSingleLineCheck) {
        return false;
    }

    if (realPT[0] == 0xE9) {
        void* prevTarget = nullptr;
        if (!InstallChainedJmpDetour(g_patchPlayerTick, realPT, reinterpret_cast<void*>(&Hooked_PlayerTick), prevTarget)) {
            return false;
        }
        g_origPlayerTick = reinterpret_cast<FnPlayerTick>(prevTarget);
    } else {
        size_t ptLen = 0;
        if (realPT[0] == 0x51 && realPT[1] == 0x56 && realPT[2] == 0x57 &&
            realPT[3] == 0x51 && realPT[4] == 0x8B && realPT[5] == 0xF1) {
            ptLen = 6;
        } else if (realPT[0] == 0x55 && realPT[1] == 0x8B && realPT[2] == 0xEC && realPT[3] == 0x6A) {
            ptLen = 5;
        }
        if (ptLen == 0) return false;
        if (!InstallDetour(g_patchPlayerTick, realPT, ptLen, reinterpret_cast<void*>(&Hooked_PlayerTick))) {
            return false;
        }
        g_origPlayerTick = reinterpret_cast<FnPlayerTick>(g_patchPlayerTick.trampoline);
    }

    InstallStaticMeshCycleGuard(hEngine);

    g_hooksInstalled.store(true, std::memory_order_release);
    return true;
}

void UninstallScannerHooks() {
    WinLockGuard lk(g_hookLock);
    if (!g_hooksInstalled.exchange(false)) return;
    CloseScanLog();
    for (int i = 0; i < kSmGuardSlotCount; ++i) {
        RemoveDetour(g_patchSmCheckNodes[i]);
        g_origSmCheckNodes[i] = nullptr;
    }
    RemoveDetour(g_patchPlayerTick);
    g_origPlayerTick = nullptr;
    g_localPC = nullptr;
    g_lastXLevel = nullptr;
}

bool AreScannerHooksActive() {
    return g_hooksInstalled.load(std::memory_order_acquire);
}

} // namespace swat4mapscan
