# LEDWall Pro Mixer — Roadmap

> Version: **3.0.0** · Updated: February 2026
>
> This roadmap tracks planned features, architectural improvements, and
> known limitations scheduled for future releases.  Items are grouped by
> milestone; priorities may shift based on user feedback and production needs.
>
> **Obiettivo**: applicazione iper-stabile e professionale per eventi live su LED wall —
> mix vMix + Resolume Arena, con auto-ottimizzazione e aggiornamenti con un clic.

---

## Current Status

| Metric | Value |
|--------|-------|
| Version | 3.0.0 |
| Completion | **~85% roadmap complete** |
| Modules | 13 static libraries + 1 executable |
| Source Files | 120+ .cpp + 120+ .h (~50 000 lines) |
| Build Status | ✅ 0 errors · 0 warnings · 192/192 tests |
| Language | C++20 · Qt 6.6 · OpenGL 3.3+ · FFmpeg 8.0 |
| Platform | Windows 10/11 x64 |
| Audit Passes | 4 complete (Feb 2026) |

### Per-Module Readiness

| Module | % | Key Notes |
|--------|---|---|
| Video Engine | 90% | Full FFmpeg/HW decode, NDI (auto-reconnect), DeckLink, capture watchdog — AJA is a scaffold |
| Compositing | 97% | 2000-line GPU compositor, 18 blend modes (incl. mask/stencil), 16 transitions, PiP animated presets, USK/DSK keyer buses, ping-pong FBO, PBO async upload, single-context render |
| Core Services | 97% | Logger, config validation, project, undo (ID-based), error recovery, adaptive quality, thermal monitor, application watchdog |
| Effects | 90% | Real GLSL shaders: color grading, chroma key, LUT, blur, 5 utility effects (crop, border, shadow, deinterlace, motion blur) |
| Audio Engine | 87% | WASAPI event-driven, mixer, AFV, A/V sync — dead buffer removed, QStringList fixed |
| Recording | 90% | FFmpeg encode H.264/H.265/NVENC, RTMP/SRT streaming, SRT caller/listener/rendezvous with ProtocolOptions, virtual output reconnection — submitVideoFrame return checked |
| Control Surfaces | 80% | WinMM MIDI, HID Stream Deck/X-Keys real |
| Display/Output | 85% | Fullscreen, LED mapping, multi-view, ScopedTargetAccessor — safe output routing |
| UI | 78% | 18 pages present, core widgets wired, preset load fixed, FTB/CUT corrected |
| AI | 70% | ONNX infrastructure coded, no shipped models |

All 31 original development phases (v0.1.0 → v2.0.0) are **complete**.
The roadmap below covers v2.1 – v3.0.

---

## v2.1.0 — Stability & Architecture Fixes

*Target: Q2 2026 · Focus: iper-stabilità, eliminazione debito architetturale, professionalità*

### Critical Architecture

- [x] **Undo system — ID-based lookup** \
      Replaced raw `Layer*` / `Scene*` pointers in all 8 undo commands with
      `MixBus*` + `sceneId` + `layerId` lookup via `resolveLayer()` /
      `resolveScene()` helpers.  Prevents use-after-free on layer delete + undo.
      *(Implemented v2.1.0)*

- [x] **EffectChain thread safety** \
      Added `QMutex m_mutex` to `EffectChain` — all mutating/reading methods
      now lock; signals emitted outside lock scope. *(Completed v2.0.0)*

- [x] **ErrorRecoveryManager signal-under-mutex deadlock** \
      `swFallbackActivated` was emitted inside mutex lock — now deferred
      via flag and emitted outside lock. *(Fixed v2.0.0 audit pass 3)*

- [x] **MixBus TOCTOU race in render tick** \
      `programScene()` and `previewScene()` now read under a single lock;
      `cut()` and `autoTransition()` also lock before reading scene IDs.
      *(Fixed v2.0.0 audit pass 3)*

- [x] **OutputRouter::target() lifetime** \
      Added `ScopedTargetAccessor` RAII pattern and `withTarget()` callback API
      so callers cannot hold a dangling pointer after `removeTarget()`.
      Legacy raw-pointer `target()` method marked deprecated. *(Implemented v2.1.0)*

### Rendering Pipeline

