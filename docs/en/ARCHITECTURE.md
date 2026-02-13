# Software Architecture

**LEDWall Pro Mixer v3.0.0** · Complete Technical Reference

---

## Architecture Principles

1. **Module Isolation** — each subsystem compiles to an independent static library
2. **GPU-First Rendering** — all compositing and effects live on the OpenGL pipeline
3. **Lock-Free Audio** — real-time audio uses atomics and ring buffers, never mutexes
4. **Thread Separation** — render, audio, decode and UI run on dedicated threads
5. **Zero-Allocation Hot Path** — render and audio callbacks never allocate heap memory
6. **Signal-Slot Wiring** — Application class connects modules via Qt signals/slots only
7. **Graceful Degradation** — missing hardware or libraries are detected and bypassed

---

## Module Map

```
┌──────────────────────────────────────────────────────┐
│                   APPLICATION                        │
│  main.cpp → Application (wiring, lifecycle)          │
├──────────┬───────────┬───────────┬───────────────────┤
│   UI     │ DISPLAY   │COMPOSITING│   RECORDING       │
│  Qt6     │ Output    │ MixBus    │   FFmpeg encode    │
│ widgets  │ Multiview │ Scenes    │   SRT / RTMP       │
│ toolbar  │ LED map   │ Layers    │   stream output    │
│ sidebar  │ NDI out   │ Transitions│                   │
│          │           │ HDR pipe  │                    │
├──────────┼───────────┼───────────┼───────────────────┤
│  VIDEO   │   GPU     │ EFFECTS   │   AUDIO            │
│ sources  │ OpenGL    │ LUT       │   WASAPI engine     │
│ FFmpeg   │ shaders   │ chroma    │   mixer / channels  │
│ NDI in   │ FBO pool  │ color     │   DSP effects       │
│ capture  │ tex mgr   │ blur      │   ring buffers      │
├──────────┼───────────┼───────────┤                    │
│ANIMATION │    AI     │ REMOTE    │                    │
│ keyframe │ scene     │ WebSocket │                    │
│ easing   │ detection │ REST API  │                    │
│ timeline │           │ (cond.)   │                    │
├──────────┴───────────┴───────────┴───────────────────┤
│                     CORE                             │
│  Config · State machine · FPS · Timecode · Version   │
└──────────────────────────────────────────────────────┘
```

---

## Source Tree

```
src/  (~130 .cpp + ~130 .h files)
├── main.cpp
├── application.h / .cpp
│
├── core/          (18 files)  Configuration, StateMachine, FPSCounter, TimecodeGenerator,
│                              VersionInfo, AdaptiveQualityController, DependencyManager,
│                              ThermalMonitor, AutoUpdate
│
├── gpu/           (14 files)  ShaderProgram, FrameBufferObject, TextureManager,
│                              ShaderCache, GLFormatHelper, GPUMemoryTracker
│
├── video/         (20 files)  MediaSource, FFmpegDecoder, CaptureSource, NDISource,
│                              ColorGenerator, TestPatternGenerator, InputManager,
│                              VideoFormat, ImageSource, AudioFileSource
│
├── display/       (14 files)  OutputWindow, MultiViewRenderer, LEDPanelMapper,
│                              NDIOutput, DeckLinkOutput, AJAOutput, VirtualCameraOutput,
│                              OutputRouter
│
├── audio/         (22 files)  WASAPIEngine, AudioMixer, AudioChannel, RingBuffer,
│                              VUMeter, AudioEffect, AudioEffectChain, EqEffect,
│                              CompressorEffect, LimiterEffect, DelayEffect
│
├── effects/       (14 files)  ColorGrading, LUTProcessor, ChromaKey, BlurEffect,
│                              SharpenEffect, CropEffect, BorderEffect, DeinterlaceEffect,
│                              MotionBlurEffect, MaskEffect
│
├── compositing/   (16 files)  Scene, Layer, BlendMode, TransitionEngine, MixBus,
│                              Compositor, USKBus, DSKBus, HDRPipeline,
│                              StingerTransition
│
├── animation/     (8 files)   Keyframe, EasingFunctions, AnimationTimeline,
│                              PropertyAnimator
│
├── recording/     (10 files)  RecordingEngine, EncoderSession, StreamOutput,
│                              SRTOutput, RecordingFormat
│
├── remote/        (4 files)   RemoteControlServer (conditional on Qt6::WebSockets)
│
├── ai/            (6 files)   SceneDetector, AutoCut, ContentAnalyzer
│
├── ui/            (30+ files) MainWindow, Toolbar, SidebarManager, 18 sidebar pages,
│                              PreviewWidget, ProgramWidget, dialogs
│
└── shaders/       (12 files)  vertex.glsl, blend_*.glsl, chroma_key.glsl, lut.glsl,
                               transition_*.glsl, pq_transfer.glsl, hdr_tonemap.glsl
```

