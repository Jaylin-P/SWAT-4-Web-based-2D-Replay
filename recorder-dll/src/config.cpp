#define WIN32_LEAN_AND_MEAN
#include "config.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <vector>

namespace swat4rec {

RecorderConfig g_cfg;

std::wstring GetDllDirectory() {
    wchar_t path[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(g_selfModule, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return L".";
    }
    std::wstring full(path, len);
    const size_t slash = full.find_last_of(L"\\/");
    return (slash != std::wstring::npos) ? full.substr(0, slash) : L".";
}

std::wstring GetWorkDirectory() {
    wchar_t buf[MAX_PATH] = {};
    DWORD len = GetCurrentDirectoryW(MAX_PATH, buf);
    if (len == 0 || len >= MAX_PATH) {
        return GetDllDirectory();
    }
    std::wstring dir(buf, len);
    while (dir.size() > 3 && (dir.back() == L'\\' || dir.back() == L'/')) {
        dir.pop_back();
    }
    // Guard against Windows Service / Task Scheduler launching with CWD under %SystemRoot% (e.g. System32)
    wchar_t winDir[MAX_PATH] = {};
    DWORD wlen = GetWindowsDirectoryW(winDir, MAX_PATH);
    if (wlen > 0 && wlen < MAX_PATH && dir.size() >= wlen &&
        _wcsnicmp(dir.c_str(), winDir, wlen) == 0 &&
        (dir.size() == wlen || dir[wlen] == L'\\' || dir[wlen] == L'/')) {
        return GetDllDirectory();
    }
    return dir;
}

std::wstring ResolvePathRelativeToDll(const std::wstring& path) {
    if (path.empty()) return GetDllDirectory();
    if (path.size() >= 2 && path[1] == L':') return path;
    if (path.size() >= 2 && (path[0] == L'\\' || path[0] == L'/') && (path[1] == L'\\' || path[1] == L'/')) {
        return path;
    }
    return GetDllDirectory() + L"\\" + path;
}

std::wstring ResolvePathRelativeToWorkDir(const std::wstring& path) {
    if (path.empty()) return GetWorkDirectory();
    if (path.size() >= 2 && path[1] == L':') return path;
    if (path.size() >= 2 && (path[0] == L'\\' || path[0] == L'/') && (path[1] == L'\\' || path[1] == L'/')) {
        return path;
    }
    return GetWorkDirectory() + L"\\" + path;
}

void EnsureDirectoryTreeW(const std::wstring& dir) {
    if (dir.empty()) return;
    std::wstring cur;
    cur.reserve(dir.size());
    for (size_t i = 0; i < dir.size(); ++i) {
        const wchar_t c = dir[i];
        cur.push_back(c);
        if ((c == L'\\' || c == L'/') && cur.size() > 3) {
            CreateDirectoryW(cur.c_str(), nullptr);
        }
    }
    CreateDirectoryW(cur.c_str(), nullptr);
}

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int need = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (need <= 0) return {};
    std::string out(static_cast<size_t>(need), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), need, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int need = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (need <= 0) return {};
    std::wstring out(static_cast<size_t>(need), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), need);
    return out;
}

std::string SanitizeFilename(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') ||
            (u >= '0' && u <= '9') || c == '-' || c == '_' || c == '.') {
            out.push_back(c);
        } else if (c == ' ') {
            out.push_back('_');
        }
    }
    while (!out.empty() && (out.front() == '.' || out.front() == '_')) out.erase(out.begin());
    while (!out.empty() && (out.back() == '.' || out.back() == '_')) out.pop_back();
    return out.empty() ? "Unknown" : out;
}

namespace {

std::wstring SanitizeKeyW(const std::wstring& raw) {
    std::wstring out;
    out.reserve(raw.size());
    for (wchar_t c : raw) {
        if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
            (c >= L'0' && c <= L'9') || c == L'-' || c == L'_') {
            out.push_back(c);
        } else if (c == L' ' || c == L'.') {
            out.push_back(L'_');
        }
    }
    while (!out.empty() && out.front() == L'_') out.erase(out.begin());
    while (!out.empty() && out.back() == L'_') out.pop_back();
    return out;
}