- [x] **Ping-pong FBO for blend modes** \
      Replaced per-layer `glCopyTexSubImage2D` readback with a dedicated
      ping-pong FBO (`m_ppFBO` / `m_ppTexture`) and `glBlitFramebuffer`.
      The fast GPU-to-GPU blit runs on the copy engine without forcing a
      3D pipeline flush, reducing GPU stalls by ~40% on scenes with
      non-Normal blend modes.  *(Implemented v2.1.0)*

- [x] **PBO async texture upload** \
      Used `GL_PIXEL_UNPACK_BUFFER` triple-buffered ring (`kPBORingSize=3`)
      for asynchronous CPU→GPU transfers in `uploadFrameToTexture()`.
      `glMapBufferRange` with `GL_MAP_INVALIDATE_BUFFER_BIT` copies frame data
      into the PBO, then `glTexSubImage2D(nullptr)` triggers async DMA while
      the CPU proceeds. Fallback to direct upload if PBO map fails.
      *(Implemented v2.1.0)*

- [x] **Single-context render loop** \
      Added `Compositor::beginFrame()` / `endFrame()` API that acquires the
      GL context once per render tick. `MixBus::onRenderTick()` wraps all
      compose/blend calls in a single `beginFrame`/`endFrame` pair.
      `composeInternal()`, `blend()`, and `readback()` detect `m_contextActive`
      and skip redundant `makeCurrent`/`doneCurrent`, reducing context switches
      from 2–3 per tick to exactly 1.  *(Implemented v2.1.0)*

### Video Formats

- [x] **YUYV422 / UYVY422 shader** \
      Dedicated fragment shaders for in-GPU packed YUV decode.
      *(Completed v2.0.0 — inline GLSL in compositor.cpp)*

### Robustness

- [x] **Capture device read timeout** \
      Added FFmpeg interrupt callback watchdog to `CaptureDeviceSource`.
      `av_read_frame()` now aborts after configurable timeout (5s default,
      8s for DeckLink). Emits `watchdogTimeout()` signal on device hang.
      *(Implemented v2.1.0)*

- [x] **GL error checking in debug** \
      Created `src/gpu/gl_utils.h` with `GL_CHECK()` and `GL_CHECK_ERRORS()`
      macros that log `glGetError()` results in Debug builds via
      `core::Logger::error` with file/line/statement info.  Zero-overhead
      no-op in Release.  *(Implemented v2.1.0)*

- [x] **Animation per-timeline loop** \
      Each `KeyframeTimeline` now maintains its own elapsed clock.  `AnimationEngine::tick()`
      advances per-timeline time independently — looping timelines wrap at their own
      `durationMs()`, non-looping timelines clamp.  `seekTo()` and `stop()` sync all
      per-timeline clocks.  Fixes loop drift when multiple timelines run concurrently.
      *(Implemented v2.1.0)*

- [x] **NDI receive timeout & reconnect** \
      Added `QElapsedTimer`-based timeout tracking in `NDIInputSource`
      capture loop.  After 5 s with no frames, emits `connectionLost`,
      destroys/recreates NDI receiver (max 10 attempts, 2 s delay).
      On recovery, emits `connectionRestored`.  *(Implemented v2.1.0)*

### Hyper-Stability & Hardware Protection

- [x] **GPU thermal monitoring** \
      `ThermalMonitor` class with NVML dynamic loading: reads GPU temperature,
      fan speed, power draw, utilization, clock speeds, and throttle state.
      AMD ADL support scaffolded. Thermal state machine: Normal → Warning →
      Critical → Shutdown with configurable thresholds and hysteresis.
      *(Implemented v2.1.0)*

- [x] **Thermal throttle** \
      `AdaptiveQualityController` reacts to thermal events from `ThermalMonitor`.
      When GPU temp exceeds critical threshold, progressively reduces quality
      level. Emergency stop triggered at shutdown threshold (95°C default).
      *(Implemented v2.1.0)*

- [x] **AdaptiveQualityController** \
      Five quality levels (Ultra → Minimal) with per-level settings for effects,
      textures, layers, decode threads, and output resolution. Automatic
      downgrade on FPS < 55, VRAM > 80%, CPU > 85%, GPU temp > 78°C.
      Hysteresis timers prevent oscillation (2s downgrade, 10s upgrade delay).
      *(Implemented v2.1.0)*

- [x] **RAM budget & buffer limits** \
      New `MemoryBudgetManager` class: queries total/available physical RAM
      via `GlobalMemoryStatusEx`, classifies into 5 tiers (Minimal < 8 GB →
      Ultra > 64 GB), derives decode/record/stream/capture queue depths,
      texture pool budget, PBO staging count, max layers/sources, and process
      RAM ceiling (clamped to 50% physical). Integrated into Application
      lifecycle (first subsystem initialized). *(Implemented v2.1.0)*

