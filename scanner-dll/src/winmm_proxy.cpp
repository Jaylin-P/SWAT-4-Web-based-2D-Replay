#define WIN32_LEAN_AND_MEAN
#include "config.h"
#include "scanner_hook.h"
#include "win_lock.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string>

namespace swat4mapscan {
HMODULE g_selfModule = nullptr;
}

using namespace swat4mapscan;

// ============================================================================
// Real system winmm.dll export function pointers (extern "C" for asm stubs)
// ============================================================================
extern "C" {
void* g_fn_timeGetTime = nullptr;

#define WINMM_EXPORT_ORD(ord) void* g_fn_Ord_##ord = nullptr;
#define WINMM_EXPORT_NAMED(name) void* g_fn_##name = nullptr;
#include "winmm_exports.inc"
#undef WINMM_EXPORT_ORD
#undef WINMM_EXPORT_NAMED

void __cdecl EnsureRealWinmmLoaded();
}

namespace {

std::atomic<HMODULE> g_realWinmm{nullptr};
WinLock g_winmmLock;
bool g_isClientProcess = true;
DWORD g_mainThreadId = 0;
PVOID g_ldrCookie = nullptr;
std::atomic<bool> g_hooksReadyFast{false};
std::atomic<uint64_t> g_d3dLoadedMs{0};

struct MyUnicodeString {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR Buffer;
};
struct MyLdrDllLoadedData {
    ULONG Flags;
    const MyUnicodeString* FullDllName;
    const MyUnicodeString* BaseDllName;
    PVOID DllBase;
    ULONG SizeOfImage;
};
union MyLdrDllNotificationData {
    MyLdrDllLoadedData Loaded;
    MyLdrDllLoadedData Unloaded;
};
using FnLdrDllNotification = VOID (CALLBACK*)(ULONG Reason, const MyLdrDllNotificationData* Data, PVOID Context);
using FnLdrRegisterDllNotification = LONG (NTAPI*)(ULONG Flags, FnLdrDllNotification Callback, PVOID Context, PVOID* Cookie);
using FnLdrUnregisterDllNotification = LONG (NTAPI*)(PVOID Cookie);

inline wchar_t AsciiLowerW(wchar_t c) noexcept {
    return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c + (L'a' - L'A')) : c;
}

bool UnicodeStringEqualsI(const MyUnicodeString* us, const wchar_t* lit) noexcept {
    if (!us || !us->Buffer || !lit) return false;
    const size_t n = us->Length / sizeof(wchar_t);
    size_t i = 0;
    for (; i < n && lit[i] != L'\0'; ++i) {
        if (AsciiLowerW(us->Buffer[i]) != AsciiLowerW(lit[i])) return false;
    }
    return (i == n && lit[i] == L'\0');
}

bool ContainsI(const std::wstring& hay, const wchar_t* needle) noexcept {
    if (!needle || !needle[0]) return false;
    const size_t nlen = std::wcslen(needle);
    if (hay.size() < nlen) return false;
    for (size_t i = 0; i + nlen <= hay.size(); ++i) {
        bool ok = true;
        for (size_t j = 0; j < nlen; ++j) {
            if (AsciiLowerW(hay[i + j]) != AsciiLowerW(needle[j])) {
                ok = false;
                break;
            }
        }
        if (ok) return true;
    }
    return false;
}

