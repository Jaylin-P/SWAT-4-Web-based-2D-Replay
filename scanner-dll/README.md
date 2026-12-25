# SWAT 4 3D Map Geometry Scanner (`scanner-dll` / `winmm.dll`)

A standalone 32-bit x86 C++17 proxy DLL (`winmm.dll`) that scans live SWAT 4 maps inside the game engine using UE2 collision traces, outputting compact 2D LiDAR geometry files (`*.scan.json`) for the web player and `blueprint-tools/build_blueprint.py`.

Coexists cleanly with `msimg32.dll` (`recorder-dll`), `ddraw.dll`, `dinput8.dll`, and `d3d9.dll`.

---

## Key Features

- **Real Engine Geometry**: Flood-fills all walkable floor cells (multi-floor & stair-aware), traces standing (`112 UU`) and crouched (`80 UU`) sightlines to separate **solid walls** from **low/see-through cover** (counters, desks, windows, vehicles), and captures all `SwatDoor` actors (width, yaw, double-door leaves, `DoorModels`, initial open/locked state) and tactical POIs.
- **Mega-Map Capable**: Supports up to **10,000,000 walkable cells** (`MaxCells=10000000`) with non-blocking Windows message pumping (prevents "Not Responding" freezes), live window title progress, and instant **`ESC`** abort.
- **Unattended Batch Scanning**: Press **`F8`** to automatically cycle through every map listed in `batch_maps.txt` and save each `<MapName>.scan.json` to `MapScans\`.

---

## Quick Start

1. Place `winmm.dll` and `Swat4MapScan.ini` in the game executable directory (`ContentExpansion\System\` for TSS/Mods, or `Content\System\` for Vanilla).
2. *(Optional)* Copy `batch_maps.example.txt` to `batch_maps.txt` in the same directory and list the maps you want to scan.
3. Launch SWAT 4 (Single-Player or local Listen Server) and load any map:
   - **`F7`**: Scan the current map immediately (`MapScans\<MapName>.scan.json`).
   - **`F8`**: Start / stop automated batch scanning using `batch_maps.txt`.
   - **`F11`**: Hot-reload `Swat4MapScan.ini`.
   - **`ESC`**: Abort an in-progress scan safely.
4. **Inspect & Convert**:
   - Drag & drop `*.scan.json` (or gzip-compressed `*.scan.json.gz`) directly into `../web-player/blueprint-tester.html` for batch QA, or into `../web-player/index.html`.
   - Optionally precompile into static SVG floorplans (`meta.json` + `floor_*.svg`) with:
     ```bash
     python3 ../blueprint-tools/build_blueprint.py MapScans/MP-FoodWall.scan.json -o blueprints --no-doors
     ```

---

## Building From Source

Requires 32-bit x86 cross-compilation via [Zig](https://ziglang.org/download/) (`0.13+`), Python `ziglang` (`pip install ziglang`), or MinGW32 (`i686-w64-mingw32-g++`):

```powershell
powershell -ExecutionPolicy Bypass -File .\src\build.ps1
```
