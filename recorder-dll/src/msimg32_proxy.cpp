#define WIN32_LEAN_AND_MEAN
#include "config.h"
#include "recorder_hook.h"
#include "win_lock.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string>

namespace swat4rec {
HMODULE g_selfModule = nullptr;
}

using namespace swat4rec;

extern "C" {
void* g_fn_vSetDdrawflag = nullptr;
void* g_fn_AlphaBlend = nullptr;
void* g_fn_DllInitialize = nullptr;
void* g_fn_GradientFill = nullptr;
void* g_fn_TransparentBlt = nullptr;

void __cdecl EnsureRealMsimg32Loaded();
}

namespace {

std::atomic<HMODULE> g_realMsimg32{nullptr};
WinLock g_msimgLock;
HANDLE g_bootThread = nullptr;
std::atomic<bool> g_shuttingDown{false};

inline wchar_t AsciiLowerW(wchar_t c) noexcept {
    return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c + (L'a' - L'A')) : c;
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

bool DetectEligibleProcess() noexcept {
    wchar_t exePath[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return true;
    std::wstring s(exePath, n);
    size_t slash = s.find_last_of(L"\\/");
    std::wstring base = (slash != std::wstring::npos) ? s.substr(slash + 1) : s;
    if (ContainsI(base, L"ucc.exe") ||
        ContainsI(base, L"swated.exe") ||
        ContainsI(base, L"shaderpackager") ||
        ContainsI(base, L"createlocalization")) {
        return false;
    }
    return true;
}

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

DWORD WINAPI BootstrapThreadProc(LPVOID) {
    // Runs strictly outside the OS loader lock after process DLL initialization finishes.
    Sleep(120);
    if (g_shuttingDown.load(std::memory_order_acquire)) return 0;

    EnsureRealMsimg32Loaded();
    InitRecorderConfig();
    if (!g_cfg.enabled) {
        // Dormant passthrough mode for disabled server instances: zero engine hooks!
        return 0;
    }

    for (int attempt = 0; attempt < 1200; ++attempt) {
        if (g_shuttingDown.load(std::memory_order_acquire)) return 0;
        if (GetModuleHandleW(L"Core.dll") != nullptr &&
            GetModuleHandleW(L"Engine.dll") != nullptr) {
            if (TryInstallRecorderHooks()) {
                return 0;
            }
        }
        Sleep(50);
    }
    return 0;
}

} // namespace

extern "C" void __cdecl EnsureRealMsimg32Loaded() {
    if (g_realMsimg32.load(std::memory_order_acquire)) return;
    WinLockGuard lk(g_msimgLock);
    if (g_realMsimg32.load(std::memory_order_relaxed)) return;

    wchar_t sysDir[MAX_PATH] = {};
    GetSystemDirectoryW(sysDir, MAX_PATH);
    std::wstring sysPath = std::wstring(sysDir) + L"\\msimg32.dll";
    HMODULE mod = LoadLibraryW(sysPath.c_str());
    if (!mod) return;

    g_fn_vSetDdrawflag = ResolveRealModuleExport(mod, "vSetDdrawflag");
    g_fn_AlphaBlend = ResolveRealModuleExport(mod, "AlphaBlend");
    g_fn_DllInitialize = ResolveRealModuleExport(mod, "DllInitialize");
    g_fn_GradientFill = ResolveRealModuleExport(mod, "GradientFill");
    g_fn_TransparentBlt = ResolveRealModuleExport(mod, "TransparentBlt");
    g_realMsimg32.store(mod, std::memory_order_release);
}

#define DEFINE_MSIMG_STUB(sym, retBytes) \
    __asm__( \
        ".section .text\n" \
        ".globl _Proxy_" #sym "\n" \
        "_Proxy_" #sym ":\n" \
        "    cmp dword ptr [_g_fn_" #sym "], 0\n" \
        "    jne 1f\n" \
        "    pushad\n" \
        "    pushfd\n" \
        "    call _EnsureRealMsimg32Loaded\n" \
        "    popfd\n" \
        "    popad\n" \
        "    cmp dword ptr [_g_fn_" #sym "], 0\n" \
        "    je 2f\n" \
        "1:\n" \
        "    jmp dword ptr [_g_fn_" #sym "]\n" \
        "2:\n" \
        "    xor eax, eax\n" \
        "    ret " #retBytes "\n" \
    );

DEFINE_MSIMG_STUB(vSetDdrawflag, 0)
DEFINE_MSIMG_STUB(AlphaBlend, 44)
DEFINE_MSIMG_STUB(DllInitialize, 12)
DEFINE_MSIMG_STUB(GradientFill, 24)
DEFINE_MSIMG_STUB(TransparentBlt, 44)

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        g_selfModule = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);
        if (DetectEligibleProcess()) {
            g_bootThread = CreateThread(nullptr, 0, &BootstrapThreadProc, nullptr, 0, nullptr);
        }
    } else if (fdwReason == DLL_PROCESS_DETACH) {
        g_shuttingDown.store(true, std::memory_order_release);
        if (lpReserved == nullptr) {
            // Never WaitForSingleObject on worker threads inside DllMain (OS Loader-Lock deadlock!).
            if (g_bootThread) {
                CloseHandle(g_bootThread);
                g_bootThread = nullptr;
            }
            ShutdownRecorderHooks();
            HMODULE mod = g_realMsimg32.exchange(nullptr, std::memory_order_acq_rel);
            if (mod) {
                FreeLibrary(mod);
            }
        } else {
            FlushActiveRoundOnExit();
        }
    }
    return TRUE;
}