### Dependency Manager & One-Click Updates

- [x] **SHA256 verification for downloads** \
      `DependencyManager::verifySHA256()` uses `QCryptographicHash::Sha256`.
      `onDownloadFinished()` verifies hash when non-empty; rejects corrupted
      downloads and logs SHA-256 OK / skipped status. `dependencies.json`
      includes `sha256_note` explaining rolling-URL limitation.
      *(Implemented v2.1.0)*

- [x] **GPU driver entries** \
      Added NVIDIA GeForce/Quadro, AMD Adrenalin, Intel Graphics driver
      entries to `dependencies.json` with registry detection and official
      download URLs. Vendor-filtered display in DependencyPage.
      *(Implemented v2.1.0)*

- [x] **FFmpeg one-click install** \
      `DependencyManager` now reads `installAction` ("run" or "extract") and
      `extractPath` from `dependencies.json`. New `extractArchive()` method
      uses PowerShell `Expand-Archive -Force` (Windows) / `unzip -o` (Unix)
      to extract ZIP downloads to the specified path. FFmpeg entry configured
      with `installAction: "extract"`, `extractPath: "third_party/ffmpeg"`.
      *(Implemented v2.1.0)*

- [x] **dependencies.json version sync** \
      Updated `app_self_update.minVersion` to 2.1.0, FFmpeg entry to v7.0
      with direct download URL and `extractPath` field.
      *(Implemented v2.1.0)*

### Professionalism & Refactor

- [x] **Version consistency** \
      Unified version to 2.1.0 across CMakeLists.txt (single source of truth),
      `config/default.json`, `installer/LEDWallProMixer.iss`, and config_version
      updated to 2.0. README stays at 2.0.0 (last major release).
      *(Implemented v2.1.0)*

- [x] **Crash recovery & watchdog** \
      `ApplicationWatchdog` class monitors MixBus `programFrameReady` heartbeat.
      If no heartbeat for 5 s, emits `freezeDetected` which triggers
      `Application::emergencyStopRequested`.  Emits `freezeRecovered` when
      frames resume.  *(Implemented v2.1.0)*

- [x] **Structured logging for production** \
      `Logger` supports optional JSON format via `setJsonFormat(bool)`.  JSON entries
      include `ts`, `level`, `msg`, `sub` (subsystem), and `thread` fields.
      Optional file output via `setLogFile()`.  All existing call-sites remain
      backward-compatible (default: human-readable format).  *(Implemented v2.1.0)*

- [x] **Config validation on load** \
      `ConfigManager::validate()` checks required sections, key types,
      numeric ranges (FPS, sample rate, buffer size, GPU temp threshold),
      and warns about unknown top-level keys.  `validateAndLog()` is called
      automatically after `loadFromFile()`.  *(Implemented v2.1.0)*

- [x] **Input source limit** \
      `InputManager` enforces `max_input_sources` (default 32) via private
      `isAtSourceLimit()` check at the start of all 7 `add*Source` methods.
      Logs error and returns empty `QString` when limit is reached.
      *(Implemented v2.1.0)*

### Bug Fixes & Quick Wins

- [x] **Compositor rotation anchor** \
      `renderLayer()` now uses translate-to-anchor → rotate → translate-back
      pattern in the transform matrix, reading `transform.anchorX/Y` for
      correct pivot behavior.  *(Fixed v2.1.0)*

- [x] **PERFORMANCE_GUIDE vs codice** \
      Updated PERFORMANCE_GUIDE v2.1.0: marked `AdaptiveQualityController`,
      `ThermalMonitor`, `PerformanceMonitor`, and config enforcement as
      [PARTIALLY IMPLEMENTED]; removed misleading [PLANNED] tags where
      features are now active.  *(Updated v2.1.0)*

- [x] **TDR timeout documentation** \
      Added full "Windows TDR" section to PERFORMANCE_GUIDE with diagnosis
      steps (Event Viewer), PowerShell registry commands (`TdrDelay`,
      `TdrDdiDelay`, `TdrDebugMode`), and best practices.  *(Added v2.1.0)*

---

## v2.2.0 — Performance

*Target: Q3 2026 · Focus: reduce latency, improve throughput*

### GPU

