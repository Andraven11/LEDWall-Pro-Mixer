# LEDWall Pro Mixer

**Professional Live Video Mixer for LED Walls, Multi-Screen Installations & Broadcast**

Version **3.0.0** · Windows 10/11 · Qt 6.6 · OpenGL 3.3+ · FFmpeg 8.0

---

## Features

### Video Mixing
- **8 Input Sources** — video files, images, live capture (USB/PCIe), NDI, color generators, test patterns, audio files
- **Scene Management** — unlimited scenes with multi-layer compositing, z-order, opacity, and **16 blend modes** (Normal → Luminosity)
- **Transitions** — 14 GPU-accelerated types: Dissolve, Wipe ×5, Slide ×4, Push ×2, Zoom ×2, Stinger
- **Preview / Program** — independent PVW and PGM buses with instant Cut or timed Auto transitions
- **T-Bar** — manual transition control via hardware or MIDI fader

### Output
- **Fullscreen Output** — up to 8 independent output windows on separate monitors
- **Multi-View** — configurable grid (2×2 / 3×3 / 4×4 / custom) with tally borders and labels
- **LED Wall Mapping** — custom resolution and aspect ratio per output, letterbox/pillarbox, bezel compensation
- **NDI Output** — network video output for NDI-compatible receivers
- **Professional I/O** — Blackmagic DeckLink (UYVY/V210, SDI/HDMI) and AJA NTV2 support

### Audio
- **WASAPI Engine** — low-latency event-driven audio with per-channel volume, pan, mute, solo, VU metering
- **Audio Follows Video (AFV)** — automatic audio routing based on PGM scene switching
- **A/V Sync** — drift correction with frame-accurate synchronization (speed adjust, frame skip, hard resync)

### Recording & Streaming
- **Recording** — H.264, H.265, NVENC hardware encoding via FFmpeg
- **Streaming** — RTMP and SRT protocols
- **Simultaneous** — recording and streaming run independently

### Effects
- **Color Grading** — Lift / Gamma / Gain controls
- **3D LUT** — .cube and .3dl file support
- **Chroma Key** — GPU-accelerated green/blue screen removal
- **Blur / Sharpen** — Gaussian blur with configurable radius
- **Effect Chains** — stack multiple effects per layer

### Control Surfaces
- **MIDI** — Akai APC40 / APC Mini with LED feedback, MIDI Learn, fader mapping
- **Stream Deck** — Elgato Stream Deck (all 5 models), button images and brightness
- **X-Keys** — XK-24, XK-60 with LED backlight feedback
- **ShuttlePRO** — Contour ShuttlePRO v2 jog/shuttle/15 buttons
- **Macro System** — scriptable action sequences with 20+ routable commands

### AI Processing
- **ONNX Runtime** — optional inference pipeline for video enhancement
- **Bilateral Denoise** — CPU fallback when ONNX is not available

### Remote Control (v3.0)
- **WebSocket Server** (port 9800) — JSON-RPC real-time commands and event broadcast
- **REST API** (port 9801) — HTTP endpoints with CORS support
- 15 command handlers: cut, auto transition, scene selection, audio control, recording, streaming

### Audio DSP Effects (v3.0)
- **4-Band Parametric EQ** — Low Shelf / Peak / Peak / High Shelf, per-channel
- **Compressor** — threshold, ratio, attack, release, knee, makeup gain
- **Limiter** — brick-wall limiting with lookahead
- **Delay** — sync-able delay with feedback and dry/wet mix
- **Effect Chains** — per-channel processing chains with bypass

### HDR / 10-bit Pipeline (v3.0)
- **10-bit internal** — GL_RGB10_A2 / GL_RGBA16F framebuffers
- **PQ (ST 2084) transfer** — EOTF/OETF via dedicated GLSL shaders
- **HDR tone mapping** — Reinhard, ACES filmic, Hable/Uncharted2

### Hardware Optimization (v3.0)
- **CPU detection** — CPUID-based SIMD capability and microarchitecture identification
- **GPU profiling** — NVIDIA / AMD series detection with VRAM and feature flags
- **Auto-tuning** — thread counts, buffer sizes, and quality presets based on detected hardware

---

## System Requirements

| Component | Minimum | Recommended |
|---|---|---|
| **OS** | Windows 10 64-bit | Windows 11 |
| **CPU** | Intel Core i5-12400 / AMD Ryzen 5 5600X | Intel Core i7-13700K / AMD Ryzen 9 7900X |
| **RAM** | 16 GB | 32 GB DDR5 |
| **GPU** | NVIDIA GTX 1660 (6 GB, OpenGL 3.3) | NVIDIA RTX 4070 Ti (12 GB+, NVENC) |
| **Storage** | 256 GB SSD | 1 TB NVMe SSD |
| **Display** | 1920×1080 | Dual monitor setup |

### Optional Hardware
- MIDI controller (Akai APC40/Mini recommended)
- Elgato Stream Deck
- Contour ShuttlePRO v2
- X-Keys XK-24 / XK-60
- Blackmagic DeckLink card (SDI/HDMI capture/output)
- NDI-compatible network devices

---

## Installation

### From Installer
1. Download `LEDWallProMixer-Setup.exe`
2. Run the installer — VC++ Runtime 2022 is bundled automatically
3. Launch from Start Menu → **LEDWall Pro Mixer**

### Portable (No Install)
1. Download the ZIP package
2. Extract to any folder
3. Run `LEDWallProMixer.exe`

> **Note**: VC++ Redistributable 2022 must already be installed for the portable version.

### Command-Line Options
```
LEDWallProMixer.exe [options]
  --debug       Enable verbose debug logging
  --config DIR  Override configuration directory
```

---

