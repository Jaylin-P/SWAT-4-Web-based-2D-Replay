# Build script for Swat4ReplayRec (standalone 32-bit x86 Windows msimg32.dll replay recorder)
# Coexists cleanly with ddraw.dll, dinput8.dll, d3d9.dll, and winmm.dll (Swat4MapScan).
# Supports: PATH zig, Python ziglang (`pip install ziglang`), or bundled portable zig.
param(
    [string]$PythonExe = "",
    [string]$ZigCmd = "",
    [string]$OutDll = ""
)
$ErrorActionPreference = "Stop"
$srcDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$outDir = Split-Path -Parent $srcDir
$dllOut = if ($OutDll) { $OutDll } else { Join-Path $outDir "msimg32.dll" }

$commonSources = @(
    (Join-Path $srcDir "msimg32.def"),
    (Join-Path $srcDir "config.cpp"),
    (Join-Path $srcDir "recorder_hook.cpp"),
    (Join-Path $srcDir "msimg32_proxy.cpp")
)

$zigArgs = @(
    "c++", "-target", "x86-windows.win7-gnu", "-mstackrealign", "-masm=intel",
    "-std=c++17", "-O2", "-fno-exceptions", "-fno-rtti",
    "-ffunction-sections", "-fdata-sections",
    "-Wall", "-Wextra", "-shared", "-s", "-Wl,--gc-sections"
) + $commonSources + @(
    "-o", $dllOut,
    "-luser32"
)

$localZig = Join-Path (Split-Path -Parent $outDir) "tools\zig\zig.exe"

if ($PythonExe) {
    Write-Host "Building with Python ziglang: $PythonExe"
    & $PythonExe -B -m ziglang @zigArgs
} elseif ($ZigCmd) {
    Write-Host "Building with Zig: $ZigCmd"
    & $ZigCmd @zigArgs
} elseif (Test-Path $localZig) {
    Write-Host "Building with bundled portable Zig: $localZig"
    & $localZig @zigArgs
} elseif (Get-Command "zig" -ErrorAction SilentlyContinue) {
    Write-Host "Building with PATH zig"
    & zig @zigArgs
} else {
    throw @"
No Zig compiler found in PATH.
Install Zig (https://ziglang.org/download/) or Python ziglang (`pip install ziglang`), then re-run:
  .\build.ps1 -ZigCmd "C:\path\to\zig.exe"
or:
  .\build.ps1 -PythonExe "C:\path\to\python.exe"
"@
}

if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE"
}
$dllFolder = Split-Path -Parent $dllOut
Remove-Item -Force -ErrorAction SilentlyContinue (Join-Path $dllFolder "*.lib"), (Join-Path $dllFolder "*.pdb"), (Join-Path $dllFolder "*.exp")
Write-Host "Built $dllOut successfully ($((Get-Item $dllOut).Length) bytes)"
