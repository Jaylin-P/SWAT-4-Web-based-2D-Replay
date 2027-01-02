#include "config.h"
#include "win_lock.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace swat4mapscan {

namespace {

WinLock g_logLock;
FILE* g_logFile = nullptr;
bool g_logEnabled = false;
bool g_logInitialized = false;
ScanConfig g_cachedCfg;
bool g_cfgLoaded = false;

std::wstring TrimW(const std::wstring& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n')) {
        ++a;
    }
    size_t b = s.size();
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n')) {
        --b;
    }
    return s.substr(a, b - a);
}

int ParseVkName(const std::wstring& raw, int fallback) {
    std::wstring s = TrimW(raw);
    if (s.empty()) return fallback;
    if (_wcsicmp(s.c_str(), L"NONE") == 0 || _wcsicmp(s.c_str(), L"0") == 0) return 0;
    if ((s[0] == L'F' || s[0] == L'f') && s.size() >= 2 && s.size() <= 3) {
        int n = static_cast<int>(wcstol(s.c_str() + 1, nullptr, 10));
        if (n >= 1 && n <= 24) return VK_F1 + (n - 1);
    }
    if (s.size() > 2 && s[0] == L'0' && (s[1] == L'x' || s[1] == L'X')) {
        int v = static_cast<int>(wcstol(s.c_str() + 2, nullptr, 16));
        return (v > 0 && v < 256) ? v : fallback;
    }
    int v = static_cast<int>(wcstol(s.c_str(), nullptr, 10));
    return (v > 0 && v < 256) ? v : fallback;
}

bool ReadIniBool(const wchar_t* iniPath, const wchar_t* sec, const wchar_t* key, bool defVal) {
    wchar_t buf[64] = {};
    DWORD n = GetPrivateProfileStringW(sec, key, defVal ? L"1" : L"0", buf, 64, iniPath);
    if (n == 0) return defVal;
    std::wstring v = TrimW(buf);
    if (_wcsicmp(v.c_str(), L"1") == 0 || _wcsicmp(v.c_str(), L"true") == 0 || _wcsicmp(v.c_str(), L"yes") == 0) {
        return true;
    }
    if (_wcsicmp(v.c_str(), L"0") == 0 || _wcsicmp(v.c_str(), L"false") == 0 || _wcsicmp(v.c_str(), L"no") == 0) {
        return false;
    }
    return defVal;
}

float ReadIniFloat(const wchar_t* iniPath, const wchar_t* sec, const wchar_t* key, float defVal, float minVal, float maxVal) {
    wchar_t defBuf[64] = {};
    std::swprintf(defBuf, 64, L"%.3f", defVal);
    wchar_t buf[64] = {};
    GetPrivateProfileStringW(sec, key, defBuf, buf, 64, iniPath);
    wchar_t* endPtr = nullptr;
    float v = std::wcstof(buf, &endPtr);
    if (endPtr == buf) return defVal;
    if (v < minVal) v = minVal;
    if (v > maxVal) v = maxVal;
    return v;
}

int ReadIniInt(const wchar_t* iniPath, const wchar_t* sec, const wchar_t* key, int defVal, int minVal, int maxVal) {
    int v = static_cast<int>(GetPrivateProfileIntW(sec, key, defVal, iniPath));
    if (v < minVal) v = minVal;
    if (v > maxVal) v = maxVal;
    return v;
}

std::wstring ReadIniString(const wchar_t* iniPath, const wchar_t* sec, const wchar_t* key, const wchar_t* defVal) {
    wchar_t buf[512] = {};
    GetPrivateProfileStringW(sec, key, defVal, buf, 512, iniPath);
    std::wstring s = TrimW(buf);
    return s.empty() ? std::wstring(defVal) : s;
}

void OpenLogLocked() {
    if (g_logInitialized || !g_logEnabled) return;
    g_logInitialized = true;
    std::wstring path = GetDllDirectory() + L"\\Swat4MapScan.log";
    g_logFile = _wfopen(path.c_str(), L"a");
}

} // namespace

