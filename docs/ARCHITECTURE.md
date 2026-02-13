# LEDWall Pro Mixer — Software Architecture

> Version: **2.0.0** · Last updated: February 2026
>
> Comprehensive developer reference for the LEDWall Pro Mixer codebase.
> Covers every module, class, thread model, build system, and coding convention.

---

## Table of Contents

1. [Architecture Principles](#architecture-principles)
2. [Module Map](#module-map)
3. [Source Tree](#source-tree)
4. [Thread Model](#thread-model)
5. [Module Reference](#module-reference)
6. [OpenGL Pipeline](#opengl-pipeline)
7. [FFmpeg Integration](#ffmpeg-integration)
8. [Audio Pipeline](#audio-pipeline)
9. [Control Surface Architecture](#control-surface-architecture)
10. [Build System](#build-system)
11. [Shutdown Order](#shutdown-order)
12. [Design Patterns](#design-patterns)
13. [Coding Conventions](#coding-conventions)
14. [Known Architectural Limitations](#known-architectural-limitations)

---

## Architecture Principles

| Principle | Description | Impact |
|---|---|---|
| **GPU-First** | All graphics operations execute on the GPU | Performance |
| **Zero-Copy** | Minimize CPU↔GPU transfers | Latency |
| **Thread Separation** | UI, decode, render, audio, encode on dedicated threads | Responsiveness |
| **Modularity** | Independent components with clean interfaces | Maintainability |
| **Fail-Safe** | Every error handled, never crash | Stability |
| **RAII** | Resource lifetimes tied to scope via smart pointers | Reliability |
| **Conditional Compilation** | Optional SDKs (FFmpeg, NDI, DeckLink, ONNX) guarded by `#ifdef` | Portability |

---

## Module Map

```
+---------------------------------------------------------------------------+
|                              UI Layer (Qt 6.6)                            |
|  MainWindow . 18 Sidebar Pages . VideoViewport . PreviewProgramWidget     |
|  AudioMixerWidget . SceneManagerWidget . TBarWidget . GizmoOverlay        |
|  KeyframeTimelineWidget . MediaPoolWidget . OutputConfigDialog            |
+---------------------------------------------------------------------------+
|                          Application Controller                           |
|  Application . Lifecycle . Signal Routing . Config . Snapshot Timer       |
+---------------+-----------------------------+-----------------------------+
|  Compositing  |  MixBus . Compositor . Scene|  Animation                  |
|               |  Layer . Transition . PIP   |  KeyframeAnimation          |
|               |  StingerPlayer . Gizmo      |                             |
+---------------+-----------------------------+-----------------------------+
|                              Audio Engine                                 |
|  AudioBackend (WASAPI) . AudioBuffer (SPSC) . AudioChannel (VU)          |
|  AudioMixer (AFV) . AudioSync (drift correction)                         |
+---------------------------------------------------------------------------+
|                              Video Engine                                 |
|  VideoEngine . VideoDecoder (FFmpeg/HW) . InputManager . 8 InputSources  |
|  HWAccelManager . CodecManager . CaptureDeviceManager . DeviceProfiles   |
|  ProVideoIOManager . DeckLinkInput/Output . AJAInputSource               |
|  NDIManager . NDIInputSource . NDIOutput                                 |
+---------------------------------------------------------------------------+
|                             Display and Output                            |
|  DisplayManager . FullscreenOutputWindow . OutputWindowManager            |
|  OutputTarget . OutputRouter . LEDWallMapper . VirtualOutput              |
|  MultiViewRenderer . LEDControllerProfiles                               |
+---------------------------------------------------------------------------+
|                             Effects Engine                                |
|  Effect (base) . EffectFactory . ColorGrading . Keying . BlurSharpen     |
|  LUTEffect . AIEffect (compiled into effects lib)                        |
+---------------------------------------------------------------------------+
|                          Recording and Streaming                          |
|  Encoder (FFmpeg H264/H265/NVENC) . RecordingEngine                      |
|  StreamOutput (RTMP/SRT)                                                  |
+---------------------------------------------------------------------------+
|                            Control Surfaces                               |
|  MIDIManager (WinMM) . MIDIMapping (Learn) . MIDILEDFeedback            |
|  HIDControllerManager . StreamDeckProvider . XKeysProvider                |
|  ShuttleProvider . MacroEngine (20+ actions)                              |
+---------------------------------------------------------------------------+
|                              AI Processing                                |
|  AIProcessor (ONNX Runtime) . Bilateral Denoise (CPU fallback)           |
+---------------------------------------------------------------------------+
|                              Core Services                                |
|  Logger . ConfigManager . SystemInfo . PerformanceMonitor                |
|  ErrorRecoveryManager . ProjectManager . UndoManager . MediaPool         |
|  DependencyManager . WindowsSystemGuard                                  |
+---------------------------------------------------------------------------+
|                               GPU Layer                                   |
|  GPUManager (DXGI) . ShaderManager (GLSL 330)                            |
+---------------------------------------------------------------------------+
|                          Hardware Abstraction                              |
|  FFmpeg 8.0 . OpenGL 3.3+ . WASAPI . DirectShow . DXGI . WinMM . HID   |
+---------------------------------------------------------------------------+
```


---

## Source Tree

```
src/
+-- main.cpp                          Application entry point
+-- application.h/cpp                 Top-level orchestrator
|
+-- core/                             Core services (18 files)
|   +-- logger                        Thread-safe logging (atomic level)
|   +-- config_manager                JSON config load/save (mutex + flush)
|   +-- system_info                   CPU/RAM/GPU/OS detection
|   +-- performance_monitor           Real-time CPU/GPU/memory tracking
|   +-- error_recovery_manager        Crash recovery and watchdog
|   +-- project_manager               Save/load .lwpm project files
|   +-- undo_manager                  Undo/redo command stack
|   +-- media_pool                    Centralized media asset library
|   +-- dependency_manager            Third-party dependency detector
|   +-- windows_system_guard          Windows service/registry protection
|   +-- midi_manager                  MIDI device I/O (WinMM)
|   +-- midi_mapping                  MIDI CC/note to action mapping
|   +-- midi_led_feedback             LED state diff to controller LEDs
|   +-- hid_controller_manager        HID polling and hot-plug
|   +-- stream_deck_provider          Elgato Stream Deck (5 models)
|   +-- xkeys_provider                X-Keys XK-24/XK-60 LED control
|   +-- shuttle_provider              ShuttlePRO v2 jog/shuttle
|   \-- macro_engine                  Scriptable action sequences
|
+-- gpu/                              GPU management (2 files)
|   +-- gpu_manager                   DXGI enumeration, tier system
|   \-- shader_manager                GLSL compile/link/cache
|
+-- video/                            Video engine (21 + 1 header-only)
|   +-- video_engine                  Master video pipeline
|   +-- video_decoder                 FFmpeg demux/decode/HW accel
|   +-- video_frame                   (header) Multi-plane frame struct
|   +-- hw_accel_manager              HW decoder selection
|   +-- device_profiles               Per-brand capture profiles
|   +-- input_source                  Abstract base (8 types, state machine)
|   +-- input_manager                 Source CRUD + signal routing
|   +-- file_input_source             Video file playback
|   +-- image_input_source            Still image (19 formats, animated GIF)
|   +-- audio_input_source            Audio file with waveform viz
|   +-- color_input_source            Solid color generator
|   +-- test_pattern_source           6 broadcast test patterns
|   +-- capture_device_source         DirectShow live capture
|   +-- capture_device_manager        DirectShow enumeration + hot-plug
|   +-- codec_manager                 FFmpeg codec inventory
|   +-- pro_video_io_manager          Pro video I/O orchestrator
|   +-- decklink_input_source         Blackmagic DeckLink capture
|   +-- decklink_output               Blackmagic DeckLink playout
|   +-- aja_input_source              AJA NTV2 capture scaffold
|   +-- ndi_manager                   NDI SDK dynamic loader + discovery
|   +-- ndi_input_source              NDI network capture
|   \-- ndi_output                    NDI network sender
|
+-- display/                          Display and output (9 + 1 header)
|   +-- display_manager               Monitor enumeration, hot-plug
|   +-- output_device                 (header) Output device descriptor
|   +-- fullscreen_output_window      Borderless OpenGL output
|   +-- output_window_manager         8-slot output manager
|   +-- output_target                 Per-output FBO + crop/calibration
|   +-- output_router                 Frame routing to destinations
|   +-- led_wall_mapper               Panel pixel mapping + bezel comp
|   +-- led_controller_profiles       LED controller presets
|   +-- virtual_output                Spout/NDI/Virtual Webcam
|   \-- multi_view_renderer           Multi-view grid (FBO, tally, labels)
|
+-- audio/                            Audio engine (5 + 1 header)
|   +-- audio_types                   (header) Constants, SampleFormat, utils
|   +-- audio_buffer                  Lock-free SPSC ring buffer
|   +-- audio_backend                 WASAPI event-driven backend
|   +-- audio_channel                 Per-source volume/pan/mute/VU
|   +-- audio_mixer                   Multi-channel mix + AFV
|   \-- audio_sync                    A/V drift correction
|
+-- effects/                          Effects engine (7 + 1 header)
|   +-- effect                        Abstract base class
|   +-- effect_factory                Create effects by type
|   +-- color_grading                 Lift/Gamma/Gain
|   +-- keying                        Chroma key / luma key
|   +-- blur_sharpen                  Gaussian blur / sharpen
|   +-- lut_effect                    3D LUT (.cube / .3dl)
|   +-- utility_effects               Crop, Border, Shadow, Deinterlace, MotionBlur
|   \-- (ai_effect)                   AI effect (in effects lib)
|
+-- compositing/                      Compositing engine (8 files)
|   +-- layer                         Single layer (transform, blend)
|   +-- scene                         Layer collection with z-order
|   +-- compositor                    OpenGL FBO pipeline
|   +-- transition                    14 transitions + T-Bar
|   +-- mix_bus                       PVW/PGM orchestrator
|   +-- transform_gizmo              On-screen transform handles
|   +-- pip_presets                   PIP layout presets
|   \-- stinger_player               Animated stinger transitions
|
+-- animation/                        Animation system (1 file)
|   \-- keyframe_animation           Keyframe engine with easing
|
+-- recording/                        Recording and streaming (3 files)
|   +-- encoder                       FFmpeg H264/H265/NVENC encoder
|   +-- recording_engine              Record output to file
|   \-- stream_output                 RTMP/SRT streaming
|
+-- ai/                               AI processing (1 file)
|   \-- ai_processor                  ONNX Runtime + CPU fallback
|
+-- shaders/                          GLSL (3 files, loaded at runtime)
|   +-- vertex_shader.glsl            Transform pipeline, instancing
|   +-- fragment_shader.glsl          16 blend modes, color grading, LED
|   \-- compute_ai_upscale.glsl       Compute shader AI upscaling
|
\-- ui/                               User interface (31 + 16 pages)
    +-- main_window                   Main application window
    +-- video_viewport                OpenGL video preview
    +-- preview_program_widget        Dual PVW/PGM view
    +-- ... (14 more top-level widgets)
    \-- pages/                        18 sidebar pages
        +-- input_manager_page
        +-- output_manager_page
        +-- ... (16 more pages)
        \-- macro_page
```

### Library Summary

| Module | .cpp | .h | CMake Library | Key Dependencies |
|---|---|---|---|---|
| core | 18 | 18 | core STATIC | Qt6::Core, Qt6::Network, psapi, dxgi, winmm, hid |
| gpu | 2 | 2 | gpu STATIC | core, Qt6::OpenGL, dxgi |
| video | 21 | 22 | video STATIC | core, gpu, FFmpeg, DeckLink/AJA/NDI (optional) |
| display | 9 | 10 | display STATIC | core, gpu, video, Qt6::Widgets |
| audio | 5 | 6 | audio STATIC | core, Qt6::Core, ole32, uuid |
| effects | 7 | 6 | effects STATIC | core, Qt6::OpenGL |
| compositing | 8 | 8 | compositing STATIC | core, video, display, effects |
| animation | 1 | 1 | animation STATIC | core, compositing |
| recording | 3 | 3 | recording STATIC | core, FFmpeg (optional) |
| ai | 1 | 1 | ai STATIC | core, gpu, ONNX Runtime (optional) |
| ui | 31 | 30 | ui STATIC | all modules, Qt6::Widgets |
| **Total** | **108** | **108** | **12 static libs + 1 exe** | |


---

## Thread Model

```
+------------------------------------------------------------------+
| MAIN THREAD (Qt Event Loop)                                      |
|  Priority: Normal                                                |
|  Owns: MainWindow, all QWidgets, signal/slot routing             |
|  Rule: NEVER block > 5ms                                         |
+------------------------------------------------------------------+
| RENDER THREAD (MixBus QTimer tick)                               |
|  Priority: High                                                  |
|  Owns: QOpenGLContext (shared), Compositor, FBOs, textures       |
|  Budget: < 16.67ms per frame at 60 fps                           |
+------------------------------------------------------------------+
| AUDIO RT THREAD (WASAPI render callback)                         |
|  Priority: THREAD_PRIORITY_TIME_CRITICAL                         |
|  Budget: < buffer duration (typically 10ms)                      |
|  Rule: NO mutex lock, NO allocation, NO I/O                     |
|  Uses: tryLock() for mixer, silence fallback on contention       |
+------------------------------------------------------------------+
| DECODE THREAD(s) (1 per active source)                           |
|  Priority: Above Normal                                          |
|  Owns: AVCodecContext, AVFormatContext per source                |
+------------------------------------------------------------------+
| ENCODE THREAD (recording/streaming)                              |
|  Priority: Below Normal                                          |
|  Owns: AVCodecContext (encoder), output muxer                    |
+------------------------------------------------------------------+
| NDI CAPTURE THREAD (per NDI source)                              |
|  Priority: Normal                                                |
|  Owns: NDIlib_recv_instance_t                                    |
+------------------------------------------------------------------+
| HID POLLING THREAD (100ms timer in HIDControllerManager)         |
|  Priority: Normal                                                |
|  Operations: SetupDiGetClassDevs, VID/PID match, hot-plug       |
+------------------------------------------------------------------+
```

### Frame Budget (60 fps = 16.67ms)

```
16.67ms total
+-- Decode:        2ms  (NVDEC) / 5ms (CPU)
+-- Texture upload: 1ms  (glTexSubImage2D per plane)
+-- Layer render:   3ms  (per-layer FBO + effects)
+-- Compositing:    2ms  (blend all layers)
+-- Output adapt:   1ms  (resize per output target)
+-- Present:        1ms  (swap / blit)
\-- Safety margin:  5ms
```

### Real-Time Audio Safety Rules

1. **No QMutex::lock()** on RT thread -- use tryLock() with silence fallback
2. **No heap allocation** -- pre-allocated buffers only
3. **No I/O or logging** -- only compute
4. **Atomic-only** state reads (volume, pan, mute, solo)
5. **Callback is immutable** during playback -- set once before start()


---

## Module Reference

### Application Controller (src/application.h/cpp)

Top-level orchestrator. Manages lifecycle of all subsystems.

**Startup sequence:**
1. loadConfiguration()
2. initializeManagers(): GPUManager, VideoEngine, DisplayManager, OutputWindowManager, AIProcessor, MixBus, AudioMixer, RecordingEngine, MIDIManager, HIDControllerManager, MacroEngine
3. create MainWindow, initialize(), connectSignals()
4. start snapshot timer (1s interval), show()

**Shutdown sequence (reverse order):**
stop timer, MainWindow, MacroEngine, HIDControllerManager, MIDIManager, RecordingEngine, AudioMixer, MixBus, AIProcessor, OutputWindowManager.closeAll(), DisplayManager, VideoEngine, GPUManager, ConfigManager.save()

**Design:** shared_ptr for engine/manager (shared with UI), unique_ptr for ConfigManager and MainWindow.

### Core Module (src/core/)

**Logger** -- Thread-safe logging with std::atomic<Level> global level. 4 levels: Debug/Info/Warning/Error. UTC ISO 8601 timestamps.

**ConfigManager** -- JSON config (QJsonDocument). Mutex-protected. write() return value checked with QFile::flush().

**ErrorRecoveryManager** -- Subsystem health tracking. Thread-safe with QMutex. kSubsystemCount tied to enum. initialize() return validated. All signals (`fatalError`, `healthChanged`, `swFallbackActivated`) emitted outside mutex scope to prevent deadlock.

**ProjectManager** -- Save/load .lwpm project files (JSON). Scenes, layers, source references.

**UndoManager** -- Command-pattern undo/redo stack with compound commands.

**MediaPool** -- Centralized media library. FFmpeg probing for metadata. Grid icon view with drag-and-drop.

**DependencyManager** -- DLL/Registry/Process/PATH detection. QNetworkAccessManager download + SHA-256. Transfer timeout 60s. Silent install.

**WindowsSystemGuard** -- atexit registered once (static guard prevents re-registration).

**PerformanceMonitor** -- Real-time CPU/GPU/memory tracking via DXGI.

### GPU Module (src/gpu/)

**GPUManager** -- DXGI adapter enumeration. Auto-selects discrete GPU by highest VRAM. GPU tier system:

| Tier | VRAM | Decode Threads | Texture Pool | HW Decode |
|---|---|---|---|---|
| Ultra | >= 8 GB | 8 | 1024 MB | Yes |
| High | 4-8 GB | 6 | 512 MB | Yes |
| Medium | 2-4 GB | 4 | 256 MB | Yes |
| Low | < 2 GB | 2 | 128 MB | No |

Force discrete GPU exports: NvOptimusEnablement=1, AmdPowerXpressRequestHighPerformance=1.

**ShaderManager** -- Compile/link/cache GLSL programs. Built-in inline: YUV420P->RGB (BT.709), NV12->RGB, RGBA passthrough.

### Video Module (src/video/)

**VideoDecoder** -- FFmpeg demux/decode. Multi-threaded (FF_THREAD_FRAME | FF_THREAD_SLICE). HW accel via tryOpenHWCodec() (NVDEC/D3D11VA/AMF/QSV fallback to SW). EOF flush state (m_flushing) drains all buffered frames. Pixel formats: YUV420P, NV12, YUV422P, YUV444P, P010LE, YUYV422, UYVY422, GRAY8, RGB/RGBA/BGR/BGRA.

**HWAccelManager** -- Probes 8 codecs x 4 HW suffixes. Vendor priority: NVIDIA=NVDEC(100)->D3D11VA(80), AMD=D3D11VA(100)->AMF(80), Intel=QSV(100)->D3D11VA(80).

**InputSource** -- Abstract base. State machine: Created->Opening->Ready->Streaming->Stopped->Closed(+Error). 8 types. Atomic state. FPS metering.

**8 Concrete Sources:**
- FileInputSource: All FFmpeg codecs, seek, autoloop, HW decode
- ImageInputSource: 19 formats, animated GIF, RGBA32
- AudioInputSource: 18 formats, waveform viz, atomic VU
- ColorInputSource: Solid color, mutex-protected, 1 fps
- TestPatternSource: 6 patterns (SMPTE, ColorBars, Gradient, Grid, Checkerboard, White)
- CaptureDeviceSource: DirectShow live capture with device profiles
- NDIInputSource: NDI network capture via dynamic SDK
- DeckLinkInputSource: Blackmagic DeckLink COM callback, UYVY/V210

**CaptureDeviceManager** -- DirectShow COM enumeration. Brand detection for 7 brands. Hot-plug with devicesChanged() signal.

**DeviceProfiles** -- Per-brand settings (Blackmagic UYVY422/512M, Elgato NV12/256M, Roland YUYV422, Focusrite ASIO, Behringer ASIO).

### Display Module (src/display/)

**DisplayManager** -- QScreen enumeration. 250ms debounce hot-plug. Stable MD5 physical IDs. Config cache survives unplug/replug. Thread-safe (QMutex).

**FullscreenOutputWindow** -- QOpenGLWidget borderless fullscreen. swapInterval(0). 8 test patterns. Identify overlay. Null guard for windowHandle().

**OutputWindowManager** -- 8 slots. FeedRole guard (Preview silently rejected). GPU-tier performance hints. JSON save/load. Hot-plug closes orphaned windows.

**MultiViewRenderer** -- FBO-rendered grid. Tally borders. Label texture cache (QHash<QString, uint32_t>). 6 layout presets.

**OutputTarget/LEDWallMapper/OutputRouter/VirtualOutput** -- Independent FBO per output, panel pixel mapping with bezel compensation, frame routing to all destinations, Spout/NDI/VirtualWebcam output (conditional compile per SDK).

### Audio Module (src/audio/)

**AudioBuffer** -- Lock-free SPSC. Power-of-two. alignas(64) atomics for false-sharing prevention.

**AudioBackend** -- WASAPI shared mode, event-driven. THREAD_PRIORITY_TIME_CRITICAL. Callback immutable during playback. CoUninitialize() on shutdown.

**AudioChannel** -- Atomic volume/pan/mute/solo. VU: RMS+peak (dB) with 2s hold, 26 dB/s falloff. Clipping at -0.1 dB.

**AudioMixer** -- Hot path uses tryLock() -- silence fallback on contention. AFV: PGM=1.0, PVW=transitionProgress, others=0.0. Pre-allocated `m_channelBuffer` for mix operations.

**AudioSync** -- 16-sample moving average. Modes: Locked(<5ms), SpeedAdjust(20-50ms, +/-2%), FrameSkip(50-200ms), HardResync(>200ms).

### Compositing Module (src/compositing/)

**Layer** -- 16 BlendMode values matching GLSL. LayerTransform (pos, scale, rotation, anchor, crop). Atomics for scalars, QMutex for transform. UUID IDs.

**Scene** -- Z-ordered layer collection. Solo support. JSON serialization with sourceLookup callback.

**Compositor** -- Offscreen OpenGL with shared context. Dual FBO. Inline GLSL 330 with YUYV/UYVY shaders. Texture pool (32 max). compose(Scene*) -> CompositeFrame, blend(A,B,progress), readback() -> QImage. applyEffectChain() with ping-pong FBOs and QVariantList uniform support for vec2/vec3/vec4.

**Transition** -- 14 types + Cut. 5 easing curves. Auto with QElapsedTimer. Manual T-Bar mode.

**MixBus** -- Render tick: compose(PGM) -> if transition -> compose(PVW) -> blend -> emit programFrameReady. On completion -> swapPreviewProgram(). Scene IDs read under single mutex to prevent TOCTOU races. `cut()` and `autoTransition()` lock before reading scene IDs.

### Effects Module (src/effects/)

**Effect** -- Abstract base. Static atomic ID with CAS loop (prevents collision after reload).

**Concrete effects:** ColorGrading (Lift/Gamma/Gain GLSL), Keying (chroma key GPU), BlurSharpen (Gaussian), LUTEffect (.cube/.3dl → GL_TEXTURE_3D), AIEffect (ONNX wrapper), UtilityEffects (CropEffect, BorderEffect, ShadowEffect, DeinterlaceEffect, MotionBlurEffect — all with GLSL shaders).

### Recording Module (src/recording/)

**Encoder** -- FFmpeg H264/H265/NVENC. Configurable bitrate/resolution/preset.

**RecordingEngine** -- Captures composited program output to file.

**StreamOutput** -- RTMP/SRT via FFmpeg muxer. Audio PTS via m_audioSamplesSubmitted atomic.

### AI Module (src/ai/)

**AIProcessor** -- ONNX Runtime conditional. Async worker thread. CPU bilateral denoise fallback (wSum==0 guard). Compute shader integration.

### Control Surface Architecture

**MIDIManager** -- WinMM API. midiInReset() before midiInClose(). Akai APC40/Mini profiles.

**MIDIMapping** -- MIDI Learn mode. Per-action routing table.

**MIDILEDFeedback** -- LED state diff tracking (QHash<int,int> m_prevLedState). Only sends changes.

**HIDControllerManager** -- VID/PID polling (SetupDi). 100ms interval. devicesChanged() emits only on actual change.

**StreamDeckProvider** -- 5 models. BMP/JPEG button images. CreateFile without FILE_FLAG_OVERLAPPED.

**XKeysProvider** -- XK-24/XK-60. Per-key LED backlight. Same synchronous I/O pattern.

**ShuttleProvider** -- ShuttlePRO v2. Jog, shuttle ring, 15 buttons.

**MacroEngine** -- 20+ action types. Negative parameter index guard. Dispatches to MixBus, AudioMixer, RecordingEngine.


---

## OpenGL Pipeline

### Context Setup

- Minimum: OpenGL 3.3 Core Profile
- Runtime detection with fallback (compute shaders optional, require 4.3+)
- QOpenGLContext::setShareContext() for texture sharing between Compositor and outputs
- QSurfaceFormat: double buffer, swapInterval(0), 24-bit depth, 8-bit stencil

### Render Pipeline

```
1. TEXTURE UPLOAD (per active source)
   +-- YUV420P: 3x glTexSubImage2D (Y=GL_R8, U=GL_R8, V=GL_R8)
   +-- NV12:    2x glTexSubImage2D (Y=GL_R8, UV=GL_RG8)
   +-- RGBA32:  1x glTexSubImage2D (GL_RGBA)
   \-- BGRA32:  1x glTexSubImage2D (GL_BGRA)

2. PER-LAYER RENDERING -> Primary FBO
   +-- Bind layer texture
   +-- Set transform matrix (translate -> anchor -> rotate -> scale)
   +-- Fragment shader: sample + crop discard + tint + opacity + blend
   \-- Draw fullscreen quad (VAO/VBO, 2 triangles)

3. COMPOSITING (ping-pong FBO for blend modes)
   +-- Layer 0 -> FBO A
   +-- Layer 1 -> Read FBO A + Layer 1 -> blend -> FBO B
   +-- Layer 2 -> Read FBO B + Layer 2 -> blend -> FBO A
   \-- ... alternate until all layers composed

4. TRANSITION (if active)
   +-- Compose Preview scene -> secondary FBO
   +-- Blend fragment: mix(programTex, previewTex, progress)
   \-- Output blended texture

5. OUTPUT DISTRIBUTION
   +-- FullscreenOutputWindow: blit shader -> swap buffers
   +-- MultiViewRenderer: FBO grid with tally + labels
   +-- RecordingEngine: glReadPixels -> encoder queue
   \-- StreamOutput: glReadPixels -> RTMP/SRT muxer
```

### Shader Inventory

| Shader | Type | Location | Purpose |
|---|---|---|---|
| Layer vertex | Vertex 330 | Inline compositor.cpp | Transform matrix, quad |
| Layer fragment | Fragment 330 | Inline compositor.cpp | Crop, tint, 12 blend modes |
| Blend fragment | Fragment 330 | Inline compositor.cpp | Dissolve mix transitions |
| YUV420->RGB | Fragment 330 | Inline shader_manager.cpp | BT.709 conversion |
| NV12->RGB | Fragment 330 | Inline shader_manager.cpp | BT.709, dual-plane |
| Passthrough | Vertex/Frag | Inline shader_manager.cpp | Simple texture display |
| Blit | Vertex/Frag | Inline fullscreen_output_window.cpp | Output window blit |
| vertex_shader.glsl | Vertex | src/shaders/ | Advanced transform + LED |
| fragment_shader.glsl | Fragment | src/shaders/ | 16 blends + grading + LED |
| compute_ai_upscale.glsl | Compute 430 | src/shaders/ | AI upscaling, denoise |


---

## FFmpeg Integration

### Conditional Compilation

```cmake
option(ENABLE_FFMPEG "Enable FFmpeg support" ON)
if(ENABLE_FFMPEG)
    file(GLOB FFMPEG_SEARCH_DIRS "${CMAKE_SOURCE_DIR}/third_party/ffmpeg/ffmpeg-*")
    list(GET FFMPEG_SEARCH_DIRS 0 FFMPEG_ROOT)
    # IMPORTED targets: avcodec, avformat, avutil, swscale, swresample, avfilter
    add_compile_definitions(HAVE_FFMPEG)
    # DLL auto-copy post-build on Windows
endif()
```

### Libraries Used

| Library | Purpose |
|---|---|
| libavformat | Container demuxing (open, read, seek) |
| libavcodec | Video/audio decoding and encoding |
| libavutil | Frame management, pixel formats, HW contexts |
| libswscale | Pixel format conversion (fallback) |
| libswresample | Audio resampling |

### Decode Pipeline

```
avformat_open_input -> avformat_find_stream_info
-> av_find_best_stream (video + audio)
-> tryOpenHWCodec (NVDEC -> D3D11VA -> AMF -> QSV -> Software)
-> avcodec_open2 (FF_THREAD_FRAME | FF_THREAD_SLICE)

Per-frame:
  av_read_frame -> avcodec_send_packet -> avcodec_receive_frame
  -> if HW format: av_hwframe_transfer_data (GPU->CPU)
  -> convert to VideoFrame -> emit to consumer

EOF flush (m_flushing state):
  avcodec_send_packet(nullptr) -> drain all buffered frames
```

### Encode Pipeline

```
Setup:
  avformat_alloc_output_context2 -> avcodec_find_encoder
  -> configure (bitrate, resolution, preset)
  -> avcodec_open2 -> avformat_write_header

Per-frame:
  QImage readback -> sws_scale (RGB->YUV)
  -> avcodec_send_frame -> avcodec_receive_packet
  -> av_interleaved_write_frame

Audio:
  m_audioSamplesSubmitted atomic counter for independent PTS
```

---

## Audio Pipeline

```
Source decode threads (FFmpeg audio decode -> float32 PCM)
       |         |         |
       v         v         v
  +----------+----------+----------+
  |Channel 1 |Channel 2 |Channel 3 |  AudioChannel
  | SPSC buf | SPSC buf | SPSC buf |  (lock-free ring)
  | vol/pan  | vol/pan  | vol/pan  |
  | VU meter | VU meter | VU meter |
  +----+-----+----+-----+----+-----+
       |          |          |
       +----------+----------+
                  |
  +-------------------------------+
  | AudioMixer::renderCallback()  |  (RT thread)
  | tryLock(mutex) -> mix channels|  <- never blocks
  | AFV gain per channel          |
  | Master volume + clamp         |
  +---------------+---------------+
                  |
  +-------------------------------+
  | AudioBackend (WASAPI)         |
  | Event-driven render thread    |
  | GetBuffer -> callback -> Rel  |
  +-------------------------------+
                  |
            WASAPI Output

  AudioSync runs in parallel:
    reportDrift(audioPTS, videoPTS) -> moving avg -> correctionFactor
```


---

## Build System

### CMake Structure

12 static libraries + 1 executable. Dependency graph:

```
core -> gpu -> video -> display -> compositing -> ui -> LEDWallProMixer.exe
  |              |                     |
  +-> audio      +-> effects           +-> animation
  +-> recording  +-> ai
```

### Build Commands

**Configure (Debug):**
```powershell
cmd /c "vcvarsall.bat x64 >nul 2>&1 && cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DENABLE_FFMPEG=ON -DCMAKE_PREFIX_PATH=C:/Qt/6.6.0/msvc2019_64"
```

**Build:**
```powershell
cmake --build build --config Debug --parallel 8
```

**VS Code Tasks:** Ctrl+Shift+B (Build Debug), Configure, Build Release, Clean, Run, Format Code.

### Optional SDK Flags

| Flag | Default | Description |
|---|---|---|
| ENABLE_FFMPEG | ON | FFmpeg video decode/encode |
| ENABLE_DECKLINK | OFF | Blackmagic DeckLink SDK |
| ENABLE_AJA | OFF | AJA NTV2 SDK |
| HAVE_NDI | Auto | NDI SDK (auto-detect) |
| HAVE_ONNXRUNTIME | Auto | ONNX Runtime (auto-detect) |
| HAVE_SPOUT | Auto | Spout SDK (auto-detect) |

---

## Shutdown Order

Correct sequence prevents dangling pointers and use-after-free:

```
Application::cleanup()
 1. Stop snapshot timer
 2. MacroEngine::stop()
 3. HIDControllerManager::stop()
 4. MIDIManager::close()          (midiInReset + midiInClose)
 5. RecordingEngine::stop()       (flush encoder, close file)
 6. StreamOutput::stop()          (flush network stream)
 7. AudioMixer::stop()            (stop render callback)
 8. AudioBackend::shutdown()      (CoUninitialize)
 9. MixBus::stop()                (stop render timer)
10. AIProcessor::shutdown()       (release ONNX session)
11. OutputWindowManager::closeAll() (destroy GL windows)
12. DisplayManager::shutdown()    (release screen cache)
13. VideoEngine::shutdown()       (stop decoders, close sources)
14. GPUManager::shutdown()        (release DXGI factory)
15. ConfigManager::save()         (persist final config)
```

---

## Design Patterns

| Pattern | Where | Motivation |
|---|---|---|
| **Observer** | Qt signals/slots between UI and engines | Decoupling |
| **Strategy** | InputSource base class, 8 concrete types | Extensibility |
| **Producer-Consumer** | Frame queue: decode -> render thread | Thread separation |
| **Object Pool** | Texture pool (32 max), frame recycling | Zero-alloc render |
| **RAII** | unique_ptr/shared_ptr everywhere | No leaks |
| **State Machine** | InputSource lifecycle, AudioSync modes | Controlled transitions |
| **Command** | UndoManager, macro actions | Undo/redo + scripting |
| **Factory** | EffectFactory, InputManager::add*() | Polymorphic creation |
| **Singleton** | DependencyManager, GPUManager | Global access |
| **Diff Update** | MIDILEDFeedback, MultiView label cache | Minimal I/O |

---

## Coding Conventions

### Naming

```cpp
namespace display {              // lowercase namespace
class DisplayManager {           // PascalCase classes
    void scanDisplays();         // camelCase methods
    int m_displayCount;          // m_ prefix for members
    bool isInitialized() const;  // is/has/can for booleans
    static int s_instanceCount;  // s_ prefix for statics
};
}
```

### Header Structure

```cpp
#pragma once
// 1. Standard library headers
// 2. Qt headers
// 3. Project headers (relative paths)

namespace module {
class MyClass : public QObject {
    Q_OBJECT
public:         // public interface first
signals:
public slots:
private slots:
private:        // implementation details
    int m_value;
};
} // namespace module
```

### Thread Safety

1. **Atomic** for simple scalars read cross-thread
2. **QMutex** for compound state (transform, config, tables)
3. **tryLock()** only on real-time audio thread
4. **Lock ordering** -- acquire in consistent order
5. **SPSC ring buffers** for lock-free audio transfer

### Memory Management

1. std::unique_ptr for exclusive ownership
2. std::shared_ptr for engine/manager shared with UI
3. Raw pointers only for non-owning Qt parent-child
4. OwnedVideoFrame for deep-copy frame ownership

### Error Handling

1. All initialize() return values checked
2. QMessageBox for critical errors (UI thread only)
3. qWarning() for recoverable degradation
4. Graceful fallback: HW decode -> SW, ONNX -> CPU bilateral

---

## Known Architectural Limitations

Documented trade-offs requiring significant refactoring:

| Area | Limitation | Mitigation | Status |
|---|---|---|---|
| Undo system | Raw pointers to layers/scenes | Needs ID-based lookup | Open |
| Compositor blend | glCopyTexSubImage2D per layer | Needs ping-pong FBO | Open |
| Context switches | Multiple makeCurrent per tick | Needs single render loop | Open |
| Texture upload | Synchronous glTexSubImage2D | PBO async (future) | Open |
| ~~EffectChain~~ | ~~No thread safety~~ | ~~Needs mutex~~ | **Fixed v2.0.0** |
| ~~YUYV/UYVY~~ | ~~No shader, Y-plane grayscale~~ | ~~Needs GLSL shader~~ | **Fixed v2.0.0** |
| ~~MixBus TOCTOU~~ | ~~Scene IDs read without lock~~ | ~~Single-lock snapshot~~ | **Fixed v2.0.0** |
| ~~ErrorRecovery deadlock~~ | ~~Signal emitted under mutex~~ | ~~Deferred emission~~ | **Fixed v2.0.0** |
| ~~Float equality~~ | ~~isNeutral() uses == 0.0f~~ | ~~Epsilon comparison~~ | **Fixed v2.0.0** |
| Animation | Global time for loop | Needs per-timeline tracking | Open |
| Capture device | av_read_frame blocks | Needs timeout/watchdog | Open |
| GL errors | No glGetError in release | Needs NDEBUG wrapper | Open |
| AJA NTV2 | Scaffold only, no SDK linked | Needs AJA SDK headers | Open |
| Spout output | Stub without HAVE_SPOUT | Needs Spout2 SDK | Open |
| AI models | No .onnx files shipped | Needs model weights | Open |
| Compositor rotation | Anchor point ignored | Uses center rotation | Open |

---

## References

- [README.md](../README.md) -- User-facing documentation
- [QUICK_START.md](QUICK_START.md) -- Development environment setup
- [PERFORMANCE_GUIDE.md](PERFORMANCE_GUIDE.md) -- Performance tuning
- [CHANGELOG.md](../CHANGELOG.md) -- Version history

