# ═══════════════════════════════════════════════════════════════════════════════
#  LEDWall Pro Mixer — One-Click Test Package (Windows)
#
#  Creates a self-contained folder + ZIP from the current Debug build.
#  Just copy the ZIP to another Windows 10/11 x64 PC, extract, and run.
#
#  Usage (from project root):
#    .\scripts\create_test_package.ps1           # Package current Debug build
#    .\scripts\create_test_package.ps1 -Rebuild  # Rebuild first, then package
#
#  What it does:
#    1. (Optional) Rebuilds the Debug build
#    2. Copies LEDWallProMixer.exe to dist\
#    3. Runs windeployqt to collect all Qt DLLs & plugins
#    4. Copies FFmpeg DLLs
#    5. Copies VC++ runtime DLLs (from your build tools)
#    6. Copies config, resources, translations
#    7. Creates a portable.marker for local-config mode
#    8. Creates a ZIP archive ready to share
#
#  On the target PC:
#    - Extract ZIP anywhere
#    - If VC++ Redist 2022 isn't installed, run vc_redist.x64.exe from the ZIP
#      or download from: https://aka.ms/vs/17/release/vc_redist.x64.exe
#    - Double-click LEDWallProMixer.exe
#
#  Requirements on THIS PC:
#    - CMake, Ninja on PATH
#    - MSVC 2022 BuildTools installed
#    - Qt 6.6.0 at C:\Qt\6.6.0\msvc2019_64
#    - Existing Debug build in build\ (unless -Rebuild is used)
# ═══════════════════════════════════════════════════════════════════════════════

[CmdletBinding()]
param(
    [switch]$Rebuild,
    [string]$QtPath = "C:\Qt\6.6.0\msvc2019_64"
)

$ErrorActionPreference = "Stop"
$ProjectRoot = (Resolve-Path "$PSScriptRoot\..").Path
Set-Location $ProjectRoot

# ── Read version from CMakeLists.txt ─────────────────────────────────────────
$versionLine = Select-String -Path "$ProjectRoot\CMakeLists.txt" `
    -Pattern 'project\(.*VERSION\s+([\d.]+)' | Select-Object -First 1
if ($versionLine -and $versionLine.Matches[0].Groups[1].Value) {
    $Version = $versionLine.Matches[0].Groups[1].Value
} else {
    $Version = "0.0.0"
}

$BuildDir    = Join-Path $ProjectRoot "build"
$ExeName     = "LEDWallProMixer.exe"
$ExePath     = Join-Path $BuildDir $ExeName
$FFmpegBin   = Join-Path $ProjectRoot "third_party\ffmpeg\ffmpeg-master-latest-win64-gpl-shared\bin"
$DistDir     = Join-Path $ProjectRoot "dist"
$PackageName = "LEDWallProMixer-$Version-debug-win64"
$PackageDir  = Join-Path $DistDir $PackageName

Write-Host ""
Write-Host "=====================================================" -ForegroundColor Cyan
Write-Host "  LEDWall Pro Mixer — Test Package Builder" -ForegroundColor Cyan
Write-Host "  Version  : $Version (Debug)" -ForegroundColor Cyan
Write-Host "  Output   : dist\$PackageName\" -ForegroundColor Cyan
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
    Write-Host "ERROR: windeployqt not found at $WinDeployQt" -ForegroundColor Red
    exit 1
}

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 1 — Build (optional)
# ═══════════════════════════════════════════════════════════════════════════════
if ($Rebuild) {
    Write-Host "[1/7] Rebuilding Debug..." -ForegroundColor Yellow
    $configCmd = "call `"$VcVarsAll`" x64 >nul 2>&1 && cmake -B `"$BuildDir`" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DENABLE_FFMPEG=ON -DCMAKE_PREFIX_PATH=`"$QtPath`""
    cmd /c $configCmd
    if ($LASTEXITCODE -ne 0) { Write-Host "ERROR: CMake configure failed!" -ForegroundColor Red; exit 1 }

    $buildCmd = "call `"$VcVarsAll`" x64 >nul 2>&1 && cmake --build `"$BuildDir`" --config Debug --parallel $env:NUMBER_OF_PROCESSORS"
    cmd /c $buildCmd
    if ($LASTEXITCODE -ne 0) { Write-Host "ERROR: Build failed!" -ForegroundColor Red; exit 1 }
    Write-Host "  Build OK" -ForegroundColor Green
} else {
    Write-Host "[1/7] Using existing build in build\" -ForegroundColor DarkGray
    if (-not (Test-Path $ExePath)) {
        Write-Host "ERROR: $ExeName not found in $BuildDir" -ForegroundColor Red
        Write-Host "       Run with -Rebuild, or build manually first." -ForegroundColor Red
        exit 1
    }
}

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 2 — Create clean package directory
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[2/7] Creating package directory..." -ForegroundColor Yellow
if (Test-Path $PackageDir) { Remove-Item $PackageDir -Recurse -Force }
New-Item -ItemType Directory -Path $PackageDir -Force | Out-Null