bool DetectClientProcess() noexcept {
    wchar_t exePath[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return true;
    std::wstring s(exePath, n);
    size_t slash = s.find_last_of(L"\\/");
    std::wstring base = (slash != std::wstring::npos) ? s.substr(slash + 1) : s;
    // Stay 100% dormant in dedicated server & SDK tools even if winmm.dll is in System dir
    if (ContainsI(base, L"dedicatedserver") ||
        ContainsI(base, L"ucc.exe") ||
        ContainsI(base, L"swated.exe") ||
        ContainsI(base, L"shaderpackager") ||
        ContainsI(base, L"createlocalization")) {
        return false;
    }
    return true;
}

// Resolve export directly from PE Export Address Table so Windows apphelp.dll shims
// cannot redirect GetProcAddress back into our proxy DLL.
void* ResolveRealModuleExport(HMODULE mod, const char* funcName) {
    if (!mod || !funcName) return nullptr;
    const auto* base = reinterpret_cast<const uint8_t*>(mod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return reinterpret_cast<void*>(GetProcAddress(mod, funcName));
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXPORT) {
        return reinterpret_cast<void*>(GetProcAddress(mod, funcName));
    }
    const IMAGE_DATA_DIRECTORY& expData = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (expData.VirtualAddress == 0 || expData.Size == 0) {
        return reinterpret_cast<void*>(GetProcAddress(mod, funcName));
    }
    const auto* expDir = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + expData.VirtualAddress);
    const auto* nameRvas = reinterpret_cast<const DWORD*>(base + expDir->AddressOfNames);
    const auto* ordinals = reinterpret_cast<const WORD*>(base + expDir->AddressOfNameOrdinals);
    const auto* funcRvas = reinterpret_cast<const DWORD*>(base + expDir->AddressOfFunctions);

    for (DWORD i = 0; i < expDir->NumberOfNames; ++i) {
        const char* curName = reinterpret_cast<const char*>(base + nameRvas[i]);
        if (std::strcmp(curName, funcName) == 0) {
            const WORD ordIdx = ordinals[i];
            if (ordIdx >= expDir->NumberOfFunctions) break;
            const DWORD rva = funcRvas[ordIdx];
            if (rva >= expData.VirtualAddress && rva < expData.VirtualAddress + expData.Size) {
                return reinterpret_cast<void*>(GetProcAddress(mod, funcName));
            }
            return const_cast<uint8_t*>(base + rva);
        }
    }
    return reinterpret_cast<void*>(GetProcAddress(mod, funcName));
}

void* ResolveRealModuleExportByOrdinal(HMODULE mod, uint16_t ordinal) {
    if (!mod) return nullptr;
    const auto* base = reinterpret_cast<const uint8_t*>(mod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return reinterpret_cast<void*>(GetProcAddress(mod, MAKEINTRESOURCEA(ordinal)));
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXPORT) {
        return reinterpret_cast<void*>(GetProcAddress(mod, MAKEINTRESOURCEA(ordinal)));
    }
    const IMAGE_DATA_DIRECTORY& expData = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (expData.VirtualAddress == 0 || expData.Size == 0) {
        return reinterpret_cast<void*>(GetProcAddress(mod, MAKEINTRESOURCEA(ordinal)));
    }
    const auto* expDir = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + expData.VirtualAddress);
    if (ordinal < expDir->Base) return nullptr;
    const DWORD idx = static_cast<DWORD>(ordinal - expDir->Base);
    if (idx >= expDir->NumberOfFunctions) return nullptr;
    const auto* funcRvas = reinterpret_cast<const DWORD*>(base + expDir->AddressOfFunctions);
    const DWORD rva = funcRvas[idx];
    if (rva == 0) return nullptr;
    if (rva >= expData.VirtualAddress && rva < expData.VirtualAddress + expData.Size) {
        return reinterpret_cast<void*>(GetProcAddress(mod, MAKEINTRESOURCEA(ordinal)));
    }
    return const_cast<uint8_t*>(base + rva);
}

VOID CALLBACK OnLdrDllNotification(ULONG Reason, const MyLdrDllNotificationData* Data, PVOID /*Context*/) {
    if (!g_isClientProcess || Reason != 1 || !Data || !Data->Loaded.BaseDllName) {
        return;
    }
    // Only mark when D3DDrv.dll has loaded — do NOT race ahead of ddraw.dll (Swat4Smooth)
    // which installs on WinDrv.dll / D3DDrv.dll notification with strict prologue checks.
    if (UnicodeStringEqualsI(Data->Loaded.BaseDllName, L"D3DDrv.dll")) {
        uint64_t expected = 0;
        g_d3dLoadedMs.compare_exchange_strong(expected, GetTickCount64(), std::memory_order_acq_rel);
    }
}

void RegisterDllLoadWatcher() {
    HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
    if (!hNtdll) return;
    auto fnReg = reinterpret_cast<FnLdrRegisterDllNotification>(
        GetProcAddress(hNtdll, "LdrRegisterDllNotification"));
    if (fnReg) {
        fnReg(0, &OnLdrDllNotification, nullptr, &g_ldrCookie);
    }
}

