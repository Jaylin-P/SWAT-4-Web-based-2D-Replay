#pragma once

#include <windows.h>
#include <cstdint>
#include <string>

namespace swat4mapscan {

extern HMODULE g_selfModule;

struct ScanConfig {
    bool enabled = true;
    int scanVk = VK_F7;         // Trigger single-map 2D LiDAR scan immediately (avoids Swat4Smooth F9/F10)
    int batchVk = VK_F8;        // Toggle automatic multi-map batch scan from BatchMapList
    int reloadVk = VK_F11;      // Reload Swat4MapScan.ini
    bool autoScanOnLoad = false; // Auto scan every newly loaded non-Entry map after AutoScanDelaySec
    float autoScanDelaySec = 1.8f;

    float gridStep = 12.0f;       // Horizontal BFS grid spacing in UU (~24 cm; 8.0 = ultra, 12.0 = crisp, 16.0 = fast)
    float maxStepUp = 28.0f;      // Max stair step-up per grid step (UU; covers up to ~67 deg custom stairs without climbing crates)
    float maxDropDown = 44.0f;    // Max stair drop-down per grid step (UU)
    float lowRayHeight = 26.0f;   // Knee/waist walk-block probe height above floor (UU)
    float crouchEyeHeight = 80.0f;// Exact SWAT4 crouched eye height: CrouchHeight(45) + CrouchEyeHeight(35) = 80 UU
    float standEyeHeight = 112.0f;// Exact SWAT4 standing eye height: CollisionHeight(64) + BaseEyeHeight(48) = 112 UU
    float headroomHeight = 84.0f; // Min crouched body clearance (2 * CrouchHeight = 90 UU, with tight custom vent/doorway margin)
    float wallLookAhead = 200.0f; // Look-ahead distance (~2.8m) behind wall-hugging counters/stoves/trucks to verify true solid wall (UU)
    float floorLayerBin = 72.0f;  // Vertical bucket size for distinguishing stacked floors (UU)
    float boundPadding = 384.0f;  // Padding outside seed/door/mover AABB (paired with expanded gameplay seeds + outlier guard)
    int maxCells = 10000000;      // Hard upper limit on visited cells per map (configurable 10k..10M)

    bool showHudHint = true;
    bool debugLog = true;

    std::wstring outputDir = L"MapScans";           // Relative to DLL folder (or absolute path)
    std::wstring batchMapList = L"batch_maps.txt";  // Map names (one per line) for F10 batch scan
};

std::wstring GetDllDirectory();
std::wstring ResolvePathRelativeToDll(const std::wstring& path);
ScanConfig LoadScanConfig(bool forceReload = false);

void ScanLog(const char* fmt, ...);
void FlushScanLog();
void CloseScanLog();

} // namespace swat4mapscan