Copy-Item $ExePath $PackageDir
Write-Host "  $ExeName" -ForegroundColor DarkGray

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 3 — Deploy Qt DLLs & plugins via windeployqt
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[3/7] Running windeployqt..." -ForegroundColor Yellow

& $WinDeployQt --dir $PackageDir --debug --no-system-d3d-compiler $ExePath
if ($LASTEXITCODE -ne 0) {
    Write-Host "ERROR: windeployqt failed!" -ForegroundColor Red
    exit 1
}
Write-Host "  Qt DLLs + plugins deployed" -ForegroundColor Green

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 4 — Copy FFmpeg DLLs
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[4/7] Copying FFmpeg DLLs..." -ForegroundColor Yellow

if (Test-Path $FFmpegBin) {
    $ffDlls = Get-ChildItem $FFmpegBin -Filter "*.dll"
    foreach ($dll in $ffDlls) {
        Copy-Item $dll.FullName $PackageDir
        Write-Host "  $($dll.Name)" -ForegroundColor DarkGray
    }
    Write-Host "  $($ffDlls.Count) FFmpeg DLLs copied" -ForegroundColor Green
} else {
    Write-Host "  WARNING: FFmpeg not found at $FFmpegBin" -ForegroundColor DarkYellow
}

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 5 — Copy VC++ Runtime DLLs (Debug CRT)
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[5/7] Copying VC++ runtime DLLs..." -ForegroundColor Yellow

# windeployqt should have copied most, but let's ensure the debug CRTs are there
$vcRedistDlls = @(
    "concrt140d.dll", "msvcp140d.dll", "msvcp140_1d.dll", "msvcp140_2d.dll",
    "msvcp140d_atomic_wait.dll", "msvcp140d_codecvt_ids.dll",
    "vcruntime140d.dll", "vcruntime140_1d.dll", "vcruntime140_threadsd.dll",
    "vccorlib140d.dll", "ucrtbased.dll"
)

$copied = 0
foreach ($dllName in $vcRedistDlls) {
    # Check if already copied by windeployqt
    if (Test-Path (Join-Path $PackageDir $dllName)) { continue }

    # Search in known MSVC and Windows SDK directories
    $found = Get-ChildItem -Path "C:\Program Files (x86)\Microsoft Visual Studio\2022" `
        -Filter $dllName -Recurse -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match 'x64' } |
        Select-Object -First 1

    if (-not $found) {
        $found = Get-ChildItem -Path "C:\Windows\System32" -Filter $dllName `
            -ErrorAction SilentlyContinue | Select-Object -First 1
    }

    if ($found) {
        Copy-Item $found.FullName $PackageDir
        Write-Host "  $dllName" -ForegroundColor DarkGray
        $copied++
    }
}

# Also try to include vc_redist.x64.exe for the target PC
$vcRedistExe = Join-Path $ProjectRoot "installer\redist\vc_redist.x64.exe"
if (Test-Path $vcRedistExe) {
    Copy-Item $vcRedistExe $PackageDir
    Write-Host "  vc_redist.x64.exe (installer)" -ForegroundColor DarkGray
} else {
    Write-Host "  NOTE: vc_redist.x64.exe not included." -ForegroundColor DarkYellow
    Write-Host "        Target PC needs VC++ Redist 2022 installed." -ForegroundColor DarkYellow
    Write-Host "        Download: https://aka.ms/vs/17/release/vc_redist.x64.exe" -ForegroundColor DarkYellow
}

Write-Host "  VC++ runtime OK" -ForegroundColor Green

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 6 — Copy config, resources, translations
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[6/7] Copying config, resources, translations..." -ForegroundColor Yellow

# Config files
$cfgDst = Join-Path $PackageDir "config"
New-Item -ItemType Directory -Path $cfgDst -Force | Out-Null
if (Test-Path "$ProjectRoot\config\default.json") {
    Copy-Item "$ProjectRoot\config\default.json" $cfgDst
    Write-Host "  config\default.json" -ForegroundColor DarkGray
}
if (Test-Path "$ProjectRoot\config\debug.json") {
    Copy-Item "$ProjectRoot\config\debug.json" $cfgDst
    Write-Host "  config\debug.json" -ForegroundColor DarkGray
}

# MIDI profiles
$midiSrc = Join-Path $ProjectRoot "config\midi_profiles"
if (Test-Path $midiSrc) {
    $midiDst = Join-Path $cfgDst "midi_profiles"
    New-Item -ItemType Directory -Path $midiDst -Force | Out-Null
    Copy-Item "$midiSrc\*" $midiDst -ErrorAction SilentlyContinue
    Write-Host "  config\midi_profiles\" -ForegroundColor DarkGray
}

# Resources (icons)
$iconsSrc = Join-Path $ProjectRoot "resources\icons"
if (Test-Path $iconsSrc) {
    $iconsDst = Join-Path $PackageDir "resources\icons"
    New-Item -ItemType Directory -Path $iconsDst -Force | Out-Null
    Copy-Item "$iconsSrc\*" $iconsDst -Recurse -ErrorAction SilentlyContinue
    Write-Host "  resources\icons\" -ForegroundColor DarkGray
}