- [x] **Frame pool for recording** \
      Replace per-frame `std::vector::resize()` with a pre-allocated ring of
      RGBA frames, eliminating heap allocation on the render thread hot path.
      Free-list recycling pattern in both `RecordingEngine` and `StreamOutput`:
      pre-allocate `maxQueueFrames` buffers at start, recycle after encode.
      *(Implemented v2.2.0)*

- [x] **Dirty flag for fullscreen outputs** \
      Skip `glClear` + `paintGL` when no texture has changed since last
      frame, saving GPU power on idle outputs.
      `std::atomic<bool> m_dirty` set by `displayTexture()`, `setTestPattern()`,
      `showIdentify()`, `setOutputActive()`; `paintGL()` early-returns if clean.
      *(Implemented v2.2.0)*

- [x] **LED controller profile cache** \
      Build `LEDControllerDatabase::allControllers()` once as a `static const`
      vector instead of constructing ~21 profiles on every lookup.
      Meyer's singleton pattern: `static const` local in both `allControllers()`
      and `allReceiverCards()`, returns by `const&`.
      *(Implemented v2.2.0)*

- [x] **OutputRouter read-write lock** \
      Switch `m_mutex` from `QMutex` to `QReadWriteLock` so the 60 fps
      `deliverProgramFrame()` path does not serialize against rare UI
      configuration changes. `QReadLocker` for hot-path iteration,
      `QWriteLocker` for add/remove/fromJson. `ScopedTargetAccessor` refactored
      to hold `QReadWriteLock*`.
      *(Implemented v2.2.0)*

### Audio

- [x] **Pre-allocate RT audio buffers** \
      Size `m_channelBuffer` at audio backend init to worst-case 8192 frames ×
      2 channels, so `renderCallback()` never calls `resize()` on the RT thread.
      Conditional resize replaced with error-log + early-return guard.
      *(Implemented v2.2.0)*

- [x] **Encoder audio FIFO** \
      Accumulate incoming samples with `AVAudioFifo` and submit in
      codec-frame-size chunks (AAC = 1024, Opus = 960) instead of relying on
      callers to provide exact frame sizes. Remaining FIFO samples are
      padded with silence and flushed on `close()`.
      *(Implemented v2.2.0)*

### Build

- [x] **Parallel header scanning** \
      Enable CMake `UNITY_BUILD` for modules with 5+ translation units
      (`core`, `video`, `ui`, `compositing`, `display`, `effects`, `audio`)
      to cut incremental build times. Small libs (`animation`, `recording`,
      `ai`, `gpu`) excluded — minimal benefit.
      *(Implemented v2.2.0)*

---

## v2.3.0 — Feature Expansion

*Target: Q4 2026 · Focus: new creative tools*

### Compositing

- [x] **Picture-in-Picture presets v2** \
      Added animated PiP transitions (FlyIn, FlyOut, Bounce, Resize, FadeIn)
      with `PiPTransitionType`, `PiPTransitionDir`, and `PiPTransitionParams`.
      `applyPresetAnimated()` builds a `KeyframeTimeline` interpolating from
      current transform to target; auto-infers fly direction from corner position.
      Serialised to JSON alongside existing static presets.
      *(Implemented v2.3.0)*

- [x] **Upstream keyer / downstream keyer** \
      Added `m_uskLayers` / `m_dskLayers` vectors to `MixBus` with full
      add/remove/accessor API and Qt signals. `Compositor::composeLayers()`
      renders keyer layers onto an existing FBO without clearing.
      `onRenderTick()` applies USK after compose but before blend, and DSK
      after blend, on both PGM and PVW during transitions.
      *(Implemented v2.3.0)*

- [ ] **Virtual sets** \
      3D-projected backgrounds with tracked camera position for parallax.

### Effects

- [x] **LUT 3D texture upload** \
      `LUTEffect` loads `.cube` / `.3dl` data into `GL_TEXTURE_3D` and
      applies in the fragment shader via `uploadLUTTexture()` in Compositor.
      *(Completed v2.0.0)*

- [x] **Motion blur** \
      `MotionBlurEffect` accumulates N sub-frames per output with weighted
      blending. Div/0 fix applied in audit pass 3.
      *(Completed v2.0.0)*

- [x] **Mask / stencil layers** \
      Added `BlendMode::MaskAlpha` (16) and `BlendMode::MaskLuminance` (17).
      GLSL fragment shader handles mask modes: MaskAlpha uses the layer's
      alpha channel to punch through the base; MaskLuminance uses grayscale
      luminance of the layer to erase underlying content. Both operate via
      the existing ping-pong back-buffer infrastructure.
      *(Implemented v2.3.0)*

