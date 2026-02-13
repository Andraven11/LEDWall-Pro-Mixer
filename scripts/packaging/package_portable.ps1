# ═══════════════════════════════════════════════════════════════════════════════
#  LEDWall Pro Mixer — Portable Build Script (Windows)
#
#  Creates a self-contained folder (ZIP) with no registry or installer needed.
#  Includes: executable, Qt DLLs, FFmpeg DLLs, config, resources, portable marker.
#
#  Usage:
#    .\scripts\package_portable.ps1                       # Release portable build
#    .\scripts\package_portable.ps1 -BuildType Debug      # Debug build
#    .\scripts\package_portable.ps1 -SkipBuild            # Package existing build
#    .\scripts\package_portable.ps1 -NoZip                # Folder only, no .zip
#
#  Output:
#    dist\LEDWallProMixer-<version>-win64-portable\       (folder)
#    dist\LEDWallProMixer-<version>-win64-portable.zip    (archive)
#
#  Requirements:
#    - CMake ≥ 3.25, Ninja on PATH
#    - MSVC 2022 BuildTools
#    - Qt 6.6.0 at C:\Qt\6.6.0\msvc2019_64 (or specify -QtPath)
#    - FFmpeg in third_party\ffmpeg\ffmpeg-master-latest-win64-gpl-shared
# ═══════════════════════════════════════════════════════════════════════════════

[CmdletBinding()]
param(
    [ValidateSet("Release", "Debug")]
    [string]$BuildType = "Release",

    [switch]$SkipBuild,

    [switch]$NoZip,

    [string]$QtPath = "C:\Qt\6.6.0\msvc2019_64"
)

$ErrorActionPreference = "Stop"
$ProjectRoot = (Resolve-Path "$PSScriptRoot\..").Path
Set-Location $ProjectRoot

# ── Read version from CMakeLists.txt ─────────────────────────────────────────
$versionLine = Select-String -Path "$ProjectRoot\CMakeLists.txt" -Pattern 'project\(.*VERSION\s+([\d.]+)' |
    Select-Object -First 1
if ($versionLine -and $versionLine.Matches[0].Groups[1].Value) {
    $Version = $versionLine.Matches[0].Groups[1].Value
} else {
    $Version = "0.0.0"
}

$PortableName = "LEDWallProMixer-$Version-win64-portable"
$DistDir      = Join-Path $ProjectRoot "dist"
$PortableDir  = Join-Path $DistDir $PortableName
$BuildDir     = Join-Path $ProjectRoot ("build_" + $BuildType.ToLower())
$ExeName      = "LEDWallProMixer.exe"
$FFmpegDir    = Join-Path $ProjectRoot "third_party\ffmpeg\ffmpeg-master-latest-win64-gpl-shared\bin"

Write-Host ""
Write-Host "=====================================================" -ForegroundColor Cyan
Write-Host "  LEDWall Pro Mixer — Portable Build" -ForegroundColor Cyan
Write-Host "  Version    : $Version" -ForegroundColor Cyan
Write-Host "  Build Type : $BuildType" -ForegroundColor Cyan
Write-Host "  Output     : $PortableDir" -ForegroundColor Cyan
Write-Host "=====================================================" -ForegroundColor Cyan
Write-Host ""

# ── Locate MSVC ──────────────────────────────────────────────────────────────
$VcVarsAll = $null
$vcPaths = @(
    "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat",
    "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat",
    "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvarsall.bat",
    "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
)
foreach ($p in $vcPaths) {
    if (Test-Path $p) { $VcVarsAll = $p; break }
}
if (-not $VcVarsAll) {
    Write-Host "ERROR: Cannot find vcvarsall.bat. Install MSVC 2022." -ForegroundColor Red
    exit 1
}

# ── Validate Qt ──────────────────────────────────────────────────────────────
if (-not (Test-Path $QtPath)) {
    Write-Host "ERROR: Qt not found at $QtPath" -ForegroundColor Red
    exit 1
}
$WinDeployQt = Join-Path $QtPath "bin\windeployqt.exe"
if (-not (Test-Path $WinDeployQt)) {
    Write-Host "ERROR: windeployqt not found." -ForegroundColor Red
    exit 1
}

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 1 — Build
# ═══════════════════════════════════════════════════════════════════════════════
if (-not $SkipBuild) {
    Write-Host "[1/6] Building $BuildType..." -ForegroundColor Yellow

    $configCmd = "call `"$VcVarsAll`" x64 >nul 2>&1 && cmake -B `"$BuildDir`" -G Ninja -DCMAKE_BUILD_TYPE=$BuildType -DENABLE_FFMPEG=ON -DBUILD_TESTS=OFF -DCMAKE_PREFIX_PATH=`"$QtPath`""
    cmd /c $configCmd
    if ($LASTEXITCODE -ne 0) { Write-Host "ERROR: CMake configure failed!" -ForegroundColor Red; exit 1 }

    $buildCmd = "call `"$VcVarsAll`" x64 >nul 2>&1 && cmake --build `"$BuildDir`" --config $BuildType --parallel $env:NUMBER_OF_PROCESSORS"
    cmd /c $buildCmd
    if ($LASTEXITCODE -ne 0) { Write-Host "ERROR: Build failed!" -ForegroundColor Red; exit 1 }

    Write-Host "  Build OK" -ForegroundColor Green
} else {
    Write-Host "[1/6] Skipping build (-SkipBuild)" -ForegroundColor DarkGray
    if (-not (Test-Path (Join-Path $BuildDir $ExeName))) {
        Write-Host "ERROR: $ExeName not found in $BuildDir. Run without -SkipBuild." -ForegroundColor Red
        exit 1
    }
}

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 2 — Create clean portable directory
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[2/6] Creating portable directory..." -ForegroundColor Yellow