---

## Build System

### CMake Structure
- **Root `CMakeLists.txt`** — project definition, options, 13 static libraries + 1 executable
- **GoogleTest v1.14.0** — fetched via `FetchContent`, 192 tests across 12 suites
- **Conditional Remote** — `find_package(Qt6 COMPONENTS WebSockets QUIET)` gates the remote library

### Static Libraries (13)
| Library | Dependencies |
|---|---|
| `core` | Qt6::Core |
| `gpu` | Qt6::Core, Qt6::Gui, Qt6::OpenGL |
| `video` | core, gpu, Qt6::Multimedia, FFmpeg |
| `display` | core, gpu, Qt6::Widgets, Qt6::OpenGLWidgets |
| `audio` | core |
| `effects` | core, gpu |
| `compositing` | core, gpu, effects |
| `animation` | core |
| `recording` | core, video, Qt6::Network, FFmpeg |
| `ai` | core, video |
| `ui` | core, gpu, video, display, audio, effects, compositing, animation, recording, Qt6::Widgets, Qt6::Svg |
| `remote` | core, compositing, audio, recording, Qt6::WebSockets (conditional) |

### Key CMake Options
| Option | Default | Description |
|---|---|---|
| `ENABLE_FFMPEG` | OFF | Enable FFmpeg video decode/encode |
| `ENABLE_NDI` | OFF | Enable NDI video I/O |
| `ENABLE_DECKLINK` | OFF | Enable Blackmagic DeckLink support |
| `ENABLE_AJA` | OFF | Enable AJA NTV2 support |
| `ENABLE_CUDA_OPTIMIZATION` | OFF | Enable CUDA GPU compute |
| `CUDA_ARCHITECTURES` | 75 | Target CUDA compute capability |

---

## Thread Model

```
┌─────────────┐  ┌──────────────┐  ┌───────────────┐
│  Main/UI    │  │  Render      │  │  Audio        │
│  (Qt event  │  │  (60 Hz      │  │  (WASAPI      │
│   loop)     │  │   timer)     │  │   callback)   │
│             │  │              │  │               │
│ • widgets   │  │ • composite  │  │ • ring buffer │
│ • signals   │  │ • transitions│  │ • DSP chain   │
│ • MixBus    │  │ • effects    │  │ • VU metering │
│ • remote    │  │ • output     │  │               │
└─────────────┘  └──────────────┘  └───────────────┘

┌─────────────┐  ┌──────────────┐  ┌───────────────┐
│  Decode ×N  │  │  Record      │  │  NDI I/O      │
│  (FFmpeg    │  │  (FFmpeg     │  │  (libndi      │
│   workers)  │  │   encode)    │  │   threads)    │
│             │  │              │  │               │
│ • per-source│  │ • H.264/H265│  │ • NDI recv    │
│ • GPU upload│  │ • SRT/RTMP   │  │ • NDI send    │
└─────────────┘  └──────────────┘  └───────────────┘
```

