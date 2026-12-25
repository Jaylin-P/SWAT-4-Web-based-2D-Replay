# SWAT 4 2D Tactical Replay Recorder (`recorder-dll` / `msimg32.dll`)

A standalone, zero-dependency 32-bit x86 C++17 proxy DLL (`msimg32.dll`) for **SWAT 4** servers and single-player sessions. It coexists cleanly in the same directory with `ddraw.dll`, `dinput8.dll`, `d3d9.dll`, and `winmm.dll` (`scanner-dll`).

Using Unreal Engine 2 runtime reflection, it captures complete round telemetry directly from memory with **zero client-side downloads or plugins required**.

---

## Key Features

- **Universal Mod & Edition Support**: Automatically resolves UE2 offsets via reflection across Vanilla 1.0/1.1, The Stetchkov Syndicate (TSS), MarkMod, AMMod, SEF, FR / FR-BFHLR, FRTE / FRTE2, and SAS Mod.
- **Dedicated Server, Listen Server & Single-Player Career**: Records `NM_DedicatedServer`, `NM_ListenServer`, and `NM_Standalone`; automatically sleeps when joining a remote server as a client (`NM_Client`).
- **Crash-Safe Architecture**: Every memory read is guarded by `IsValidPtr` + VEH/SEH exception handling with an automatic circuit breaker (`health.json` watchdog). Main game thread performs zero disk I/O; finished rounds are written atomically by a background worker thread with retention pruning.
- **Full Tactical Telemetry (32 Hz)**:
  - **Units & Squads**: Players (with live server join/leave, Spectator mode, CO-OP Red/Blue squads, Squad Leaders `★`, mid-round squad/team switching, VIP), AI Officers (`RecordOfficers=1`), AI Suspects (including surrender, stand-up revolt, and high-threat RPG/GL/suicide-vest badges), Hostages, and Sniper Overwatch (`Sierra`).
  - **Kinematics & Loadouts**: Posture (stand/crouch), walk/run, lean/peek, free-look yaw, real-time equipped weapon, ammo/magazines, armor/helmet/gas mask, tactical pouches, reclaimed door wedges, and teammate gear sharing.
  - **Dynamic Doors & Traps**: Opening angle & direction, locked/unlocked, wedged, C2 charges, breached/jammed/detached doors, door/frame booby traps (explosive, alarm, flash, Claymore, nuke), laser security switches, and explosive props.
  - **Ballistics, Gadgets & Effects**: 3D-occluded blast polygons (Flashbang, 9-Bang, CS Gas, Smoke, Stinger, Frag, C2, RPG, Suicide Vest), ballistic arcs, door penetration & ricochets, non-lethal stuns (Beanbag, Triple-Baton, Pepper-Ball, Pepper Spray, Taser, Melee), Officer Shouts, ROE violations, TOC reports, EMT evacuation, and live dropped evidence tracking.
  - **Real-Time Server Name Tagging**: Captures the live server hostname (`GameReplicationInfo.ServerName`) into each `.replay.json` alongside a unique per-instance key.

---

## Deployment

1. **Place `msimg32.dll` next to the game executable (`.exe`)**:
   - **SWAT 4 Vanilla**: `Content\System\msimg32.dll`
   - **SWAT 4 TSS & All TSS-based Mods (SEF / FR / FRTE / SAS)**: `ContentExpansion\System\msimg32.dll`
   - *(Mod batch files launch `..\..\ContentExpansion\System\Swat4XDedicatedServer.exe`, so Windows always loads `msimg32.dll` from the `.exe` directory — do **not** put duplicate DLLs inside individual Mod `System\` folders.)*
2. **Configure `Swat4ReplayRec.ini`**:
   - **Enable globally on all servers sharing an `.exe`**: Place `Swat4ReplayRec.ini` (`Enabled=1`) in `ContentExpansion\System\` (or `Content\System\`). Each instance is automatically distinguished by `-ini=`, `-mod=`, `Port=`, and active Mod directory.
   - **Per-mod override / canary rollout**: The plugin reads the `.exe` directory INI first, then overlays any `Swat4ReplayRec.ini` found in the active Mod's `System\` working directory. For example, set `[Default] Enabled=0` in `ContentExpansion\System\Swat4ReplayRec.ini` and place `Enabled=1` only inside the target Mod's `System\Swat4ReplayRec.ini`.
   - **Multi-server consolidation**: Set an absolute `OutputDir` (e.g., `OutputDir=C:\SWAT4-Replays`) so every server writes into `C:\SWAT4-Replays\<InstanceKey>\` for a single `replay_uploader.py` watch directory.
3. **Play a round (`>= 3s`)**:
   - Replays: `<OutputDir>\<InstanceKey>\<timestamp>_<map>_r<round>.replay.json`
   - Health status: `<OutputDir>\<InstanceKey>\health.json`
   - Logs: `<LogDir>\Swat4ReplayRec_<InstanceKey>.log`
4. **Watch Offline**: Open `../web-player/index.html` and drag & drop any `.replay.json` (optionally alongside the map's `.scan.json(.gz)` or `meta.json + floor_*.svg`).

---

## Building From Source

Requires 32-bit x86 cross-compilation via [Zig](https://ziglang.org/download/) (`0.13+`) or Python `ziglang` (`pip install ziglang`):

```powershell
powershell -ExecutionPolicy Bypass -File .\src\build.ps1
```
