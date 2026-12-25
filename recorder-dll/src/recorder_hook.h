#pragma once

#include <cstdint>

namespace swat4rec {

// Deferred hook installer called on main thread once Core.dll and Engine.dll are loaded.
// Returns true once initialized (or permanently disabled by Swat4ReplayRec.ini).
bool TryInstallRecorderHooks();

// Cleanly uninstall hooks and flush any active round to disk (DLL unload / clean shutdown).
void ShutdownRecorderHooks();

// Emergency synchronous flush on abrupt process termination (DLL_PROCESS_DETACH with lpReserved != nullptr).
void FlushActiveRoundOnExit();

} // namespace swat4rec
