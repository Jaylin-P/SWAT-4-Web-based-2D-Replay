#pragma once

#include <windows.h>
#include <cstdint>
#include <string>

namespace swat4rec {

extern HMODULE g_selfModule;

struct RecorderConfig {
    bool enabled = true;
    bool allowListenServer = true;    // Also record when hosting local Listen/Standalone test games (NetMode != NM_Client)
    bool recordSuspects = true;       // Coop AI suspects (SwatEnemy)
    bool recordHostages = true;       // Coop AI hostages (SwatHostage)
    bool recordOfficers = true;       // Single-Player / Coop AI SWAT teammates (OfficerBlue/Red; zero cost in MP without AI)
    bool recordGadgets = true;        // Flashbang, CS Gas, Stinger, Pepper Spray, Taser, C2, Wedge, GL, Lightstick
    bool recordLoadouts = true;       // Player primary/secondary/armor/helmet/tactical loadout & active weapon
    bool recordFireTracers = true;    // Compute ray impact endpoint on weapon fire for 2D tracer rendering
    bool logToFile = true;

    float sampleHz = 32.0f;           // Clamped [2.0 .. 32.0] Hz (32 Hz aligns 1:4 with 128-tick servers)
    float deltaPosUU = 6.0f;          // Skip redundant position samples below this displacement (UU)
    float deltaYawDeg = 4.0f;         // Skip redundant yaw samples below this angle (degrees)
    float keyframeIntervalSec = 2.0f; // Force periodic full keyframe for accurate seeking
    float minRoundDurationSec = 3.0f; // Skip trivial map-load / empty instant-restart rounds

    int32_t maxKeepDays = 14;         // Background auto-pruning by age (0 = unlimited)
    int32_t maxKeepFiles = 500;       // Background auto-pruning by file count (0 = unlimited)

    std::wstring instanceKey;         // Auto-derived from -ini= / -mod= / Port= / Mod folder
    std::wstring serverTag;           // Human-readable server tag written into replay metadata
    std::wstring outputDir = L"Replays";
    std::wstring logDir = L"ReplayLogs";
};

extern RecorderConfig g_cfg;

void InitRecorderConfig();
std::wstring GetDllDirectory();
std::wstring GetWorkDirectory();
std::wstring ResolvePathRelativeToDll(const std::wstring& path);
std::wstring ResolvePathRelativeToWorkDir(const std::wstring& path);
void EnsureDirectoryTreeW(const std::wstring& dir);
std::string WideToUtf8(const std::wstring& w);
std::wstring Utf8ToWide(const std::string& s);
std::string SanitizeFilename(const std::string& s);

} // namespace swat4rec