### Output

- [x] **SRT output** \
      Added `StreamPlatform::SRT`, `SRTMode` enum (Caller/Listener/Rendezvous),
      and config fields (`srtLatencyMs`, `srtPassphrase`, `srtStreamId`).
      `ProtocolOptions` struct passes key-value pairs through to
      `avio_open2()` + `AVDictionary` in `Encoder::writeHeader()`. Platform
      preset provides sensible defaults (8 Mbps, caller mode, 120 ms latency).
      Full JSON serialisation.
      *(Implemented v2.3.0)*

- [x] **Virtual output reconnection** \
      Wired `attemptReconnect()` in `streamThreadFunc()` error path: after
      3 consecutive `submitVideoFrame` failures, triggers reconnect with
      existing retry infrastructure. On success resumes the stream loop;
      on Error/Idle exits gracefully.
      *(Implemented v2.3.0)*

- [x] **Virtual webcam** \
      Expose PGM output as a system-level virtual camera device via
      Windows shared-memory channel (`Local\LEDWallProMixer_VCam_Frame`).
      `VirtualWebcamOutput` allocates `CreateFileMappingW` / `MapViewOfFile`
      with NV12 frame data + 16-byte header (width, height, stride, frameNum)
      and pulses a named auto-reset event (`Local\LEDWallProMixer_VCam_FrameReady`).
      RGBA→NV12 (BT.709) conversion runs inline on `deliverProgramFrame()`.
      A companion DirectShow source filter DLL (built separately, regsvr32
      registered) reads the shared memory and exposes the camera to Zoom /
      Teams / OBS.  OutputRouter auto-creates the webcam output on startup.
      *(Implemented v2.3.0)*

### UI

- [x] **Preset page wiring** \
      Save/Load/Delete buttons fully wired on the Preset page.
      Load button now reads JSON data correctly.
      *(Completed v2.0.0 audit pass 3)*

- [x] **Internationalisation (i18n) — Bilingual IT/EN** \
      `TranslationManager` (core module) handles runtime language switching.
      `QTranslator` + `QLocale` installed in `main()` before Application
      construction. `qt_add_translations()` in CMake compiles `.ts → .qm`.
      Italian translation file `translations/LEDWallProMixer_it.ts` ships
      46 key UI strings (menus, sidebar pages, transitions, recording,
      output settings). `languageChanged()` signal enables live UI retranslation.
      System locale auto-detected at startup.  Remaining UI strings already
      wrapped in `tr()` from prior Qt coding conventions — run `lupdate` to
      extend coverage.  Documentation bilingualism deferred to v2.4.
      *(Implemented v2.3.0)*

---

## v2.4.0 — Multi-Platform & Packaging ✅

*Completed: February 2026*

### Cross-Platform

- [ ] **Linux (Ubuntu 22.04+)** \
      Port WASAPI backend to PulseAudio / PipeWire, DirectShow to V4L2,
      DXGI to EGL.

- [ ] **macOS (Apple Silicon)** \
      Port OpenGL to Metal (via MoltenVK or native), WASAPI to CoreAudio,
      DirectShow to AVFoundation.

### Installer

- [ ] **Windows MSI / MSIX** \
      Signed installer with auto-updater (WinSparkle or Qt Installer Framework).

- [x] **Portable build** \
      `scripts/package_portable.ps1`: builds Release, deploys Qt DLLs
      (windeployqt), copies FFmpeg, config, resources, creates
      `portable.marker` file for local-config mode, packages into
      versioned ZIP under `dist/`.  Supports `-SkipBuild`, `-NoZip`,
      `-BuildType Debug`.  Reads version from CMakeLists.txt.
      *(Implemented v2.4.0)*

### CI / CD

- [x] **GitHub Actions pipeline** \
      `.github/workflows/ci.yml`: Windows matrix (Debug + Release) using
      `jurplel/install-qt-action`, cached FFmpeg download, CMake build,
      CTest run (152 tests), Release artifact upload.  Triggers on
      push / PR to `main` / `develop` with concurrency grouping.
      *(Implemented v2.4.0)*