if (Test-Path $PortableDir) { Remove-Item $PortableDir -Recurse -Force }
New-Item -ItemType Directory -Path $PortableDir -Force | Out-Null

# Copy executable
Copy-Item (Join-Path $BuildDir $ExeName) $PortableDir
Write-Host "  $ExeName" -ForegroundColor DarkGray

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 3 — Deploy Qt DLLs via windeployqt
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[3/6] Running windeployqt..." -ForegroundColor Yellow

$deployFlags = @("--dir", $PortableDir)
if ($BuildType -eq "Debug") { $deployFlags += "--debug" } else { $deployFlags += "--release" }
$deployFlags += @("--no-system-d3d-compiler", (Join-Path $BuildDir $ExeName))
& $WinDeployQt @deployFlags
if ($LASTEXITCODE -ne 0) { Write-Host "ERROR: windeployqt failed!" -ForegroundColor Red; exit 1 }
Write-Host "  Qt DLLs OK" -ForegroundColor Green

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 4 — Copy FFmpeg DLLs
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[4/6] Copying FFmpeg DLLs..." -ForegroundColor Yellow

if (Test-Path $FFmpegDir) {
    Get-ChildItem $FFmpegDir -Filter "*.dll" | ForEach-Object {
        Copy-Item $_.FullName $PortableDir
        Write-Host "  $($_.Name)" -ForegroundColor DarkGray
    }
} else {
    Write-Host "  WARNING: FFmpeg not found at $FFmpegDir" -ForegroundColor DarkYellow
}

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 5 — Copy config, resources, and portable marker
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[5/6] Copying config & resources..." -ForegroundColor Yellow

# Config files (JSON only, excluding midi_profiles subfolder for now)
$configDst = Join-Path $PortableDir "config"
New-Item -ItemType Directory -Path $configDst -Force | Out-Null
Copy-Item "$ProjectRoot\config\default.json" $configDst -ErrorAction SilentlyContinue

# MIDI profiles (if any)
$midiSrc = Join-Path $ProjectRoot "config\midi_profiles"
if (Test-Path $midiSrc) {
    $midiDst = Join-Path $configDst "midi_profiles"
    New-Item -ItemType Directory -Path $midiDst -Force | Out-Null
    Copy-Item "$midiSrc\*" $midiDst -ErrorAction SilentlyContinue
}

# Resources (icons)
$iconsSrc = Join-Path $ProjectRoot "resources\icons"
if (Test-Path $iconsSrc) {
    $iconsDst = Join-Path $PortableDir "resources\icons"
    New-Item -ItemType Directory -Path $iconsDst -Force | Out-Null
    Copy-Item "$iconsSrc\*" $iconsDst -ErrorAction SilentlyContinue
    Write-Host "  Icons copied" -ForegroundColor DarkGray
}

# Portable marker — tells the app to use local config (no %APPDATA%)
$markerPath = Join-Path $PortableDir "portable.marker"
Set-Content -Path $markerPath -Value @"
# LEDWall Pro Mixer — Portable Mode
#
# This file signals the application to store all settings,
# projects, and cache in the application directory instead
# of %APPDATA%.  Delete this file to switch to installed mode.
version=$Version
"@
Write-Host "  portable.marker created" -ForegroundColor DarkGray

# README for portable users
$readmePath = Join-Path $PortableDir "README-PORTABLE.txt"
Set-Content -Path $readmePath -Value @"
LEDWall Pro Mixer v$Version — Portable Build
==============================================

This is a self-contained portable build.  No installation required.

Getting started:
  1. Run LEDWallProMixer.exe
  2. Settings are stored in this folder (config\)
  3. To move to another PC, copy the entire folder

Notes:
  - Requires Windows 10/11 x64
  - Requires VC++ Redistributable 2022 (download: https://aka.ms/vs/17/release/vc_redist.x64.exe)
  - GPU: OpenGL 3.3+ capable
  - Delete portable.marker to use %APPDATA% for settings instead
"@

Write-Host "  Config & docs OK" -ForegroundColor Green

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 6 — Create ZIP archive
# ═══════════════════════════════════════════════════════════════════════════════
if (-not $NoZip) {
    Write-Host "[6/6] Creating ZIP archive..." -ForegroundColor Yellow

    $zipPath = Join-Path $DistDir "$PortableName.zip"
    if (Test-Path $zipPath) { Remove-Item $zipPath -Force }

    Compress-Archive -Path $PortableDir -DestinationPath $zipPath -CompressionLevel Optimal
    $sizeMB = [math]::Round((Get-Item $zipPath).Length / 1MB, 1)
    Write-Host "  Archive: $zipPath ($sizeMB MB)" -ForegroundColor Green
} else {
    Write-Host "[6/6] Skipping ZIP (-NoZip)" -ForegroundColor DarkGray
}

# ═══════════════════════════════════════════════════════════════════════════════
#  Summary
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host ""
Write-Host "=====================================================" -ForegroundColor Cyan
Write-Host "  Portable build complete!" -ForegroundColor Green
Write-Host ""

$fileCount = (Get-ChildItem $PortableDir -Recurse -File).Count
$totalSize = [math]::Round((Get-ChildItem $PortableDir -Recurse -File |
    Measure-Object -Property Length -Sum).Sum / 1MB, 1)

Write-Host "  Folder    : $PortableDir" -ForegroundColor Cyan
Write-Host "  Files     : $fileCount" -ForegroundColor Cyan
Write-Host "  Size      : $totalSize MB" -ForegroundColor Cyan
if (-not $NoZip) {
    Write-Host "  ZIP       : $zipPath" -ForegroundColor Cyan
}
Write-Host "=====================================================" -ForegroundColor Cyan
Write-Host ""