## Quick Start

### 1. Add Input Sources
Open the **Inputs** sidebar page → click **+ File**, **+ Capture**, **+ Color**, or **+ Pattern** to add video/image/capture sources.

### 2. Build Scenes
Each scene contains multiple layers. Assign sources to layers, adjust position, scale, rotation, crop, opacity, and blend mode.

### 3. Set Preview and Program
Select a scene in the **Preview** bus. Use **Cut** (instant) or **Auto** (timed transition) to take it live on the **Program** bus.

### 4. Open Fullscreen Output
Navigate to **Outputs** sidebar → select a monitor → click **Open**. The Program feed renders fullscreen on that display.

### 5. Configure LED Wall
Open the **LED Wall** sidebar page to set custom resolution, panel layout, bezel compensation, and pixel mapping for your LED wall hardware.

### 6. Record or Stream
Open the **Recording** sidebar page → select codec (H.264/H.265/NVENC), output path, and bitrate → click **Start Recording**. For live streaming, configure your RTMP or SRT endpoint.

---

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Space` | Cut transition |
| `Enter` | Auto transition |
| `1` – `9` | Select Preview scene |
| `F11` | Toggle fullscreen output |
| `Ctrl+S` | Save project |
| `Ctrl+Z` / `Ctrl+Y` | Undo / Redo |
| `Ctrl+R` | Start / Stop recording |

---

## Sidebar Pages

| # | Page | Description |
|---|---|---|
| 0 | **Mixer** | Main mixing interface with PVW/PGM monitors |
| 1 | **Inputs** | Input source management (8 source types) |
| 2 | **Outputs** | Output window management (8 slots) |
| 3 | **Preset** | Preset save / load |
| 4 | **Audio** | Audio mixer with VU meters, pan, AFV |
| 5 | **Console** | Virtual mixing console |
| 6 | **LED Wall** | LED wall mapping and panel configuration |
| 7 | **Recording** | Recording and streaming controls |
| 8 | **Effects** | Effects browser and color grading |
| 9 | **AI** | AI processing configuration |
| 10 | **Performance** | GPU / CPU monitoring and frame statistics |
| 11 | **Media** | Media pool with drag-and-drop |
| 12 | **System** | Dependency manager and system info |
| 13 | **NDI** | NDI network I/O settings |
| 14 | **MIDI** | MIDI controller mapping and Learn mode |
| 15 | **Controllers** | HID controllers (Stream Deck, X-Keys, ShuttlePRO) |
| 16 | **Multi-View** | Multi-view output configuration |
| 17 | **Macro** | Macro system and action automation |

---

## Supported Formats

### Video Input
MP4, AVI, MKV, MOV, WMV, FLV, WebM, TS, MXF — all formats supported by FFmpeg.

### Image Input
PNG, JPG, BMP, GIF (animated), TIFF, WebP, TGA, SVG, EXR, HDR, ICO — 19 formats.

### Audio Input
MP3, WAV, AAC, FLAC, OGG, OPUS, WMA, AIFF, M4A, AC3, DTS — 18 formats.

### Project Files
`.lwpm` — JSON project file containing scenes, layers, settings, media references.

### Recording Output
MP4 (H.264 / H.265), MKV with NVENC hardware encoding, configurable bitrate and resolution.

---

## Troubleshooting

### Application Won't Start
- Ensure **VC++ Redistributable 2022** is installed
- Verify GPU supports **OpenGL 3.3** or higher
- Run with `--debug` flag for detailed log output
- Check `config/debug.json` for configuration errors

### No Video on Output Window
- Confirm a source is assigned to the active Program scene
- Check the output monitor is enabled in **Outputs** settings
- Update GPU driver to the latest version

### Audio Crackling or Dropouts
- Increase audio buffer size in configuration
- Close other audio applications using the WASAPI device
- The application automatically falls back to silence on buffer underruns

### MIDI Controller Not Detected
- Install the manufacturer's MIDI drivers
- Open the **MIDI** sidebar page to verify device listing
- Use **MIDI Learn** mode to map controls interactively

### Stream Deck / X-Keys Not Responding
- Ensure the device is connected before launching the application
- Check the **Controllers** sidebar page for connection status
- Close the Elgato Stream Deck software if it conflicts

### Build Errors
- See [docs/en/QUICK_START.md](docs/en/QUICK_START.md) for development environment setup
- Ensure Qt 6.6, CMake 3.25+, and MSVC 2022 BuildTools are installed
- FFmpeg SDK must be in `third_party/ffmpeg/`

---

## Documentation

Full bilingual documentation is available in the [docs/](docs/INDEX.md) directory.

| Document | Language | Description |
|---|---|---|
| [docs/INDEX.md](docs/INDEX.md) | EN / IT | Documentation index |
| [docs/en/ARCHITECTURE.md](docs/en/ARCHITECTURE.md) | English | Software architecture and module reference |
| [docs/en/QUICK_START.md](docs/en/QUICK_START.md) | English | Build environment setup guide |
| [docs/en/USER_GUIDE.md](docs/en/USER_GUIDE.md) | English | Complete user guide |
| [docs/en/PERFORMANCE_GUIDE.md](docs/en/PERFORMANCE_GUIDE.md) | English | Performance tuning and optimization |
| [docs/en/API_REFERENCE.md](docs/en/API_REFERENCE.md) | English | Remote Control API reference |
| [docs/it/README.md](docs/it/README.md) | Italiano | Documentazione completa in italiano |
| [CHANGELOG.md](CHANGELOG.md) | EN | Version history and release notes |
| [ROADMAP.md](ROADMAP.md) | EN | Development roadmap |

---

## License

MIT License — see [LICENSE](LICENSE) for details.