std::wstring ExtractCmdParamValue(const std::wstring& cmd, const wchar_t* prefix) {
    if (cmd.empty() || !prefix || !prefix[0]) return {};
    const size_t plen = std::wcslen(prefix);
    auto lowerW = [](wchar_t c) -> wchar_t {
        return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c + 32) : c;
    };
    for (size_t i = 0; i + plen <= cmd.size(); ++i) {
        if (i > 0) {
            const wchar_t prev = cmd[i - 1];
            if (prev != L' ' && prev != L'\t' && prev != L'"' && prev != L'?') continue;
        }
        bool match = true;
        for (size_t j = 0; j < plen; ++j) {
            if (lowerW(cmd[i + j]) != lowerW(prefix[j])) {
                match = false;
                break;
            }
        }
        if (!match) continue;
        size_t pos = i + plen;
        if (pos >= cmd.size()) return {};
        bool quoted = false;
        if (cmd[pos] == L'"') {
            quoted = true;
            ++pos;
        }
        size_t end = pos;
        while (end < cmd.size()) {
            const wchar_t c = cmd[end];
            if (quoted) {
                if (c == L'"') break;
            } else {
                if (c == L' ' || c == L'\t' || c == L'"' || c == L'?') break;
            }
            ++end;
        }
        if (end > pos) {
            return cmd.substr(pos, end - pos);
        }
    }
    return {};
}

std::wstring StripPathAndExt(const std::wstring& val) {
    size_t slash = val.find_last_of(L"\\/");
    std::wstring base = (slash != std::wstring::npos) ? val.substr(slash + 1) : val;
    size_t dot = base.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) {
        base = base.substr(0, dot);
    }
    return base;
}

std::wstring DetectModDirName() {
    // Prefer CWD (e.g. ...\SWAT4\SEF-FR Tactical Edition\System) because SWAT4 Mod .bat launchers
    // do `cd <Mod>\System && ..\..\ContentExpansion\System\Swat4XDedicatedServer.exe`!
    std::wstring dir = GetWorkDirectory();
    size_t s1 = dir.find_last_of(L"\\/");
    if (s1 == std::wstring::npos) return L"Default";
    std::wstring leaf = dir.substr(s1 + 1);
    std::wstring parent = dir.substr(0, s1);
    size_t s2 = parent.find_last_of(L"\\/");
    std::wstring modName = (s2 != std::wstring::npos) ? parent.substr(s2 + 1) : parent;
    if (!modName.empty() && _wcsicmp(leaf.c_str(), L"System") == 0) {
        return SanitizeKeyW(modName);
    }
    return SanitizeKeyW(leaf);
}

bool IsDedicatedServerProcess() {
    wchar_t exePath[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        std::wstring s(exePath, n);
        size_t slash = s.find_last_of(L"\\/");
        std::wstring base = (slash != std::wstring::npos) ? s.substr(slash + 1) : s;
        for (wchar_t& c : base) {
            if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c + 32);
        }
        if (base.find(L"dedicatedserver") != std::wstring::npos) return true;
    }
    const wchar_t* rawCmd = GetCommandLineW();
    if (rawCmd && rawCmd[0]) {
        std::wstring cmd(rawCmd);
        for (wchar_t& c : cmd) {
            if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c + 32);
        }
        if (cmd.find(L" -server") != std::wstring::npos || cmd.find(L"\" -server") != std::wstring::npos) {
            return true;
        }
    }
    return false;
}

bool IsGenericInstanceKey(const std::wstring& k) {
    return k.empty() ||
           _wcsicmp(k.c_str(), L"ContentExpansion") == 0 ||
           _wcsicmp(k.c_str(), L"Content") == 0 ||
           _wcsicmp(k.c_str(), L"Swat4DedicatedServer") == 0 ||
           _wcsicmp(k.c_str(), L"Swat4X") == 0 ||
           _wcsicmp(k.c_str(), L"Swat4") == 0 ||
           _wcsicmp(k.c_str(), L"Default") == 0 ||
           _wcsicmp(k.c_str(), L"System") == 0;
}

std::wstring ParseValidPortStr(const std::wstring& raw) {
    if (raw.empty()) return {};
    wchar_t* endPtr = nullptr;
    long v = std::wcstol(raw.c_str(), &endPtr, 10);
    if (endPtr == raw.c_str() || v < 1 || v > 65535) return {};
    return std::to_wstring(v);
}