### Inter-Thread Communication
- **UI → Render**: `std::atomic<>` flags, lock-free scene snapshots
- **UI → Audio**: `std::atomic<float>` for volume/mute, `AudioEffectChain::Snapshot` for DSP params
- **Decode → Render**: Triple-buffer with atomic index swap
- **Audio callback**: Lock-free ring buffer reads, no heap allocation
- **Remote → UI**: Qt signals queued across threads

---

## OpenGL Pipeline

### Render Pass Order
1. **Source Upload** — decode frames → GPU textures (`GL_TEXTURE_2D`)
2. **Effect Pass** — per-layer effects (LUT, chroma key, blur, color grading)
3. **Composite Pass** — layer blending with 18 blend modes, z-order, opacity
4. **Transition Pass** — PVW→PGM transition (dissolve, wipe, slide, push, zoom, stinger)
5. **Output Pass** — final framebuffer → output windows, NDI, recording, virtual camera

### HDR Pipeline (v3.0.0)
- FBO format: `GL_RGBA16F` (HDR) or `GL_RGBA8` (SDR)
- PQ EOTF shader: linearizes ST 2084 encoded data
- Compositing in linear light (BT.2020 or DCI-P3 gamut)
- Tone mapping: Reinhard Extended / ACES Filmic / Hable before output
- PQ OETF shader: re-encodes for HDR display output

### Blend Modes (18)
Normal, Multiply, Screen, Overlay, Darken, Lighten, Color Dodge, Color Burn, Hard Light, Soft Light, Difference, Exclusion, Hue, Saturation, Color, Luminosity, Mask Alpha, Mask Luminance.

---

## FFmpeg Integration

### Decode Pipeline
```
File → avformat_open_input → av_read_frame → avcodec_send_packet
    → avcodec_receive_frame → sws_scale (to RGBA) → GL texture upload
```

### Encode Pipeline
```
GL read pixels → sws_scale (RGBA→YUV) → avcodec_send_frame
    → avcodec_receive_packet → av_interleaved_write_frame → File/SRT/RTMP
```

### Supported Codecs
- **Decode**: All FFmpeg 8.0 codecs (H.264, H.265, VP8, VP9, AV1, ProRes, DNxHD, etc.)
- **Encode**: H.264 (`libx264`), H.265 (`libx265`), NVENC (`h264_nvenc`, `hevc_nvenc`)

---

## Audio Pipeline

```
┌──────────┐    ┌──────────────┐    ┌─────────────────────────────┐
│ Decode   │───▶│ Ring Buffer  │───▶│ DSP Chain (per channel)     │
│ (FFmpeg) │    │ (lock-free)  │    │ EQ → Compress → Limit → Delay│
└──────────┘    └──────────────┘    └──────────────┬──────────────┘
                                                   │
                                    ┌──────────────▼──────────────┐
                                    │ Volume / Pan / Mute / Solo  │
                                    └──────────────┬──────────────┘
                                                   │
                                    ┌──────────────▼──────────────┐
                                    │ Mix Bus (sum all channels)  │
                                    └──────────────┬──────────────┘
                                                   │
                                    ┌──────────────▼──────────────┐
                                    │ WASAPI Output (event-driven)│
                                    └─────────────────────────────┘
```

### DSP Effects (v3.0.0)
| Effect | Algorithm | Key Parameters |
|---|---|---|
| **EQ** | 8-band biquad IIR | Frequency, gain, Q, filter type ×8 |
| **Compressor** | Feed-forward RMS | Threshold, ratio, attack, release, makeup, knee |
| **Limiter** | Brickwall peak | Ceiling, release (0.1ms attack fixed) |
| **Delay** | Circular buffer | Time (0–2s), feedback, wet/dry mix |

---

## Remote Control API (v3.0.0)

### Architecture
- **WebSocket** (port 9800): Persistent connection, bi-directional, event broadcasting
- **REST** (port 9801): Stateless HTTP, CORS enabled, JSON request/response
- Conditional build — requires `Qt6::WebSockets`

