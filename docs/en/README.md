# LEDWall Pro Mixer

**Professional Live Video Mixer for LED Walls, Multi-Screen Installations & Broadcast**

Version **3.0.0** · Windows 10/11 · Qt 6.6 · OpenGL 3.3+ · FFmpeg 8.0

---

## Features

### Video Mixing
- **8 Input Sources** — video files, images, live capture (USB/PCIe), NDI, color generators, test patterns, audio files
- **Scene Management** — unlimited scenes with multi-layer compositing, z-order, opacity, and **18 blend modes** (Normal → Mask Luminance)
- **Transitions** — 14 GPU-accelerated types: Dissolve, Wipe ×5, Slide ×4, Push ×2, Zoom ×2, Stinger
- **Preview / Program** — independent PVW and PGM buses with instant Cut or timed Auto transitions
- **T-Bar** — manual transition control via hardware or MIDI fader
- **USK / DSK** — Upstream and Downstream keyer buses for overlay graphics

### Output
- **Fullscreen Output** — up to 8 independent output windows on separate monitors
- **Multi-View** — configurable grid (2×2 / 3×3 / 4×4 / custom) with tally borders and labels
- **LED Wall Mapping** — custom resolution and aspect ratio per output, letterbox/pillarbox, bezel compensation
- **NDI Output** — network video output for NDI-compatible receivers
- **Professional I/O** — Blackmagic DeckLink (UYVY/V210, SDI/HDMI) and AJA NTV2 support
- **Virtual Webcam** — expose Program output as a system camera device (Zoom, Teams, OBS)
- **SRT Streaming** — Caller/Listener/Rendezvous modes with passphrase and latency settings

### Audio
- **WASAPI Engine** — low-latency event-driven audio with per-channel volume, pan, mute, solo, VU metering
- **Audio Follows Video (AFV)** — automatic audio routing based on PGM scene switching
- **A/V Sync** — drift correction with frame-accurate synchronization
- **Audio Effects DSP** — per-channel EQ (8-band parametric), compressor (soft-knee), limiter (brickwall), delay

### Recording & Streaming
- **Recording** — H.264, H.265, NVENC hardware encoding via FFmpeg
- **Streaming** — RTMP and SRT protocols
- **Simultaneous** — recording and streaming run independently

### Effects
- **Color Grading** — Lift / Gamma / Gain controls
- **3D LUT** — .cube and .3dl file support
- **Chroma Key** — GPU-accelerated green/blue screen removal
- **Blur / Sharpen** — Gaussian blur with configurable radius
- **Utility Effects** — crop, border, shadow, deinterlace, motion blur
- **Mask / Stencil** — alpha and luminance mask layers
- **Effect Chains** — stack multiple effects per layer

### 10-bit / HDR Pipeline (v3.0.0)
- **HDR Rendering** — GL_RGBA16F FBOs for 10/16-bit precision
- **Transfer Functions** — PQ (ST 2084), HLG, Linear, sRGB
- **Wide Gamut** — BT.2020 and DCI-P3 color spaces
- **Tone Mapping** — Reinhard Extended, ACES Filmic, Hable (Uncharted 2)

### Remote Control (v3.0.0)
- **WebSocket API** (port 9800) — JSON-RPC real-time control with event broadcast
- **REST API** (port 9801) — HTTP endpoints with CORS for browser clients
- **15 Commands** — scene switching, audio control, recording, streaming

### Control Surfaces
- **MIDI** — Akai APC40 / APC Mini with LED feedback, MIDI Learn, fader mapping
- **Stream Deck** — Elgato Stream Deck (all 5 models), button images and brightness
- **X-Keys** — XK-24, XK-60 with LED backlight feedback
- **ShuttlePRO** — Contour ShuttlePRO v2 jog/shuttle/15 buttons
- **Macro System** — scriptable action sequences with 20+ routable commands

### System
- **Adaptive Quality** — automatic quality scaling based on FPS, VRAM, CPU, GPU temperature
- **GPU Thermal Monitoring** — NVML-based temperature, fan speed, throttle detection
- **Dependency Manager** — one-click install/update for FFmpeg, drivers, codecs
- **Internationalisation** — English and Italian UI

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
Open the **Inputs** sidebar page → click **+ File**, **+ Capture**, **+ Color**, or **+ Pattern**.

### 2. Build Scenes
Each scene contains multiple layers. Assign sources to layers, adjust position, scale, rotation, crop, opacity, and blend mode.

### 3. Set Preview and Program
Select a scene in the **Preview** bus. Use **Cut** (instant) or **Auto** (timed transition) to take it live on the **Program** bus.

### 4. Open Fullscreen Output
Navigate to **Outputs** sidebar → select a monitor → click **Open**.

### 5. Configure LED Wall
Open the **LED Wall** sidebar page for custom resolution, panel layout, bezel compensation, and pixel mapping.

### 6. Record or Stream
Open the **Recording** sidebar page → select codec, output path, and bitrate → click **Start Recording** or configure RTMP/SRT for streaming.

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

## Supported Formats

### Video Input
MP4, AVI, MKV, MOV, WMV, FLV, WebM, TS, MXF — all formats supported by FFmpeg.

### Image Input
PNG, JPG, BMP, GIF (animated), TIFF, WebP, TGA, SVG, EXR, HDR, ICO — 19 formats.

### Audio Input
MP3, WAV, AAC, FLAC, OGG, OPUS, WMA, AIFF, M4A, AC3, DTS — 18 formats.

### Project Files
`.lwpm` — JSON project file containing scenes, layers, settings, media references.

---

## Troubleshooting

### Application Won't Start
- Ensure **VC++ Redistributable 2022** is installed
- Verify GPU supports **OpenGL 3.3** or higher
- Run with `--debug` flag for detailed log output

### No Video on Output Window
- Confirm a source is assigned to the active Program scene
- Check the output monitor is enabled in **Outputs** settings
- Update GPU driver to the latest version

### Audio Crackling or Dropouts
- Increase audio buffer size in configuration
- Close other audio applications using the WASAPI device

### MIDI Controller Not Detected
- Install manufacturer's MIDI drivers
- Open the **MIDI** sidebar page to verify device listing
- Use **MIDI Learn** mode to map controls interactively

---

## Documentation

| Document | Audience | Description |
|---|---|---|
| [QUICK_START.md](QUICK_START.md) | Developers | Build environment setup guide |
| [ARCHITECTURE.md](ARCHITECTURE.md) | Developers | Complete software architecture reference |
| [PERFORMANCE_GUIDE.md](PERFORMANCE_GUIDE.md) | Operators | Performance tuning and optimization |
| [USER_GUIDE.md](USER_GUIDE.md) | End Users | Complete usage guide |
| [API_REFERENCE.md](API_REFERENCE.md) | Integrators | Remote Control API documentation |
| [../../CHANGELOG.md](../../CHANGELOG.md) | All | Version history and release notes |
| [../../ROADMAP.md](../../ROADMAP.md) | All | Development roadmap |

---

## License

Proprietary — All rights reserved.
