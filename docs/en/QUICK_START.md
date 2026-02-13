# Quick Start — Developer Guide

**LEDWall Pro Mixer v3.0.0** · Build and Development Environment Setup

---

## Prerequisites

| Tool | Version | Download |
|---|---|---|
| **Visual Studio 2022 Build Tools** | 17.x (MSVC v19.40+) | [visualstudio.microsoft.com](https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio-2022) |
| **CMake** | 3.25+ | [cmake.org](https://cmake.org/download/) |
| **Ninja** | 1.11+ | [github.com/ninja-build/ninja](https://github.com/nicoretti/ninja/releases) |
| **Qt** | 6.6.0 (msvc2019_64) | [qt.io](https://www.qt.io/download-qt-installer) |
| **FFmpeg** | 8.0 (shared GPL) | included in `third_party/ffmpeg/` |

### Required Qt Modules
Core, Gui, Widgets, OpenGL, OpenGLWidgets, Multimedia, Network, Svg, LinguistTools

### Optional Qt Modules
- `Qt6::WebSockets` — enables Remote Control API (WebSocket + REST server)

---

## Environment Setup

### 1. Clone the Repository
```bash
git clone <repo-url> "R-Video Player"
cd "R-Video Player"
```

### 2. Verify Qt Installation
Ensure Qt 6.6.0 is installed at `C:/Qt/6.6.0/msvc2019_64` (or update the path in the build command).

### 3. Verify FFmpeg
FFmpeg shared libraries are included in `third_party/ffmpeg/ffmpeg-master-latest-win64-gpl-shared/`.

---

## Building

### Configure
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DENABLE_FFMPEG=ON -DCMAKE_PREFIX_PATH=C:/Qt/6.6.0/msvc2019_64
```

### Build (Debug)
```bash
cmake --build build --config Debug --parallel 8
```

### Build (Release)
```bash
cmake -B build_release -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_FFMPEG=ON -DCMAKE_PREFIX_PATH=C:/Qt/6.6.0/msvc2019_64
cmake --build build_release --config Release --parallel 8
```

> **Note**: On Windows, run these commands in a **Developer Command Prompt** or after calling `vcvarsall.bat x64`.

---

## Running

```bash
./build/LEDWallProMixer.exe --debug
```

Command-line options:
| Flag | Description |
|---|---|
| `--debug` | Enable verbose debug logging to console |
| `--config DIR` | Override configuration directory path |

---

## Running Tests

```bash
cd build
ctest --output-on-failure --timeout 30
```

Expected result: **192 tests, 0 failures**.

Test suites:
| Suite | Tests | Covers |
|---|---|---|
| `core/test_core` | 30 | Configuration, FPS counter, timecode, state machine, versioning |
| `gpu/test_gpu` | 20 | Shader, FBO, texture upload, shader cache, format conversion |
| `video/test_video` | 18 | Media source, color generator, test pattern, input manager |
| `display/test_display` | 12 | Output window, multi-view, LED panel mapping |
| `audio/test_audio` | 22 | WASAPI engine, mixer, channel routing, VU metering |
| `audio/test_audio_effects` | 27 | EQ, compressor, limiter, delay, effect chain |
| `effects/test_effects` | 15 | Color grading, LUT, chroma key, blur/sharpen |
| `compositing/test_compositing` | 16 | Layer blending, scene management, transition engine |
| `compositing/test_hdr_pipeline` | 15 | HDR format, clamping, shader defines, serialization |
| `animation/test_animation` | 8 | Keyframe, easing, timeline |
| `recording/test_recording` | 5 | Encoder session, SRT output |
| `remote/test_remote_control` | 4 | Construction, serialization, null-safety (conditional) |

---

## Project Structure

```
src/
├── main.cpp              Application entry point
├── application.h/.cpp    Application wiring and lifecycle
├── core/                 Configuration, state machine, FPS, timecode, versioning
├── gpu/                  OpenGL abstraction: shaders, FBO, textures
├── video/                Media sources, decode, input management
├── display/              Output windows, multi-view, LED mapping
├── audio/                WASAPI engine, mixer, channels, DSP effects
├── effects/              Post-processing: LUT, chroma key, blur, grading
├── compositing/          Scene graph, layers, transitions, MixBus, HDR pipeline
├── animation/            Keyframe engine, easing functions, timeline
├── recording/            FFmpeg encode, SRT/RTMP streaming
├── remote/               WebSocket + REST remote control server (conditional)
├── ai/                   AI-assisted scene detection
├── ui/                   Qt widgets, toolbar, sidebar pages, dialogs
└── shaders/              GLSL vertex/fragment shaders, HDR transfer/tonemap
```

---

## Configuration Files

| File | Purpose |
|---|---|
| `config/default.json` | Default settings shipped with the application |
| `config/debug.json` | Debug-mode overrides |
| `config/dependencies.json` | External dependency version requirements |
| `config/midi_profiles/` | MIDI controller mapping profiles |

Runtime configuration is stored in `%APPDATA%/LEDWallProMixer/`.

---

## VS Code Tasks

| Task | Description |
|---|---|
| **CMake Configure** | Run CMake configuration |
| **CMake Build Debug** | Build debug configuration (default build task) |
| **CMake Build Release** | Build release configuration |
| **Clean Build** | Remove build directories |
| **Run Application** | Build and launch with --debug |
| **Format Code** | Run clang-format on all source files |

---

## Troubleshooting

### Qt Not Found
```
Could not find a package configuration file provided by "Qt6"
```
→ Verify `CMAKE_PREFIX_PATH` points to your Qt installation (e.g., `C:/Qt/6.6.0/msvc2019_64`).

### Ninja Not Found
```
CMake Error: CMake was unable to find a build program corresponding to "Ninja".
```
→ Install Ninja and ensure it's on your system PATH.

### OpenGL Errors at Runtime
→ Update your GPU driver to the latest version. LEDWall Pro Mixer requires **OpenGL 3.3** or higher.

### WebSocket Module Not Found
```
Could NOT find a suitable Qt6 component: WebSockets
```
→ Remote Control API will be disabled automatically. Install `Qt6::WebSockets` via the Qt Maintenance Tool to enable it.

### Test Failures
→ Ensure `Qt6::Test` module is installed. Run `ctest --output-on-failure` for detailed error output.