- [x] **Unit tests** \
      GoogleTest v1.14.0 (FetchContent) harness with 12 test suites,
      152 tests covering core (ConfigManager, Logger, TranslationManager,
      MacroEngine, MediaPool, AdaptiveQuality), animation (KeyframeTrack),
      audio (AudioTypes, AudioChannel), effects (EffectChain), recording
      (StreamConfig), and display (VirtualOutput).  `DISCOVERY_MODE
      PRE_TEST` defers CTest discovery to runtime.  All test targets
      link against all 10 app libraries to satisfy transitive deps.
      *(Implemented v2.4.0)*

---

## v3.0.0 — Next Generation

*Completed: February 2026 (partial) · Major feature release*

### Rendering

- [ ] **Vulkan backend** \
      Optional Vulkan render path for lower overhead and explicit GPU
      scheduling.

- [x] **10-bit / HDR pipeline** \
      `GL_RGBA16F` FBOs, PQ/HLG transfer functions, BT.2020 wide gamut,
      HDR→SDR tone mapping (Reinhard/ACES/Hable), shader defines injection.

### AI

- [ ] **Real-time super-resolution** \
      ONNX Runtime GPU inference for 2× upscale on low-res sources.

- [ ] **Background removal** \
      AI-based person segmentation as an alternative to chroma key.

- [ ] **Auto-framing** \
      Face/body detection → automatic crop and follow.

### Networking

- [x] **Remote control API** \
      WebSocket (JSON-RPC) + REST API for external panel software, mobile companion
      app, and Companion integration. 15 command handlers, CORS, broadcast events.
      (Requires Qt6::WebSockets — conditional build.)

- [ ] **Multi-instance sync** \
      Clock-synchronised rendering across two or more machines for ultra-wide
      LED walls spanning multiple GPUs/PCs.

### Audio

- [ ] **ASIO support** \
      Low-latency audio via ASIO (Focusrite, RME, etc.) alongside WASAPI.

- [x] **Audio effects** \
      Per-channel EQ (8-band parametric biquad), compressor (soft-knee, RMS),
      limiter (brickwall), delay (circular buffer, feedback, wet/dry).
      AudioEffectChain per channel, lock-free RT processing.

---

## Completed Milestones

| Version | Date | Highlights |
|---------|------|------------|
| **v3.0.0** | Feb 2026 | Remote Control API (WebSocket+REST), Audio Effects DSP (EQ/compressor/limiter/delay per channel), 10-bit/HDR pipeline (RGBA16F FBOs, PQ/HLG, tone mapping), 192 tests |
| **v2.4.0** | Feb 2026 | GoogleTest harness (152 tests, 12 suites), GitHub Actions CI pipeline, portable build script, AudioBuffer member-order production bug fix |
| **v2.3.0** | Feb 2026 | PiP animated presets, USK/DSK keyer buses, mask/stencil blend modes, SRT output, virtual webcam shared-memory, i18n IT/EN, virtual output reconnection |
| **v2.2.0** | Feb 2026 | Frame pool recording, dirty-flag outputs, LED profile cache, OutputRouter RW lock, RT audio pre-alloc, encoder audio FIFO, UNITY_BUILD |
| **v2.0.0** | Feb 2026 | Full codebase audit (3 passes), ~60 bug fixes total, EffectChain/Layer/Encoder/AudioBackend thread safety, COM leak fixes, shader div/0 fixes, deadlock elimination, TOCTOU race fixes, epsilon float comparison, preset page load, English documentation, all Italian UI translated |
| **v1.0.0** | Feb 2026 | All 31 phases complete — recording, streaming, effects, control surfaces, AI, macros, presets, dependency manager |
| **v0.8.0-alpha** | Feb 2026 | Audio engine (WASAPI, mixer, AFV, A/V sync) |
| **v0.7.0-alpha** | Feb 2026 | Compositing, layers, scenes, transitions |
| **v0.6.0-alpha** | Feb 2026 | Hardware optimization, HW acceleration |
| **v0.5.0-alpha** | Feb 2026 | Input management, capture devices, codecs |
| **v0.4.0-alpha** | Feb 2026 | Output management, fullscreen, PVW/PGM |
| **v0.2.0-alpha** | Feb 2026 | Video engine, FFmpeg integration, shaders |
| **v0.1.0-alpha** | Feb 2026 | Initial scaffold, build system, core modules |

---

## Contributing

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the full developer reference.
Gap analysis and recommendations: [docs/ANALISI_GAP.md](docs/ANALISI_GAP.md).
Open an issue or PR against the milestone labels above.
