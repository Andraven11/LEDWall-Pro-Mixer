# ═══════════════════════════════════════════════════════════════════════════════
#  LEDWall Pro Mixer — Packaging Script (Windows)
#
#  Usage:
#    .\scripts\package.ps1                    # Full package (Release build + installer)
#    .\scripts\package.ps1 -SkipBuild         # Skip build, just package
#    .\scripts\package.ps1 -BuildType Debug   # Package Debug build
#
#  Requirements:
#    - CMake, Ninja on PATH
#    - MSVC 2022 BuildTools installed
#    - Qt 6.6.0 at C:\Qt\6.6.0\msvc2019_64
#    - InnoSetup 6 at default install path (optional, for installer)
#    - vc_redist.x64.exe in installer\redist\ (optional, for installer)
# ═══════════════════════════════════════════════════════════════════════════════

param(
    [ValidateSet("Release", "Debug")]
    [string]$BuildType = "Release",

    [switch]$SkipBuild,

    [switch]$SkipInstaller,

    [string]$QtPath = "C:\Qt\6.6.0\msvc2019_64"
)

$ErrorActionPreference = "Stop"
$ProjectRoot = (Resolve-Path "$PSScriptRoot\..").Path

Write-Host "======================================================" -ForegroundColor Cyan
Write-Host "  LEDWall Pro Mixer — Packaging Script" -ForegroundColor Cyan
Write-Host "  Build Type : $BuildType" -ForegroundColor Cyan
Write-Host "  Project    : $ProjectRoot" -ForegroundColor Cyan
Write-Host "======================================================" -ForegroundColor Cyan
Write-Host ""

# ── Paths ────────────────────────────────────────────────────────────────────
$BuildDir    = Join-Path $ProjectRoot ("build_" + $BuildType.ToLower())
$PackageDir  = Join-Path $ProjectRoot "package"
$ExeName     = "LEDWallProMixer.exe"
$FFmpegDir   = Join-Path $ProjectRoot "third_party\ffmpeg\ffmpeg-master-latest-win64-gpl-shared\bin"
$InstallerDir = Join-Path $ProjectRoot "installer"

# ── MSVC Environment ────────────────────────────────────────────────────────
$VcVarsAll = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
if (-not (Test-Path $VcVarsAll)) {
    $VcVarsAll = "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat"
}
if (-not (Test-Path $VcVarsAll)) {
    Write-Host "ERROR: Cannot find vcvarsall.bat. Install MSVC 2022 BuildTools." -ForegroundColor Red
    exit 1
}

# ── Qt Environment ──────────────────────────────────────────────────────────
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
#  Step 1: Build
# ═══════════════════════════════════════════════════════════════════════════════
if (-not $SkipBuild) {
    Write-Host "[1/5] Building $BuildType..." -ForegroundColor Yellow

    # Configure
    $configCmd = "call `"$VcVarsAll`" x64 >nul 2>&1 && cmake -B `"$BuildDir`" -G Ninja -DCMAKE_BUILD_TYPE=$BuildType -DENABLE_FFMPEG=ON -DCMAKE_PREFIX_PATH=`"$QtPath`""
    cmd /c $configCmd
    if ($LASTEXITCODE -ne 0) {
        Write-Host "ERROR: CMake configure failed!" -ForegroundColor Red
        exit 1
    }

    # Build
    $buildCmd = "call `"$VcVarsAll`" x64 >nul 2>&1 && cmake --build `"$BuildDir`" --config $BuildType --parallel 8"
    cmd /c $buildCmd
    if ($LASTEXITCODE -ne 0) {
        Write-Host "ERROR: Build failed!" -ForegroundColor Red
        exit 1
    }

    Write-Host "  Build OK" -ForegroundColor Green
} else {
    Write-Host "[1/5] Skipping build (--SkipBuild)" -ForegroundColor DarkGray
    if (-not (Test-Path (Join-Path $BuildDir $ExeName))) {
        Write-Host "ERROR: $ExeName not found in $BuildDir. Run without -SkipBuild first." -ForegroundColor Red
        exit 1
    }
}

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 2: Collect files into package directory
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[2/5] Collecting files into $PackageDir..." -ForegroundColor Yellow

# Clean and recreate package directory
if (Test-Path $PackageDir) {
    Remove-Item $PackageDir -Recurse -Force
}
New-Item -ItemType Directory -Path $PackageDir -Force | Out-Null

# Copy executable
Copy-Item (Join-Path $BuildDir $ExeName) $PackageDir
Write-Host "  Copied $ExeName" -ForegroundColor DarkGray

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 3: Deploy Qt DLLs
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[3/5] Running windeployqt..." -ForegroundColor Yellow

$deployFlags = @("--dir", $PackageDir, "--no-translations", "--no-system-d3d-compiler")
if ($BuildType -eq "Debug") {
    $deployFlags += "--debug"
} else {
    $deployFlags += "--release"
}
$deployFlags += (Join-Path $BuildDir $ExeName)
& $WinDeployQt @deployFlags

