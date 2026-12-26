# SWAT 4 Web-based 2D Tactical Replay

[English](README.md) | [简体中文](README.zh-CN.md)

A standalone, zero-dependency **2D Tactical Replay & Blueprint System** for **SWAT 4** — supporting Vanilla 1.1, The Stetchkov Syndicate (TSS), SEF and its derivative mods, SSF, SAS, and more across **Single-Player Career**, **Multiplayer CO-OP (PVE)**, and **Multiplayer PVP**.

- **Live Public Beta Demo**: [https://swat4.cn/en/replay](https://swat4.cn/en/replay)
- **Changelog**: [CHANGELOG.md](CHANGELOG.md) ([简体中文](CHANGELOG.zh-CN.md))
- **License**: [MIT](LICENSE)

---

## Key Features

- **Pure-Memory 32 Hz Recorder ([recorder-dll](recorder-dll/README.md) / `msimg32.dll`)**
  - Drop-in 32-bit x86 `msimg32.dll` proxy (coexists cleanly with `ddraw.dll`, `dinput8.dll`, `d3d9.dll`, and `winmm.dll`).
  - Records Dedicated Servers, Listen Servers, and Single-Player Career (`NM_Standalone`); automatically sleeps when joining remote servers as a client (`NM_Client`).
  - Captures real-time live server hostnames, dynamic server join/leave & Spectator mode, CO-OP Red/Blue squads with Squad Leaders (`★`) & mid-round squad switching, PVP mid-round team switching, unit kinematics (posture, walk/run, lean/peek, free-look, sniper overwatch), live ammo & tactical inventory, reclaimed door wedges & teammate gear sharing, dynamic door states (partial/full swing angles, locked, wedged, C2, jammed/detached doors), 3D-occluded blast polygons (Flashbang, 9-Bang, CS Gas, Smoke, Stinger, Frag, C2, RPG, Suicide Vest, Booby Traps, Explosive Props), ballistic arcs, door penetration & ricochets, non-lethal direct/penetration stun classification (Beanbag, Triple-Baton, Pepper-Ball, Pepper Spray, Taser, Melee), suspect surrender & stand-up revolt (including reclaimed weapons), live dropped evidence tracking, TOC reports, Officer Shouts, ROE violations, and EMT evacuation.
  - Built-in VEH/SEH circuit breaker & `health.json` watchdog to guarantee zero server crashes, plus unified `OutputDir` consolidation for multi-server hosts.
- **3D Map Blueprint Scanner & Hybrid SVG Generator ([scanner-dll](scanner-dll/README.md) / `winmm.dll` + `blueprint-tools`)**
  - Scans real walkable geometry (up to 10,000,000 cells with anti-freeze pumping & `ESC` abort), solid walls, low/see-through cover, stairs/ramps, interactive doors, and tactical POIs.
  - **Hybrid Smart Floor Layering v2.2**: Automatically selects Single-Floor, Global Z-Slice, or Terrain-Relative stacking (for hilly outdoor village maps) and generates high-resolution vector floorplans up to 8192 px (`meta.json` + `floor_*.svg`), or compiles raw `.scan.json(.gz)` directly in the browser.
- **Zero-Framework HTML5 Canvas 2D Player & Batch Blueprint QA (`web-player`)**
  - Strict CSP compliant (`script-src 'self'; img-src 'self' data:`), zero third-party JS dependencies, desktop & mobile responsive.
  - Full **English & Simplified Chinese (`EN / 中文`)** UI, Canvas callouts, **69-item vector legend**, 45+ tactical event types, balanced resizable desktop split & mobile tabbed drawer, smart 10s-resume event auto-follow, dismissible unit inspector with track-lock pan notice, and automatic CN↔EN equipment/AI display normalization.
  - **100% Offline Local Playback (`web-player/index.html`)**: Drag & drop `.replay.json`, `.replay.json.gz`, `.scan.json(.gz)`, or `meta.json + floor_*.svg` anywhere onto the viewport (parsed locally, never uploaded).
  - **Batch Blueprint QA Tool (`web-player/blueprint-tester.html`)**: Inspect single or batch map scans (`file://` drag-and-drop & folder import) with 1:1 replay door rendering, clustered POI preview, distance ruler, automated diagnostics, and `batch_maps.txt` rescan export.
  - Supports online server match archive browsing, shareable deep links (`?id=<round>&t=<ms>&lang=en`), camera follow-lock, and Theater Fullscreen mode (`F`).
- **Standalone Replay Hub & Game-Host Uploader (`replay-hub`)**
  - Pure Python 3 standard library (`sqlite3` WAL + Gzip + HMAC-SHA256 + automatic 30-day & disk-quota pruning + CLI health inspector `replay_health.py`).

---

## Repository Structure

```text
SWAT-4-Web-based-2D-Replay/
├── recorder-dll/       # C++17 32-bit msimg32.dll server & SP recorder + Swat4ReplayRec.ini
├── scanner-dll/        # C++17 32-bit winmm.dll map geometry scanner + Swat4MapScan.ini
├── blueprint-tools/    # Python SVG floorplan builder (build_blueprint.py) & mock test generator
├── replay-hub/         # Independent Python replay API backend, uploader daemon, health CLI & Nginx template
└── web-player/         # Zero-dependency HTML5/CSS/JS 2D replay player (index.html) & blueprint QA tool (blueprint-tester.html)
```

---

## Quick Start

### 1. Play Local Replays or Inspect Blueprints Offline (No Server Needed)
1. Open `web-player/index.html` (or visit [https://swat4.cn/en/replay](https://swat4.cn/en/replay)).
2. Drag & drop any `.replay.json` / `.replay.json.gz` recorded by `msimg32.dll` anywhere onto the viewport (optionally drop the map's `.scan.json(.gz)` or `meta.json` + `floor_*.svg` to overlay real walls).
3. To batch-inspect map scans, open `web-player/blueprint-tester.html` and drag in `.scan.json(.gz)` files or import an entire `MapScans` folder.
4. All local files are parsed **100% inside your browser** and are never uploaded.

### 2. Record Matches on Your SWAT 4 Server or Single-Player
1. Download `msimg32.dll` from [GitHub Releases](https://github.com/Jaylin-P/SWAT-4-Web-based-2D-Replay/releases) (or build from source below).
2. Place `msimg32.dll` next to `Swat4DedicatedServer.exe` / `Swat4X.exe` / `Swat4.exe` (`ContentExpansion\System\` for TSS & all TSS Mods, or `Content\System\` for Vanilla).
3. Place `recorder-dll/Swat4ReplayRec.ini` next to `msimg32.dll` (set `Enabled=1`; optionally set an absolute `OutputDir` like `C:\SWAT4-Replays` to consolidate multiple servers). See [recorder-dll/README.md](recorder-dll/README.md) for per-mod override options.
4. Finished rounds are saved automatically under `<OutputDir>\<InstanceKey>\*.replay.json`.

### 3. Self-Host the Replay Archive (`replay-hub`)
```bash
# On your web server (default loopback 127.0.0.1:8895, behind Nginx/Caddy)
cd replay-hub
cp config.hub.example.json config.hub.json
# Edit ingest_secret, admin_token, allowed_origins, retention_days (default 30)
python3 replay_hub.py --config config.hub.json

# Inspect backend & connected game-server recorder health
python3 replay_health.py --config config.hub.json

# On each game host
cp config.uploader.example.json config.uploader.json
# Edit hub_url, ingest_secret, and watch_dirs
python3 replay_uploader.py --config config.uploader.json
```
Run the automated end-to-end backend test suite:
```bash
python3 replay-hub/test_replay_hub.py
```

---

## Building DLLs From Source

Both DLLs target **32-bit x86 Windows** (`x86-windows.win7-gnu`) using [Zig](https://ziglang.org/download/) (`0.13+`) or Python `ziglang` (`pip install ziglang`):

```powershell
# Build server/SP recorder (msimg32.dll)
powershell -ExecutionPolicy Bypass -File recorder-dll/src/build.ps1

# Build map geometry scanner (winmm.dll)
powershell -ExecutionPolicy Bypass -File scanner-dll/src/build.ps1
```

---

## Feedback & Support

If you encounter any issues or bugs, please send feedback to [support@swat4.cn](mailto:support@swat4.cn) — and please attach any supporting files (such as screenshots, `.replay.json(.gz)` / `.scan.json` files, logs, or reproduction steps) if available.

---

## License

Released under the [MIT License](LICENSE).