### Command Set (15 commands)
| Command | Description |
|---|---|
| `getStatus` | Current program/preview scene, recording/streaming state |
| `cut` | Instant Cut transition |
| `autoTransition` | Timed Auto transition |
| `setProgramScene` | Switch program scene by name |
| `setPreviewScene` | Switch preview scene by name |
| `getScenes` | List all scenes |
| `setMasterVolume` | Set master volume (0.0–1.0) |
| `setMasterMuted` | Mute/unmute master |
| `setChannelVolume` | Set channel volume by index |
| `setChannelMuted` | Mute/unmute channel by index |
| `getAudioState` | Full audio mixer state |
| `startRecording` | Start recording |
| `stopRecording` | Stop recording |
| `startStreaming` | Start streaming |
| `stopStreaming` | Stop streaming |

### Events (broadcast to all WebSocket clients)
`sceneChanged`, `transitionStarted`, `transitionCompleted`, `audioLevelUpdate`

---

## Design Patterns

| Pattern | Usage |
|---|---|
| **Observer** | Qt signals/slots for all module communication |
| **Strategy** | Blend mode per layer, transition type per mix |
| **Factory** | `MediaSource::create()` based on source type |
| **Singleton** | None — all objects are owned by `Application` |
| **RAII** | OpenGL resources, FFmpeg contexts, WASAPI streams |
| **Triple Buffer** | Decode → render frame handoff |
| **Ring Buffer** | Audio sample transport |
| **Snapshot** | Lock-free config reads (audio DSP params, scene state) |
| **Command** | RemoteControlServer command dispatch map |
| **State Machine** | Application lifecycle states (Init → Ready → Running → Shutdown) |

---

## Coding Conventions

### Naming
- **Classes**: `PascalCase` (e.g., `AudioEffectChain`)
- **Methods**: `camelCase` (e.g., `processBlock()`)
- **Members**: `m_camelCase` (e.g., `m_enabled`)
- **Constants**: `UPPER_SNAKE_CASE` or `constexpr` (e.g., `MAX_BANDS`)
- **Namespaces**: `lowercase` (e.g., `audio`, `compositing`, `remote`)

### Headers
- `#pragma once` — no include guards
- Forward-declare wherever possible
- Include order: same-module, project, Qt, STL, third-party

### Thread Safety
- Hot-path parameters: `std::atomic<float>` / `std::atomic<bool>`
- Complex state: snapshot-copy pattern (write under lock, read lock-free)
- Never call `new` / `delete` in render or audio callbacks
- WASAPI and render callbacks must be wait-free

### Memory
- Smart pointers: `std::unique_ptr` everywhere, `std::shared_ptr` only where shared ownership is required
- Pre-allocated buffers for all real-time paths
- No STL containers in hot paths (pre-allocated ring buffers and fixed arrays)

### Error Handling
- `qWarning()` / `qCritical()` for recoverable errors
- `Q_ASSERT` for developer-time invariants
- Graceful degradation: missing features log a warning and disable themselves

---

## Shutdown Order

```
1.  Stop streaming
2.  Stop recording
3.  Stop remote control server
4.  Stop MIDI control surfaces
5.  Stop animation timelines
6.  Stop render timer
7.  Flush MixBus
8.  Release output windows
9.  Release NDI outputs
10. Stop WASAPI engine
11. Release audio channels
12. Release decode workers
13. Release GPU resources (FBO pool, textures, shader cache)
14. Release FFmpeg contexts
15. Destroy Application
```

---

## Known Limitations

| Area | Limitation | Status |
|---|---|---|
| GPU | Requires OpenGL 3.3+, no Vulkan/Metal path yet | Open |
| Audio | WASAPI only (no ASIO, CoreAudio, ALSA) | Open |
| NDI | Requires NDI SDK runtime installed separately | By design |
| DeckLink | Windows only (Blackmagic Desktop Video) | Open |
| AJA | Windows only (NTV2 SDK) | Open |
| Remote | Requires Qt6::WebSockets — disabled without it | By design |
| HDR | No HDR metadata passthrough to display yet | Open |
| Streaming | RTMP/SRT only — no HLS, DASH | Open |
| 8K | Experimental — requires RTX 4090+ | Open |