if ($LASTEXITCODE -ne 0) {
    Write-Host "ERROR: windeployqt failed!" -ForegroundColor Red
    exit 1
}
Write-Host "  Qt DLLs deployed" -ForegroundColor Green

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 4: Copy additional files
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host "[4/5] Copying additional files..." -ForegroundColor Yellow

# FFmpeg DLLs
if (Test-Path $FFmpegDir) {
    $ffmpegDlls = Get-ChildItem $FFmpegDir -Filter "*.dll"
    foreach ($dll in $ffmpegDlls) {
        Copy-Item $dll.FullName $PackageDir
        Write-Host "  FFmpeg: $($dll.Name)" -ForegroundColor DarkGray
    }
} else {
    Write-Host "  WARNING: FFmpeg directory not found at $FFmpegDir" -ForegroundColor DarkYellow
}

# Config files
$configDst = Join-Path $PackageDir "config"
New-Item -ItemType Directory -Path $configDst -Force | Out-Null
$configSrc = Join-Path $ProjectRoot "config"
if (Test-Path $configSrc) {
    Copy-Item (Join-Path $configSrc "*.json") $configDst -ErrorAction SilentlyContinue
    Write-Host "  Config files copied" -ForegroundColor DarkGray
}

# Resources
$resDst = Join-Path $PackageDir "resources\icons"
New-Item -ItemType Directory -Path $resDst -Force | Out-Null
$resSrc = Join-Path $ProjectRoot "resources\icons"
if (Test-Path $resSrc) {
    Copy-Item "$resSrc\*" $resDst -ErrorAction SilentlyContinue
    Write-Host "  Resources copied" -ForegroundColor DarkGray
}

# VC++ Redistributable (copy to installer\redist if found)
$vcRedistPath = Join-Path $InstallerDir "redist\vc_redist.x64.exe"
if (-not (Test-Path $vcRedistPath)) {
    Write-Host "  NOTE: vc_redist.x64.exe not found in installer\redist\" -ForegroundColor DarkYellow
    Write-Host "         Download from: https://aka.ms/vs/17/release/vc_redist.x64.exe" -ForegroundColor DarkYellow
}

Write-Host "  Additional files done" -ForegroundColor Green

# ═══════════════════════════════════════════════════════════════════════════════
#  Step 5: Build Installer (InnoSetup)
# ═══════════════════════════════════════════════════════════════════════════════
if (-not $SkipInstaller) {
    Write-Host "[5/5] Building installer..." -ForegroundColor Yellow

    # Find InnoSetup compiler
    $ISSCPaths = @(
        "C:\Program Files (x86)\Inno Setup 6\ISCC.exe",
        "C:\Program Files\Inno Setup 6\ISCC.exe",
        "${env:LOCALAPPDATA}\Programs\Inno Setup 6\ISCC.exe"
    )
    $ISCC = $null
    foreach ($p in $ISSCPaths) {
        if (Test-Path $p) {
            $ISCC = $p
            break
        }
    }

    $ISSFile = Join-Path $InstallerDir "LEDWallProMixer.iss"
    if ($ISCC -and (Test-Path $ISSFile)) {
        & $ISCC $ISSFile
        if ($LASTEXITCODE -eq 0) {
            $OutputExe = Join-Path $InstallerDir "Output\LEDWallProMixer-Setup-1.0.0.exe"
            if (Test-Path $OutputExe) {
                $sizeMB = [math]::Round((Get-Item $OutputExe).Length / 1MB, 1)
                Write-Host "  Installer created: $OutputExe ($sizeMB MB)" -ForegroundColor Green
            }
        } else {
            Write-Host "  ERROR: InnoSetup compilation failed!" -ForegroundColor Red
            exit 1
        }
    } else {
        if (-not $ISCC) {
            Write-Host "  WARNING: InnoSetup 6 not found. Skipping installer." -ForegroundColor DarkYellow
            Write-Host "           Install from: https://jrsoftware.org/isdl.php" -ForegroundColor DarkYellow
        }
        if (-not (Test-Path $ISSFile)) {
            Write-Host "  WARNING: $ISSFile not found. Skipping installer." -ForegroundColor DarkYellow
        }
    }
} else {
    Write-Host "[5/5] Skipping installer (--SkipInstaller)" -ForegroundColor DarkGray
}

# ═══════════════════════════════════════════════════════════════════════════════
#  Summary
# ═══════════════════════════════════════════════════════════════════════════════
Write-Host ""
Write-Host "======================================================" -ForegroundColor Cyan
Write-Host "  Packaging complete!" -ForegroundColor Green
Write-Host ""

# Count files
$fileCount = (Get-ChildItem $PackageDir -Recurse -File).Count
$totalSize = [math]::Round((Get-ChildItem $PackageDir -Recurse -File | Measure-Object -Property Length -Sum).Sum / 1MB, 1)

Write-Host "  Package dir : $PackageDir" -ForegroundColor Cyan
Write-Host "  Files       : $fileCount" -ForegroundColor Cyan
Write-Host "  Total size  : $totalSize MB" -ForegroundColor Cyan
Write-Host "======================================================" -ForegroundColor Cyan