# Translations (from build dir)
$transSrc = Join-Path $BuildDir "translations"
if (Test-Path $transSrc) {
    $transDst = Join-Path $PackageDir "translations"
    New-Item -ItemType Directory -Path $transDst -Force | Out-Null
    Copy-Item "$transSrc\*" $transDst -Recurse -ErrorAction SilentlyContinue
    $qmCount = (Get-ChildItem $transDst -Filter "*.qm" -ErrorAction SilentlyContinue).Count
    Write-Host "  translations\ ($qmCount .qm files)" -ForegroundColor DarkGray
}

# Portable marker — tells the app to use local config directory
$markerPath = Join-Path $PackageDir "portable.marker"
$dateNow = Get-Date -Format 'yyyy-MM-dd HH:mm'
$markerContent = @"
# LEDWall Pro Mixer - Portable Mode
# This file signals the application to store all settings,
# projects, and cache in the application directory instead of %APPDATA%.
# Delete this file to use installed-mode paths.
version=$Version
build=Debug
date=$dateNow
"@
Set-Content -Path $markerPath -Value $markerContent
Write-Host "  portable.marker" -ForegroundColor DarkGray

# README for the tester
$readmePath = Join-Path $PackageDir "LEGGIMI.txt"
Set-Content -Path $readmePath -Encoding UTF8 -Value @"
╔═══════════════════════════════════════════════════════════════╗
║  LEDWall Pro Mixer v$Version — Test Build (Debug)              ║
╚═══════════════════════════════════════════════════════════════╝

REQUISITI:
  - Windows 10/11 (64-bit)
  - GPU con supporto OpenGL 3.3+
  - Visual C++ Redistributable 2022
    Se non installato, scaricalo da:
    https://aka.ms/vs/17/release/vc_redist.x64.exe

COME AVVIARE:
  1. Estrai questa cartella dove preferisci
  2. Doppio clic su LEDWallProMixer.exe
  3. Per aggiungere un input: File > Add Input (Ctrl+I)
     oppure trascina file video/audio/immagine nella finestra

FUNZIONALITA' PRINCIPALI:
  - Import video (MP4, MKV, MOV, AVI, etc.)
  - Import immagini (PNG, JPG, BMP, TIFF, EXR, etc.)
  - Import audio (MP3, WAV, FLAC, AAC, etc.)
  - Preview e Program monitor con transizioni
  - Mixer audio integrato
  - Effetti video in tempo reale
  - Scene manager con layers
  - Keyframe animation
  - Recording e streaming
  - Supporto NDI (richiede NDI Runtime)
  - Supporto MIDI/HID controller

NOTE:
  - Questa e' una build di DEBUG (piu' lenta, con log dettagliati)
  - Le impostazioni vengono salvate nella cartella config\
  - Per segnalare problemi, includi i log dalla console

════════════════════════════════════════════════════════════════
"@
Write-Host "  LEGGIMI.txt" -ForegroundColor DarkGray

Write-Host "  Config & resources OK" -ForegroundColor Green

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 7 — Create ZIP archive
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[7/7] Creating ZIP archive..." -ForegroundColor Yellow

$zipPath = Join-Path $DistDir "$PackageName.zip"
if (Test-Path $zipPath) { Remove-Item $zipPath -Force }

Compress-Archive -Path "$PackageDir\*" -DestinationPath $zipPath -CompressionLevel Optimal
$sizeMB = [math]::Round((Get-Item $zipPath).Length / 1MB, 1)
Write-Host "  $zipPath ($sizeMB MB)" -ForegroundColor Green

# ═══════════════════════════════════════════════════════════════════════════════
#  Summary
# ═══════════════════════════════════════════════════════════════════════════════
$fileCount = (Get-ChildItem $PackageDir -Recurse -File).Count
$totalSize = [math]::Round((Get-ChildItem $PackageDir -Recurse -File |
    Measure-Object -Property Length -Sum).Sum / 1MB, 1)

Write-Host ""
Write-Host "=====================================================" -ForegroundColor Cyan
Write-Host "  Test package pronto!" -ForegroundColor Green
Write-Host ""
Write-Host "  Cartella : dist\$PackageName\" -ForegroundColor Cyan
Write-Host "  ZIP      : dist\$PackageName.zip" -ForegroundColor Cyan
Write-Host "  File     : $fileCount" -ForegroundColor Cyan
Write-Host "  Dimensione: $totalSize MB (cartella), $sizeMB MB (ZIP)" -ForegroundColor Cyan
Write-Host ""
Write-Host "  Per testare su un altro PC:" -ForegroundColor White
Write-Host "    1. Copia il file ZIP sul PC" -ForegroundColor White
Write-Host "    2. Estrai in qualsiasi cartella" -ForegroundColor White
Write-Host "    3. Installa VC++ Redist 2022 se necessario" -ForegroundColor White
Write-Host "    4. Esegui LEDWallProMixer.exe" -ForegroundColor White
Write-Host "=====================================================" -ForegroundColor Cyan
Write-Host ""
