# User Guide

**LEDWall Pro Mixer v3.0.0** · Complete End-User Manual

---

## Table of Contents

1. [Getting Started](#getting-started)
2. [Interface Overview](#interface-overview)
3. [Input Sources](#input-sources)
4. [Scenes and Layers](#scenes-and-layers)
5. [Preview and Program](#preview-and-program)
6. [Transitions](#transitions)
7. [Effects](#effects)
8. [Audio Mixing](#audio-mixing)
9. [Outputs](#outputs)
10. [LED Wall Configuration](#led-wall-configuration)
11. [Recording and Streaming](#recording-and-streaming)
12. [Control Surfaces](#control-surfaces)
13. [Remote Control](#remote-control)
14. [HDR Mode](#hdr-mode)
15. [Keyboard Shortcuts](#keyboard-shortcuts)
16. [Troubleshooting](#troubleshooting)

---

## Getting Started

### First Launch
1. Launch **LEDWall Pro Mixer** from the Start Menu or run `LEDWallProMixer.exe`
2. The application opens with a default project containing one empty scene
3. Add input sources, build scenes, and open output windows

### Main Workflow
```
Add Sources → Build Scenes → Preview → Cut/Auto → Program → Output
```

---

## Interface Overview

### Main Window Layout
```
┌──────────────────────────────────────────────────────┐
│  Toolbar                                              │
├────────────┬─────────────────────────┬───────────────┤
│            │                         │               │
│  Sidebar   │     Preview / Program   │   Properties  │
│  Pages     │     Monitors            │   Panel       │
│  (18 tabs) │                         │               │
│            ├─────────────────────────┤               │
│            │  Scene List / Timeline  │               │
├────────────┴─────────────────────────┴───────────────┤
│  Status Bar (FPS, timecode, recording status)         │
└──────────────────────────────────────────────────────┘
```

### Sidebar Pages (18)
| Page | Function |
|---|---|
| **Inputs** | Manage video/image/audio sources |
| **Scenes** | Create and organize scenes |
| **Layers** | Layer stack with blend modes |
| **Transitions** | Transition type and duration |
| **Effects** | Per-layer visual effects |
| **Audio** | Mixer, channels, VU meters |
| **Audio FX** | DSP effects per channel |
| **Outputs** | Fullscreen output windows |
| **LED Wall** | Panel mapping and configuration |
| **Recording** | Recording settings and controls |
| **Streaming** | RTMP/SRT streaming settings |
| **NDI** | NDI input/output configuration |
| **MIDI** | MIDI controller mapping |
| **Stream Deck** | Elgato Stream Deck buttons |
| **Macros** | Macro editor and list |
| **Settings** | Application preferences |
| **Performance** | Live metrics and monitoring |
| **About** | Version info and licenses |

---

## Input Sources

### Adding Sources
1. Go to the **Inputs** sidebar page
2. Click one of the **Add** buttons:

| Button | Source Type | Description |
|---|---|---|
| **+ File** | Video / Image / Audio file | Opens file picker dialog |
| **+ Capture** | USB / PCIe capture device | Webcams, capture cards |
| **+ NDI** | NDI network video | Discovers NDI sources on the network |
| **+ Color** | Solid color generator | Pick any RGBA color |
| **+ Pattern** | Test pattern generator | Bars, grid, gradient, checkerboard |

### Source Properties
- **Name** — custom label for the source
- **Resolution** — native or override resolution
- **Frame Rate** — match source or force target
- **Alpha** — enable alpha channel (for images with transparency)
- **Loop** — auto-loop video files

---

## Scenes and Layers

### Creating a Scene
1. Go to **Scenes** sidebar → click **+ New Scene**
2. Give the scene a name
3. Add layers and assign sources

### Layer Properties
| Property | Description |
|---|---|
| **Source** | Assigned input source |
| **Position** | X, Y coordinates (pixels) |
| **Size** | Width, Height (pixels or %) |
| **Rotation** | 0–360° rotation |
| **Opacity** | 0–100% transparency |
| **Blend Mode** | One of 18 blend modes |
| **Z-Order** | Layer stacking order (bottom→top) |
| **Visible** | Show/hide toggle |
| **Locked** | Prevent accidental edits |

### Blend Modes
Normal, Multiply, Screen, Overlay, Darken, Lighten, Color Dodge, Color Burn, Hard Light, Soft Light, Difference, Exclusion, Hue, Saturation, Color, Luminosity, Mask Alpha, Mask Luminance.

---

## Preview and Program

### Two-Bus Architecture
- **Preview (PVW)** — the next scene to go live, visible on the preview monitor
- **Program (PGM)** — the currently live scene, sent to all outputs

### Switching
- **Cut** — instant switch (PVW becomes PGM)
- **Auto** — timed transition using the selected transition effect
- **T-Bar** — manual transition controlled by hardware fader or MIDI

---

## Transitions

### Available Transitions (14)
| Type | Variants |
|---|---|
| **Dissolve** | Cross-dissolve |
| **Wipe** | Left, Right, Up, Down, Diagonal |
| **Slide** | Left, Right, Up, Down |
| **Push** | Horizontal, Vertical |
| **Zoom** | In, Out |
| **Stinger** | Custom animation overlay |

### Settings
- **Duration** — 0.1s to 5.0s
- **Easing** — Linear, Ease In, Ease Out, Ease In-Out
- **Stinger Source** — video file with alpha channel

---

## Effects

### Per-Layer Effects
Apply effects to individual layers from the **Effects** sidebar:

| Effect | Parameters |
|---|---|
| **Color Grading** | Lift, Gamma, Gain (per RGB channel) |
| **3D LUT** | Load .cube or .3dl file |
| **Chroma Key** | Key color, tolerance, softness, spill suppression |
| **Blur** | Gaussian radius (0–50 px) |
| **Sharpen** | Strength (0–200%) |
| **Crop** | Left, Right, Top, Bottom (pixels or %) |
| **Border** | Width, color, corner radius |
| **Deinterlace** | Bob, Weave, Field-adaptive |
| **Motion Blur** | Strength, angle |
| **Mask** | Alpha mask or luminance mask from another source |

### Effect Chains
Multiple effects can be stacked on a single layer. Drag to reorder.

---

## Audio Mixing

### Mixer Overview
Each input source with audio creates an **Audio Channel** in the mixer.

| Control | Function |
|---|---|
| **Volume Fader** | Channel volume (–∞ to +12 dB) |
| **Pan** | Left/Right pan (–100 to +100) |
| **Mute** | Silence the channel |
| **Solo** | Solo the channel (mute all others) |
| **AFV** | Audio Follows Video — auto-route based on PGM |

### VU Metering
Real-time peak and RMS meters for each channel and the master bus.

### Audio Effects (v3.0.0)
Open the **Audio FX** sidebar page for per-channel DSP:

| Effect | Description |
|---|---|
| **Parametric EQ** | 8-band EQ with 5 filter types (Peaking, Low/High Shelf, Low/High Pass) |
| **Compressor** | Dynamics control with soft-knee, attack/release, makeup gain |
| **Limiter** | Brickwall peak limiter to prevent clipping |
| **Delay** | Echo/delay effect with feedback and wet/dry mix |

Processing order: **EQ → Compressor → Limiter → Delay → Volume/Pan → Mix**

---

## Outputs

### Fullscreen Output
1. Go to **Outputs** sidebar
2. Select a connected monitor from the dropdown
3. Click **Open** to display the Program output fullscreen
4. Up to 8 simultaneous fullscreen outputs

### Multi-View
Display multiple Preview/Program/source views on a single monitor:
- Grid layouts: 2×2, 3×3, 4×4, custom
- Tally borders (red = Program, green = Preview)
- Source labels

### Virtual Camera
Expose the Program bus as a virtual webcam device for use in Zoom, Teams, OBS, etc.

### NDI Output
Send the Program bus as an NDI source on the local network.

---

## LED Wall Configuration

### Panel Mapping
1. Open **LED Wall** sidebar
2. Set custom output resolution (e.g., 960×320 for a specific LED panel array)
3. Configure bezel compensation
4. Map pixel regions to physical panels
5. Set letterbox/pillarbox mode

### Advanced Settings
- **Pixel Mapping** — custom pixel coordinate mapping file
- **Color Calibration** — per-panel color temperature and gamma
- **Test Mode** — display test patterns on the LED wall for alignment

---

## Recording and Streaming

### Recording
1. Open **Recording** sidebar
2. Select output codec:
   - **H.264** (`libx264`) — CPU encode, universal compatibility
   - **H.265** (`libx265`) — CPU encode, better compression
   - **NVENC H.264/H.265** — NVIDIA GPU hardware encode (recommended)
3. Set bitrate (5–100 Mbps), output path, and filename template
4. Click **Start Recording**

### Streaming
1. Open **Streaming** sidebar
2. Configure protocol:
   - **RTMP** — enter server URL and stream key
   - **SRT** — configure caller/listener mode, port, passphrase, latency
3. Click **Start Streaming**

> Recording and streaming can run simultaneously and independently.

---

## Control Surfaces

### MIDI Controllers
Supported devices:
- **Akai APC40 / APC Mini** — faders, buttons, LED feedback
- Any generic MIDI controller via **MIDI Learn** mode

#### MIDI Learn
1. Open **MIDI** sidebar → enable **MIDI Learn**
2. Move a control on your MIDI device
3. Click the function you want to assign in the software
4. The mapping is saved automatically

### Stream Deck
- **Elgato Stream Deck** (all 5 models)
- Auto-detected via USB
- Custom button images and labels
- Brightness control

### Other Devices
- **X-Keys** XK-24, XK-60 — programmable buttons with LED feedback
- **Contour ShuttlePRO v2** — jog wheel, shuttle ring, 15 programmable buttons

---

## Remote Control

### Overview (v3.0.0)
External applications can control LEDWall Pro Mixer over the network:
- **WebSocket** on port **9800** — real-time bidirectional control
- **REST API** on port **9801** — HTTP requests with JSON responses

### Use Cases
- Mobile companion app on a tablet
- Bitfocus Companion integration
- Custom web control panels
- Automation scripts

> See [API_REFERENCE.md](API_REFERENCE.md) for complete protocol documentation.

---

## HDR Mode

### Enabling HDR (v3.0.0)
1. Open **Settings** sidebar → **HDR** section
2. Toggle **Enable HDR Rendering**
3. Select transfer function: **PQ (ST 2084)**, HLG, Linear, or sRGB
4. Select color gamut: **BT.2020**, DCI-P3, or BT.709
5. Set max display luminance (100–10 000 nits)

### Tone Mapping
When outputting HDR content to SDR displays, a tone mapping operator converts:
- **Reinhard Extended** — natural-looking, preserves highlight detail
- **ACES Filmic** — cinema-grade look, slight S-curve
- **Hable (Uncharted 2)** — high-contrast gaming-style look

### VRAM Impact
HDR mode uses `GL_RGBA16F` framebuffers, consuming **2× VRAM** compared to SDR. Monitor GPU memory in the **Performance** sidebar.

---

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Space` | Cut transition |
| `Enter` | Auto transition |
| `1`–`9` | Select Preview scene |
| `F11` | Toggle fullscreen output |
| `Ctrl+N` | New project |
| `Ctrl+O` | Open project |
| `Ctrl+S` | Save project |
| `Ctrl+Shift+S` | Save project as |
| `Ctrl+Z` | Undo |
| `Ctrl+Y` | Redo |
| `Ctrl+R` | Start / Stop recording |
| `Ctrl+T` | Start / Stop streaming |
| `Ctrl+M` | Mute/unmute master audio |
| `Delete` | Remove selected layer |
| `Ctrl+D` | Duplicate selected layer |
| `Ctrl+A` | Select all layers |
| `Escape` | Deselect all / Close dialog |

---

## Troubleshooting

### Application Won't Start
- Verify **VC++ Redistributable 2022** is installed
- Confirm GPU supports **OpenGL 3.3** or higher
- Run with `--debug` for detailed log output

### No Video on Output
- Confirm a source is assigned to the active Program scene
- Check output monitor is enabled in **Outputs** settings
- Update GPU driver to latest version

### Audio Issues
- **No sound**: Check WASAPI device selection in Settings → Audio
- **Crackling**: Increase audio buffer size or close competing audio apps
- **Latency**: Use Exclusive Mode for lowest latency

### Performance Issues
- See [PERFORMANCE_GUIDE.md](PERFORMANCE_GUIDE.md) for detailed optimization and tuning
- Enable adaptive quality for automatic performance management
- Monitor GPU temperature — throttling starts at 85°C

### MIDI Controller Not Detected
- Install manufacturer's MIDI drivers
- Verify device appears in **MIDI** sidebar
- Use **MIDI Learn** to create mappings

### Remote Control Not Working
- Verify `Qt6::WebSockets` was available at build time
- Check firewall allows ports 9800 (WebSocket) and 9801 (REST)
- Test with `curl http://localhost:9801/api/getStatus`