std::wstring ReadPortFromServerIni(const std::wstring& workDir, const std::wstring& dllDir, const std::wstring& iniVal) {
    auto tryReadPort = [](const std::wstring& absPath) -> std::wstring {
        if (absPath.empty()) return {};
        if (GetFileAttributesW(absPath.c_str()) == INVALID_FILE_ATTRIBUTES) return {};
        const UINT port = GetPrivateProfileIntW(L"URL", L"Port", 0, absPath.c_str());
        if (port >= 1 && port <= 65535) return std::to_wstring(port);
        return {};
    };
    auto addIniCandidates = [](std::vector<std::wstring>& out, const std::wstring& dir, const std::wstring& rel) {
        if (rel.empty()) return;
        const bool isAbs = (rel.size() >= 2 && rel[1] == L':') ||
                           (rel.size() >= 2 && (rel[0] == L'\\' || rel[0] == L'/') && (rel[1] == L'\\' || rel[1] == L'/'));
        std::wstring base = isAbs ? rel : (dir + L"\\" + rel);
        out.push_back(base);
        if (base.size() < 4 || _wcsicmp(base.c_str() + base.size() - 4, L".ini") != 0) {
            out.push_back(base + L".ini");
        }
    };

    std::vector<std::wstring> cands;
    if (!iniVal.empty()) {
        addIniCandidates(cands, workDir, iniVal);
        if (_wcsicmp(workDir.c_str(), dllDir.c_str()) != 0) {
            addIniCandidates(cands, dllDir, iniVal);
        }
    } else {
        cands.push_back(workDir + L"\\Swat4DedicatedServer.ini");
        if (_wcsicmp(workDir.c_str(), dllDir.c_str()) != 0) {
            cands.push_back(dllDir + L"\\Swat4DedicatedServer.ini");
        }
    }
    for (const auto& p : cands) {
        std::wstring port = tryReadPort(p);
        if (!port.empty()) return port;
    }
    return {};
}

std::wstring HashPathHex4(const std::wstring& path) {
    std::wstring norm = path;
    for (wchar_t& c : norm) {
        if (c == L'/') c = L'\\';
        else if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c + 32);
    }
    while (norm.size() > 3 && norm.back() == L'\\') norm.pop_back();
    uint32_t h = 2166136261u;
    for (wchar_t c : norm) {
        h ^= static_cast<uint32_t>(c & 0xFFu);
        h *= 16777619u;
        h ^= static_cast<uint32_t>((c >> 8) & 0xFFu);
        h *= 16777619u;
    }
    const uint32_t folded = (h ^ (h >> 16)) & 0xFFFFu;
    wchar_t buf[8] = {};
    std::swprintf(buf, 8, L"%04x", static_cast<unsigned>(folded));
    return std::wstring(buf);
}

std::wstring DetectInstanceKey(std::wstring& outBaseKey) {
    const wchar_t* rawCmd = GetCommandLineW();
    const std::wstring cmd = rawCmd ? rawCmd : L"";
    const std::wstring workDir = GetWorkDirectory();
    const std::wstring dllDir = GetDllDirectory();
    const bool isDedicated = IsDedicatedServerProcess();

    std::wstring iniVal = ExtractCmdParamValue(cmd, L"-ini=");
    if (iniVal.empty()) iniVal = ExtractCmdParamValue(cmd, L"ini=");
    std::wstring modVal = ExtractCmdParamValue(cmd, L"-mod=");
    std::wstring portVal = ExtractCmdParamValue(cmd, L"port=");
    if (portVal.empty()) portVal = ExtractCmdParamValue(cmd, L"-port=");
    std::wstring logVal = ExtractCmdParamValue(cmd, L"-log=");

    // Priority for base key: non-generic -ini= -> -mod= -> non-generic -log= -> parent Mod directory name
    std::wstring baseKey;
    if (!iniVal.empty()) {
        std::wstring k = SanitizeKeyW(StripPathAndExt(iniVal));
        if (!k.empty() && !IsGenericInstanceKey(k)) baseKey = k;
    }
    if (baseKey.empty() && !modVal.empty()) {
        std::wstring k = SanitizeKeyW(StripPathAndExt(modVal));
        if (!k.empty()) baseKey = k;
    }
    if (baseKey.empty() && !logVal.empty()) {
        std::wstring k = SanitizeKeyW(StripPathAndExt(logVal));
        if (!k.empty() && !IsGenericInstanceKey(k)) baseKey = k;
    }
    if (baseKey.empty()) {
        std::wstring modDir = DetectModDirName();
        baseKey = modDir.empty() ? L"Default" : modDir;
    }
    outBaseKey = baseKey;

    // Disambiguate multiple independent server folders (e.g. two ContentExpansion / Vanilla / Mod copies on the same host)
    // using the active UDP port (CLI port= or [URL] Port= from Swat4DedicatedServer.ini), falling back to a 4-hex path hash.
    std::wstring portStr = ParseValidPortStr(SanitizeKeyW(portVal));
    if (portStr.empty() && (isDedicated || !iniVal.empty())) {
        portStr = ReadPortFromServerIni(workDir, dllDir, iniVal);
    }
    if (!portStr.empty()) {
        if (baseKey.find(portStr) == std::wstring::npos) {
            return baseKey + L"_p" + portStr;
        }
        return baseKey;
    }
    if (isDedicated) {
        return baseKey + L"_" + HashPathHex4(workDir);
    }
    return baseKey;
}