void UnregisterDllLoadWatcher() {
    if (!g_ldrCookie) return;
    HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
    if (hNtdll) {
        auto fnUnreg = reinterpret_cast<FnLdrUnregisterDllNotification>(
            GetProcAddress(hNtdll, "LdrUnregisterDllNotification"));
        if (fnUnreg) {
            fnUnreg(g_ldrCookie);
        }
    }
    g_ldrCookie = nullptr;
}

} // namespace

extern "C" void __cdecl EnsureRealWinmmLoaded() {
    if (g_realWinmm.load(std::memory_order_acquire)) return;
    WinLockGuard lk(g_winmmLock);
    if (g_realWinmm.load(std::memory_order_relaxed)) return;

    wchar_t sysDir[MAX_PATH] = {};
    GetSystemDirectoryW(sysDir, MAX_PATH);
    std::wstring sysPath = std::wstring(sysDir) + L"\\winmm.dll";
    HMODULE mod = LoadLibraryW(sysPath.c_str());
    if (!mod) return;

    g_fn_timeGetTime = ResolveRealModuleExport(mod, "timeGetTime");

#define WINMM_EXPORT_ORD(ord) \
    g_fn_Ord_##ord = ResolveRealModuleExportByOrdinal(mod, static_cast<uint16_t>(ord));
#define WINMM_EXPORT_NAMED(name) \
    g_fn_##name = ResolveRealModuleExport(mod, #name);
#include "winmm_exports.inc"
#undef WINMM_EXPORT_ORD
#undef WINMM_EXPORT_NAMED
    g_realWinmm.store(mod, std::memory_order_release);
}

using FnTimeGetTime = DWORD (WINAPI*)();

extern "C" DWORD WINAPI Proxy_timeGetTime() {
    if (!g_hooksReadyFast.load(std::memory_order_acquire)) {
        EnsureRealWinmmLoaded();
        if (g_isClientProcess && GetCurrentThreadId() == g_mainThreadId) {
            uint64_t d3dMs = g_d3dLoadedMs.load(std::memory_order_acquire);
            if (d3dMs == 0 && GetModuleHandleW(L"D3DDrv.dll") != nullptr) {
                d3dMs = GetTickCount64();
                g_d3dLoadedMs.store(d3dMs, std::memory_order_release);
            }
            if (d3dMs != 0) {
                if (TryInstallScannerHooksDeferred(d3dMs)) {
                    g_hooksReadyFast.store(true, std::memory_order_release);
                }
            }
        }
    }
    auto fn = reinterpret_cast<FnTimeGetTime>(g_fn_timeGetTime);
    return fn ? fn() : GetTickCount();
}

// Pure x86 register-and-stack-preserving forwarding trampolines for all other winmm.dll exports.
#define DEFINE_WINMM_STUB(sym) \
    __asm__( \
        ".section .text\n" \
        ".globl _Proxy_" #sym "\n" \
        "_Proxy_" #sym ":\n" \
        "    cmp dword ptr [_g_fn_" #sym "], 0\n" \
        "    jne 1f\n" \
        "    pushad\n" \
        "    pushfd\n" \
        "    call _EnsureRealWinmmLoaded\n" \
        "    popfd\n" \
        "    popad\n" \
        "    cmp dword ptr [_g_fn_" #sym "], 0\n" \
        "    je 2f\n" \
        "1:\n" \
        "    jmp dword ptr [_g_fn_" #sym "]\n" \
        "2:\n" \
        "    xor eax, eax\n" \
        "    ret\n" \
    );

#define WINMM_EXPORT_ORD(ord) DEFINE_WINMM_STUB(Ord_##ord)
#define WINMM_EXPORT_NAMED(name) DEFINE_WINMM_STUB(name)
#include "winmm_exports.inc"
#undef WINMM_EXPORT_ORD
#undef WINMM_EXPORT_NAMED

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        g_selfModule = hinstDLL;
        g_mainThreadId = GetCurrentThreadId();
        DisableThreadLibraryCalls(hinstDLL);
        g_isClientProcess = DetectClientProcess();
        if (g_isClientProcess) {
            RegisterDllLoadWatcher();
        }
    } else if (fdwReason == DLL_PROCESS_DETACH) {
        UnregisterDllLoadWatcher();
        if (lpReserved == nullptr) {
            UninstallScannerHooks();
            if (g_realWinmm) {
                FreeLibrary(g_realWinmm);
                g_realWinmm = nullptr;
            }
        } else {
            FlushScanLog();
        }
    }
    return TRUE;
}