std::wstring GetDllDirectory() {
    wchar_t path[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(g_selfModule, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        return L".";
    }
    std::wstring full(path, n);
    size_t pos = full.find_last_of(L"\\/");
    return (pos != std::wstring::npos) ? full.substr(0, pos) : L".";
}

std::wstring ResolvePathRelativeToDll(const std::wstring& path) {
    if (path.empty()) return GetDllDirectory();
    if (path.size() >= 2 && (path[1] == L':' || (path[0] == L'\\' && path[1] == L'\\'))) {
        return path;
    }
    return GetDllDirectory() + L"\\" + path;
}

ScanConfig LoadScanConfig(bool forceReload) {
    if (g_cfgLoaded && !forceReload) {
        return g_cachedCfg;
    }

    ScanConfig cfg{};
    std::wstring iniPath = GetDllDirectory() + L"\\Swat4MapScan.ini";
    const wchar_t* sec = L"Swat4MapScan";

    cfg.enabled = ReadIniBool(iniPath.c_str(), sec, L"Enabled", true);
    cfg.scanVk = ParseVkName(ReadIniString(iniPath.c_str(), sec, L"ScanHotkey", L"F7"), VK_F7);
    cfg.batchVk = ParseVkName(ReadIniString(iniPath.c_str(), sec, L"BatchHotkey", L"F8"), VK_F8);
    cfg.reloadVk = ParseVkName(ReadIniString(iniPath.c_str(), sec, L"ReloadHotkey", L"F11"), VK_F11);
    cfg.autoScanOnLoad = ReadIniBool(iniPath.c_str(), sec, L"AutoScanOnLoad", false);
    cfg.autoScanDelaySec = ReadIniFloat(iniPath.c_str(), sec, L"AutoScanDelaySec", 1.8f, 0.3f, 20.0f);

    cfg.gridStep = ReadIniFloat(iniPath.c_str(), sec, L"GridStep", 12.0f, 4.0f, 48.0f);
    cfg.maxStepUp = ReadIniFloat(iniPath.c_str(), sec, L"MaxStepUp", 28.0f, 12.0f, 80.0f);
    cfg.maxDropDown = ReadIniFloat(iniPath.c_str(), sec, L"MaxDropDown", 44.0f, 16.0f, 120.0f);
    cfg.lowRayHeight = ReadIniFloat(iniPath.c_str(), sec, L"LowRayHeight", 26.0f, 8.0f, 60.0f);
    cfg.crouchEyeHeight = ReadIniFloat(iniPath.c_str(), sec, L"CrouchEyeHeight", 80.0f, 48.0f, 120.0f);
    cfg.standEyeHeight = ReadIniFloat(iniPath.c_str(), sec, L"StandEyeHeight", 112.0f, 72.0f, 150.0f);
    cfg.headroomHeight = ReadIniFloat(iniPath.c_str(), sec, L"HeadroomHeight", 84.0f, 64.0f, 136.0f);
    cfg.wallLookAhead = ReadIniFloat(iniPath.c_str(), sec, L"WallLookAhead", 200.0f, 24.0f, 400.0f);
    cfg.floorLayerBin = ReadIniFloat(iniPath.c_str(), sec, L"FloorLayerBin", 72.0f, 36.0f, 180.0f);
    cfg.boundPadding = ReadIniFloat(iniPath.c_str(), sec, L"BoundPadding", 256.0f, 96.0f, 4096.0f);
    cfg.maxCells = ReadIniInt(iniPath.c_str(), sec, L"MaxCells", 10000000, 10000, 10000000);

    cfg.showHudHint = ReadIniBool(iniPath.c_str(), sec, L"ShowHudHint", true);
    cfg.debugLog = ReadIniBool(iniPath.c_str(), sec, L"DebugLog", true);
    cfg.outputDir = ReadIniString(iniPath.c_str(), sec, L"OutputDir", L"MapScans");
    cfg.batchMapList = ReadIniString(iniPath.c_str(), sec, L"BatchMapList", L"batch_maps.txt");

    g_cachedCfg = cfg;
    g_cfgLoaded = true;

    WinLockGuard lk(g_logLock);
    g_logEnabled = cfg.debugLog;
    if (g_logEnabled && !g_logInitialized) {
        OpenLogLocked();
    }
    return cfg;
}

void ScanLog(const char* fmt, ...) {
    if (!fmt) return;
    WinLockGuard lk(g_logLock);
    if (!g_logEnabled) return;
    if (!g_logInitialized) {
        OpenLogLocked();
    }
    if (!g_logFile) return;

    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::fprintf(g_logFile, "[%02u:%02u:%02u.%03u] ",
                 static_cast<unsigned>(st.wHour),
                 static_cast<unsigned>(st.wMinute),
                 static_cast<unsigned>(st.wSecond),
                 static_cast<unsigned>(st.wMilliseconds));
    va_list args;
    va_start(args, fmt);
    std::vfprintf(g_logFile, fmt, args);
    va_end(args);
    std::fputc('\n', g_logFile);
}

void FlushScanLog() {
    WinLockGuard lk(g_logLock);
    if (g_logFile) {
        std::fflush(g_logFile);
    }
}

void CloseScanLog() {
    WinLockGuard lk(g_logLock);
    if (g_logFile) {
        std::fflush(g_logFile);
        std::fclose(g_logFile);
        g_logFile = nullptr;
    }
    g_logInitialized = false;
}

} // namespace swat4mapscan