bool ReadIniBool(const std::wstring& iniPath, const wchar_t* sec, const wchar_t* key, bool curVal) {
    wchar_t buf[32] = {};
    DWORD n = GetPrivateProfileStringW(sec, key, L"", buf, 32, iniPath.c_str());
    if (n == 0) return curVal;
    if (_wcsicmp(buf, L"1") == 0 || _wcsicmp(buf, L"true") == 0 || _wcsicmp(buf, L"yes") == 0) return true;
    if (_wcsicmp(buf, L"0") == 0 || _wcsicmp(buf, L"false") == 0 || _wcsicmp(buf, L"no") == 0) return false;
    return curVal;
}

float ReadIniFloat(const std::wstring& iniPath, const wchar_t* sec, const wchar_t* key, float curVal, float lo, float hi) {
    wchar_t buf[64] = {};
    DWORD n = GetPrivateProfileStringW(sec, key, L"", buf, 64, iniPath.c_str());
    if (n == 0) return curVal;
    wchar_t* endPtr = nullptr;
    float v = std::wcstof(buf, &endPtr);
    if (endPtr == buf || !std::isfinite(v)) return curVal;
    return std::max(lo, std::min(hi, v));
}

int32_t ReadIniInt(const std::wstring& iniPath, const wchar_t* sec, const wchar_t* key, int32_t curVal, int32_t lo, int32_t hi) {
    wchar_t buf[64] = {};
    DWORD n = GetPrivateProfileStringW(sec, key, L"", buf, 64, iniPath.c_str());
    if (n == 0) return curVal;
    wchar_t* endPtr = nullptr;
    long v = std::wcstol(buf, &endPtr, 10);
    if (endPtr == buf) return curVal;
    return std::max(lo, std::min(hi, static_cast<int32_t>(v)));
}

std::wstring ReadIniStr(const std::wstring& iniPath, const wchar_t* sec, const wchar_t* key, const std::wstring& curVal) {
    wchar_t buf[512] = {};
    DWORD n = GetPrivateProfileStringW(sec, key, L"", buf, 512, iniPath.c_str());
    if (n == 0) return curVal;
    return std::wstring(buf, n);
}

