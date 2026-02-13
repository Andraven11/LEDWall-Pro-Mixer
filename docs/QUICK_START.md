# LEDWall Pro Mixer — Quick Start

> Guide to setting up the development environment and building the project.

---

## Prerequisites

### Windows (primary platform)

| Software | Version | Download |
|----------|---------|----------|
| **Visual Studio 2022** | 17.x (BuildTools or Community) | [visualstudio.com](https://visualstudio.com) |
| **CMake** | 3.25+ | [cmake.org](https://cmake.org/download/) |
| **Ninja** | latest | Included with VS 2022 or [github.com/ninja-build](https://github.com/ninja-build/ninja/releases) |
| **Qt 6.6+** | 6.6.x (MSVC 2022 64-bit) | [qt.io](https://www.qt.io/download-qt-installer) |
| **NVIDIA Driver** | 545+ | [nvidia.com](https://www.nvidia.com/drivers) |

**Required Qt modules** (select during Qt installation):
- Qt 6.6.x → MSVC 2019/2022 64-bit

**FFmpeg dev SDK** (already included in `third_party/ffmpeg/`):
- If not present, download from [github.com/BtbN/FFmpeg-Builds](https://github.com/BtbN/FFmpeg-Builds/releases) the `ffmpeg-master-latest-win64-gpl-shared` build
- Extract into `third_party/ffmpeg/`

**Visual Studio Workload** (if using MSVC):
- "Desktop development with C++"

### Linux (secondary platform)

```bash
# Build tools
sudo apt install build-essential cmake ninja-build pkg-config

# Qt6
sudo apt install qt6-base-dev qt6-opengl-dev

# FFmpeg (required since Phase 1)
sudo apt install libavcodec-dev libavformat-dev libavutil-dev libswscale-dev libswresample-dev

# GPU driver
sudo apt install nvidia-driver-545
```

---

## Environment Setup

### 1. Clone the Repository

```powershell
cd C:\Users\<username>\Desktop
git clone <repository-url> "R-Video Player"
cd "R-Video Player"
```

### 2. Verify Qt

Ensure Qt is discoverable by CMake. Options:

**Option A**: Set `CMAKE_PREFIX_PATH` (recommended):
```powershell
# In PowerShell, before cmake:
$env:CMAKE_PREFIX_PATH = "C:\Qt\6.6.0\msvc2019_64"
```

**Option B**: Pass directly to cmake:
```powershell
cmake -B build -G Ninja -DCMAKE_PREFIX_PATH="C:/Qt/6.6.0/msvc2019_64"
```

### 3. Open in VS Code

```powershell
code .
```

VS Code will recommend the required extensions. Install at least:
- **C/C++** (Microsoft)
- **CMake Tools** (Microsoft)
- **CMake** (twxs)

---

## Build

### From VS Code (recommended)

1. **Ctrl+Shift+B** → select "CMake Build Debug"
2. CMake configuration runs automatically
3. The executable will be at `build/LEDWallProMixer.exe`

### From Terminal

```powershell
# Configure (once) — requires VS2022 vcvarsall.bat x64
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DENABLE_FFMPEG=ON -DCMAKE_PREFIX_PATH=C:/Qt/6.6.0/msvc2019_64

# Build
cmake --build build --parallel 8

# Run
./build/LEDWallProMixer.exe --debug
```

### Release Build

```powershell
cmake -B build_release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build_release --parallel 8
```

### Clean

```powershell
# Remove build directories
Remove-Item -Recurse -Force build, build_release
```

---

## Running

### First Launch

```powershell
./build/LEDWallProMixer.exe --debug
```

The application will:
1. Initialize the logger (DEBUG level with `--debug` flag)
2. Detect system information (OS, CPU, GPU)
3. Set up OpenGL 3.3+ shared context
4. Initialize all managers (GPU, Video, Display, Audio, AI, etc.)
5. Create and show the main window

### CLI Options

| Flag | Description |
|------|-------------|
| `--debug` | Enable DEBUG-level logging |
| `-c <file>` / `--config <file>` | Custom configuration file path |
| `--help` | Show help |
| `--version` | Show version |

### What to Expect (v2.0.0)

The application currently supports:
- Adding video sources (MP4, MKV, AVI, MOV, WebM — all FFmpeg codecs)
- Adding images (PNG, JPG, BMP, animated GIF, TIFF, WebP, TGA, ICO, SVG, EXR, HDR — 19 formats)
- Adding audio (MP3, WAV, AAC, FLAC, OGG, OPUS, WMA, AIFF, M4A, AC3, DTS — 18 formats) with VU meters
- Solid color sources and 6 broadcast test patterns
- Live capture from DirectShow devices (Elgato, Blackmagic, Roland, etc.)
- Hardware-accelerated decode (NVDEC, D3D11VA, AMF, QSV) with automatic software fallback
- Optimized profiles for professional capture cards
- OpenGL GPU-composited scene rendering with 16 blend modes and 14 transitions
- Preview / Program buses with Cut and Auto transitions, T-Bar manual control
- 8 fullscreen outputs with LED wall mapping and multi-view
- WASAPI audio engine with per-channel mixer, VU metering, and AFV
- Recording (H.264/H.265/NVENC) and streaming (RTMP/SRT)
- Effects: color grading, chroma key, LUT, blur/sharpen, crop, border, shadow, deinterlace, motion blur
- MIDI controller support (Akai APC40/APC Mini), Stream Deck, X-Keys, ShuttlePRO
- Macro system with 20+ routable actions
- Project save/load (.lwpm JSON)

---

## Configuration Files

The `config/default.json` file contains the default configuration. A copy is automatically created at:

```
Windows: %APPDATA%/LEDWallProMixer/config.json
Linux:   ~/.config/LEDWallProMixer/config.json
```

For development, you can pass a custom path:
```powershell
./build/LEDWallProMixer.exe --config config/debug.json
```

---

## Troubleshooting

### CMake Cannot Find Qt

```
CMake Error: Could not find a package configuration file provided by "Qt6"
```

**Solution**: Set `CMAKE_PREFIX_PATH`:
```powershell
cmake -B build -G Ninja -DCMAKE_PREFIX_PATH="C:/Qt/6.6.3/msvc2022_64"
```

### Ninja Not Found

```
CMake Error: CMake was unable to find a build program corresponding to "Ninja"
```

**Solution**: Install Ninja or use a different generator:
```powershell
# With Visual Studio generator
cmake -B build -G "Visual Studio 17 2022" -A x64

# Or install Ninja via winget
winget install Ninja-build.Ninja
```

### OpenGL Errors at Runtime

```
QOpenGLWidget: Failed to create context
```

**Solution**: Update NVIDIA drivers and verify your GPU supports OpenGL 3.3+.

### Slow Build

```powershell
# Increase parallelism
cmake --build build --parallel 16

# Use Ninja (already default) — faster than MSBuild
```

---

## Next Steps

After verifying the project compiles and runs, see:

1. [ROADMAP.md](../ROADMAP.md) — Future development plan (v2.1 → v3.0)
2. [ARCHITECTURE.md](ARCHITECTURE.md) — Full software architecture reference
3. [PERFORMANCE_GUIDE.md](PERFORMANCE_GUIDE.md) — Performance tuning principles
