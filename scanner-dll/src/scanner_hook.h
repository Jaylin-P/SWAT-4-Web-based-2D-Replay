#pragma once

#include <cstdint>

namespace swat4mapscan {

// Deferred main-thread installer that cleanly coexists with ddraw.dll (Swat4Smooth)
// and dinput8.dll (Swat4CnChat), supporting both direct trampoline & chained 0xE9 detours.
bool TryInstallScannerHooksDeferred(uint64_t d3dLoadedMs);
void UninstallScannerHooks();
bool AreScannerHooksActive();

} // namespace swat4mapscan