void ApplySection(const std::wstring& iniPath, const wchar_t* sec, RecorderConfig& c,
                  std::wstring& explicitInstKey, std::wstring& explicitServerTag) {
    c.enabled = ReadIniBool(iniPath, sec, L"Enabled", c.enabled);
    c.allowListenServer = ReadIniBool(iniPath, sec, L"AllowListenServer", c.allowListenServer);
    c.recordSuspects = ReadIniBool(iniPath, sec, L"RecordSuspects", c.recordSuspects);
    c.recordHostages = ReadIniBool(iniPath, sec, L"RecordHostages", c.recordHostages);
    c.recordOfficers = ReadIniBool(iniPath, sec, L"RecordOfficers", c.recordOfficers);
    c.recordGadgets = ReadIniBool(iniPath, sec, L"RecordGadgets", c.recordGadgets);
    c.recordLoadouts = ReadIniBool(iniPath, sec, L"RecordLoadouts", c.recordLoadouts);
    c.recordFireTracers = ReadIniBool(iniPath, sec, L"RecordFireTracers", c.recordFireTracers);
    c.logToFile = ReadIniBool(iniPath, sec, L"LogToFile", c.logToFile);

    c.sampleHz = ReadIniFloat(iniPath, sec, L"SampleHz", c.sampleHz, 2.0f, 32.0f);
    c.deltaPosUU = ReadIniFloat(iniPath, sec, L"DeltaPosUU", c.deltaPosUU, 0.0f, 64.0f);
    c.deltaYawDeg = ReadIniFloat(iniPath, sec, L"DeltaYawDeg", c.deltaYawDeg, 0.0f, 45.0f);
    c.keyframeIntervalSec = ReadIniFloat(iniPath, sec, L"KeyframeIntervalSec", c.keyframeIntervalSec, 0.5f, 15.0f);
    c.minRoundDurationSec = ReadIniFloat(iniPath, sec, L"MinRoundDurationSec", c.minRoundDurationSec, 0.5f, 60.0f);

    c.maxKeepDays = ReadIniInt(iniPath, sec, L"MaxKeepDays", c.maxKeepDays, 0, 3650);
    c.maxKeepFiles = ReadIniInt(iniPath, sec, L"MaxKeepFiles", c.maxKeepFiles, 0, 100000);

    std::wstring rawInst = ReadIniStr(iniPath, sec, L"InstanceKey", L"");
    if (!rawInst.empty()) {
        std::wstring cleanInst = SanitizeKeyW(rawInst);
        if (!cleanInst.empty()) explicitInstKey = cleanInst;
    }
    std::wstring rawTag = ReadIniStr(iniPath, sec, L"ServerTag", L"");
    if (!rawTag.empty()) {
        c.serverTag = rawTag;
        explicitServerTag = rawTag;
    }
    c.outputDir = ReadIniStr(iniPath, sec, L"OutputDir", c.outputDir);
    c.logDir = ReadIniStr(iniPath, sec, L"LogDir", c.logDir);
}

} // namespace

void InitRecorderConfig() {
    RecorderConfig cfg{};
    std::wstring baseKey;
    cfg.instanceKey = DetectInstanceKey(baseKey);
    cfg.serverTag = cfg.instanceKey;

    const std::wstring dllDir = GetDllDirectory();
    const std::wstring workDir = GetWorkDirectory();
    const std::wstring dllIni = dllDir + L"\\Swat4ReplayRec.ini";
    const std::wstring workIni = workDir + L"\\Swat4ReplayRec.ini";

    std::wstring explicitInstKey;
    std::wstring explicitServerTag;

    auto applyIniLayers = [&](const std::wstring& iniPath) {
        ApplySection(iniPath, L"Default", cfg, explicitInstKey, explicitServerTag);
        if (!baseKey.empty() && _wcsicmp(baseKey.c_str(), L"Default") != 0) {
            ApplySection(iniPath, baseKey.c_str(), cfg, explicitInstKey, explicitServerTag);
        }
        if (!cfg.instanceKey.empty() &&
            _wcsicmp(cfg.instanceKey.c_str(), L"Default") != 0 &&
            _wcsicmp(cfg.instanceKey.c_str(), baseKey.c_str()) != 0) {
            ApplySection(iniPath, cfg.instanceKey.c_str(), cfg, explicitInstKey, explicitServerTag);
        }
    };

    // Layer 1: Shared EXE directory INI (e.g. ContentExpansion\System\Swat4ReplayRec.ini)
    if (GetFileAttributesW(dllIni.c_str()) != INVALID_FILE_ATTRIBUTES) {
        applyIniLayers(dllIni);
    }
    // Layer 2: Per-Mod working directory INI (e.g. SEF-FR Tactical Edition\System\Swat4ReplayRec.ini)
    if (_wcsicmp(workDir.c_str(), dllDir.c_str()) != 0 &&
        GetFileAttributesW(workIni.c_str()) != INVALID_FILE_ATTRIBUTES) {
        applyIniLayers(workIni);
    }
    // If admin explicitly set InstanceKey= or ServerTag= in INI, keep instanceKey aligned so logs/health/replays stay isolated.
    if (!explicitInstKey.empty()) {
        cfg.instanceKey = explicitInstKey;
    } else if (!explicitServerTag.empty()) {
        std::wstring cleanTag = SanitizeKeyW(explicitServerTag);
        if (cleanTag.size() >= 3) cfg.instanceKey = cleanTag;
    }
    if (cfg.serverTag.empty() || explicitServerTag.empty()) {
        cfg.serverTag = cfg.instanceKey;
    }
    g_cfg = cfg;
}

} // namespace swat4rec
