# LEDWall Pro Mixer — Changelog

All notable changes to this project are documented in this file.

Format based on [Keep a Changelog](https://keepachangelog.com/).

---

## [3.0.0] — 2026-02-13

### Added — Next Generation Features (v3.0.0)

**Remote Control API (WebSocket + REST)**
- `RemoteControlServer` class with dual-protocol architecture:
  - WebSocket server (port 9800) — JSON-RPC style commands, real-time event broadcast
  - HTTP REST server (port 9801) — `/api/<method>` endpoints with CORS support
- 15 command handlers: getStatus, cut, autoTransition, setProgramScene, setPreviewScene,
  getScenes, setMasterVolume/Muted, setChannelVolume/Muted, getAudioState,
  start/stopRecording, start/stopStreaming
- Broadcast events: sceneChanged, transitionStarted/Completed, audioLevelUpdate
- Conditional build: requires `Qt6::WebSockets` module (auto-detected by CMake)
- Full JSON serialization for configuration persistence

**Audio Effects DSP**
- `AudioEffect` base class — virtual `process()`, atomic `m_enabled`, JSON serialization
- `AudioEffectChain` — ordered chain per AudioChannel, snapshot-based lock-free RT reads
- **Parametric EQ** (`EqEffect`) — 8-band biquad filter bank, 5 filter types
  (Peaking, LowShelf, HighShelf, LowPass, HighPass), per-band enable/disable
- **Compressor** (`CompressorEffect`) — feed-forward RMS detection, soft-knee,
  configurable threshold/ratio/attack/release/makeup gain, real-time GR metering
- **Limiter** (`LimiterEffect`) — brickwall peak limiter, 0.1ms attack, configurable
  ceiling and release, GR metering
- **Delay** (`DelayEffect`) — circular buffer (max 2s), feedback, wet/dry mix,
  pre-allocated 768KB per channel for zero-allocation RT processing
- Processing order per channel: Ring buffer → EQ → Compressor → Limiter → Delay → Volume/Pan → Mix
- All parameters use `std::atomic<float>` for lock-free UI↔RT communication
- Integrated into `AudioMixer::renderCallback()` and `AudioChannel` (default chain auto-created)

**10-bit / HDR Pipeline**
- `HDRPipeline` class — manages SDR↔HDR rendering transition:
  - FBO format selection: `GL_RGBA8` (SDR) vs `GL_RGBA16F` (HDR 10/16-bit)
  - Transfer functions: PQ (ST 2084), HLG, Linear, sRGB
  - Color gamuts: BT.709, BT.2020, DCI-P3
  - Configurable max luminance (100–10000 nits) and paper white (80–500 nits)
- PQ EOTF/OETF GLSL implementation (`pq_transfer.glsl`) with BT.2020↔BT.709 matrices
- HDR→SDR tone mapping shader (`hdr_tonemap.glsl`) with 3 operators:
  Reinhard Extended, ACES Filmic, Hable (Uncharted 2)
- `Compositor::createFBO()` now HDR-aware — all 7 FBOs use conditional format
- Shader `#define` injection for downstream HDR processing
- Full JSON serialization for HDR settings persistence

### Changed
- `AudioChannel` now owns a `std::unique_ptr<AudioEffectChain>` (default chain with all 4 effects)
- `AudioMixer::renderCallback()` calls effect chain after buffer read, before volume/pan
- `Compositor` header extended with `setHDRPipeline()` and `m_hdrPipeline` member
- `Application` creates and wires `HDRPipeline` and `RemoteControlServer` (when available)
- Test suite expanded: 192 tests (was 152), added 40 new tests across 3 suites:
  - **audio/test_audio_effects**: EQ, Compressor, Limiter, Delay, AudioEffectChain (27 tests)
  - **compositing/test_hdr_pipeline**: format selection, clamping, shader defines, serialization (15 tests)
  - **remote/test_remote_control**: construction, serialization, null-safety (conditional, 4 tests)

---

## [2.4.0] — 2026-02-13

### Added — Multi-Platform & Packaging (v2.4.0)

**Unit test suite (GoogleTest)**
- GoogleTest v1.14.0 integrated via CMake FetchContent with `BUILD_TESTS` option
- 12 test suites, 152 test cases across 6 modules:
  - **core**: ConfigManager (8), Logger (3), TranslationManager (8), MacroEngine (13), MediaPool (7), AdaptiveQuality (6)
  - **animation**: KeyframeTrack (15) — interpolation modes, CRUD, JSON round-trip
  - **audio**: AudioTypes (28) — format math, dB conversions, pan law; AudioChannel (15) — metering, mute/solo, volume
  - **effects**: EffectChain (22) — factory, parameters, chain operations, JSON
  - **recording**: StreamConfig (16) — SRT/RTMP, platform presets, serialisation
  - **display**: VirtualOutput (16) — Spout, NDI, VirtualWebcam outputs
- `gtest_discover_tests()` with `DISCOVERY_MODE PRE_TEST` to avoid DLL-not-found at build time
- All test targets link against all 10 app libraries to satisfy transitive dependencies
- `ledwall_add_test()` CMake helper function for consistent test target creation

**GitHub Actions CI pipeline**
- `.github/workflows/ci.yml`: automated build + test on push/PR to `main`/`develop`
- Windows matrix: Debug + Release builds on `windows-latest`
- Qt 6.6.0 installed via `jurplel/install-qt-action@v4` with caching
- FFmpeg downloaded and cached via `actions/cache@v4`
- CTest run with `--output-on-failure` and 60s timeout
- Release artifacts uploaded with 14-day retention
- Concurrency grouping with cancel-in-progress for stale runs

**Portable build script**
- `scripts/package_portable.ps1`: self-contained portable distribution
- Builds Release (or Debug), deploys Qt DLLs via windeployqt, copies FFmpeg
- Creates `portable.marker` file signalling local-config mode (no %APPDATA%)
- Includes config, MIDI profiles, icon resources, and README-PORTABLE.txt
- Packages into versioned ZIP: `dist/LEDWallProMixer-<ver>-win64-portable.zip`
- Reads version automatically from CMakeLists.txt
- Options: `-SkipBuild`, `-NoZip`, `-BuildType Debug`

### Fixed

**AudioBuffer member declaration order (production bug)**
- `m_data` (std::vector<float>) was declared before `m_capacityFrames`, `m_channels`, `m_capacitySamples` (ints) in `audio_buffer.h`
- C++ initializes members in declaration order, so `m_data` was sized using uninitialized garbage values
- Reordered members so integer fields are declared before the vector, matching the constructor initializer list

---

## [2.3.0] — 2026-02-14

### Added — Feature Expansion (v2.3.0)

**Virtual Webcam output (shared-memory)**
- `VirtualWebcamOutput` class: full shared-memory channel for zero-copy frame delivery
- Windows shared memory via `CreateFileMappingW` / `MapViewOfFile` (`Local\LEDWallProMixer_VCam_Frame`)
- NV12 frame format with 16-byte header (width, height, stride, frameNum) + monotonic counter
- `FrameReady` auto-reset event (`Local\LEDWallProMixer_VCam_FrameReady`) for consumer signaling
- `Stop` manual-reset event (`Local\LEDWallProMixer_VCam_Stop`) for clean shutdown
- RGBA→NV12 BT.709 full-range conversion directly into shared buffer
- Dynamic resolution change: shared memory recreated on `setResolution()` while active
- OutputRouter auto-creates "LEDWallProMixer Camera" virtual output on startup
- Companion DirectShow/MF source filter to be built separately (reads same named objects)

**Internationalisation (i18n) — Bilingual IT/EN**
- `TranslationManager` (core module) manages `QTranslator` instances for app + Qt base
- Runtime language switching via `setLanguage()` with `languageChanged()` signal
- System locale auto-detection at startup (`QLocale::system()`)
- Italian translation file `translations/LEDWallProMixer_it.ts` with 46 key strings
- CMake `qt_add_translations()` compiles `.ts` → `.qm` automatically
- `windeployqt` now deploys Qt base translations (removed `--no-translations`)
- Supported languages: English (source), Italian

**Picture-in-Picture presets v2 — animated transitions**
- New enums: `PiPTransitionType` (None, FlyIn, FlyOut, Bounce, Resize, FadeIn) and `PiPTransitionDir` (Auto, Left, Right, Top, Bottom)
- `PiPTransitionParams` struct with type, direction, durationMs (default 400), easeInOut flag
- `PiPPresetLibrary::applyPresetAnimated()` builds a `KeyframeTimeline` interpolating from current `LayerTransform` to target
- Auto-infers fly direction from corner position; FlyIn starts off-screen, Bounce uses EaseOut for overshoot, FadeIn animates opacity 0→1
- Returns nullptr for instant (None) transitions preserving legacy behaviour
- Full JSON serialisation of transition params in PiP presets

**Upstream keyer / downstream keyer (USK/DSK)**
- `MixBus` gains `m_uskLayers` and `m_dskLayers` layer collections with add/remove/accessor API and Qt signals
- `Compositor::composeLayers()` renders an arbitrary layer list onto an existing FBO without clearing, with full blend mode support
- `onRenderTick()` applies USK after compose but before blend (pre-transition) and DSK after blend (post-transition)
- Both keyer chains applied to PGM and PVW during transitions
- Keyer layer pointers snapshotted under mutex for thread safety

**Mask / stencil layers**
- Added `BlendMode::MaskAlpha` (16) and `BlendMode::MaskLuminance` (17) to the blend mode enum
- GLSL fragment shader handles mask modes via ping-pong back-buffer: MaskAlpha uses layer alpha to punch through base; MaskLuminance uses grayscale luminance
- `blendModeName()` returns "Mask (Alpha)" / "Mask (Luminance)"; `kBlendModeCount` updated to 18

**SRT output**
- New `StreamPlatform::SRT` with `SRTMode` enum (Caller, Listener, Rendezvous)
- `StreamConfig` gains `srtMode`, `srtLatencyMs` (default 120), `srtPassphrase`, `srtStreamId` fields
- `ProtocolOptions` struct in encoder.h carries key-value pairs through to `avio_open2()` + `AVDictionary`
- `StreamOutput::openConnection()` builds SRT options (mode, latency in µs, passphrase, streamid) automatically
- Platform preset: 8 Mbps CBR, caller mode, 120 ms latency, MPEG-TS container
- Full JSON serialisation of all SRT configuration fields

**Virtual output reconnection**
- `streamThreadFunc()` counts consecutive `submitVideoFrame` failures (max 3)
- After threshold, triggers `attemptReconnect()` using existing retry infrastructure
- On successful reconnect: resumes stream loop; on Error/Idle state: exits gracefully
- Zero new allocations on the hot path

---

## [2.2.0] — 2026-02-14

### Added — Performance Optimizations (v2.2.0)

**Frame pool for recording & streaming**
- Pre-allocated ring of `QueuedFrame` / `QueuedAudio` buffers in both `RecordingEngine` and `StreamOutput`
- Free-list recycling: encode thread returns consumed buffers; submit thread reuses them
- Pool sized to `maxQueueFrames` (30 recording, 15 streaming) at session start
- Eliminates ~8 MB per-frame heap allocation on the 30-60 fps render-thread hot path
- `std::vector::resize()` is now a no-op when frame size hasn't changed

**Dirty flag for fullscreen outputs**
- Added `std::atomic<bool> m_dirty` to `FullscreenOutputWindow`
- `paintGL()` early-returns when nothing has changed — skips `glClear` + draw
- `displayTexture()` sets dirty on every compositor frame → active program feed still renders at full rate
- Static test patterns or idle black screens no longer waste GPU cycles at 60 Hz
- Extra dirty triggers in `setTestPattern()`, `showIdentify()`, `setOutputActive()`, `clearProgramFeed()`, identify timer timeout

**LED controller profile cache**
- `allControllers()` and `allReceiverCards()` now return `const&` to Meyer's singleton `static const` vectors
- 21 controller profiles and 14 receiver cards constructed once on first call, never freed
- `findController()`, `controllersByManufacturer()`, `receiverCardsForController()` use `const auto&` — zero copies on lookup

**OutputRouter read-write lock**
- Replaced `QMutex m_mutex` with `QReadWriteLock` for concurrent-read / exclusive-write semantics
- `deliverProgramFrame()` (60 fps hot path) now uses `QReadLocker` — multiple readers no longer serialize
- Write-only methods (`addTarget`, `removeTarget`, `addVirtualOutput`, `removeVirtualOutput`, `shutdown`, `fromJson`) use `QWriteLocker`
- `ScopedTargetAccessor` refactored from `QMutex*` to `QReadWriteLock*`

**Pre-allocated RT audio buffers**
- `m_channelBuffer` now pre-allocated to worst-case 8192 frames × 2 channels (64 KB) at `initialize()`
- Runtime `resize()` on the real-time audio thread replaced with error-log + early-return guard
- Prevents jitter from unexpected heap allocation during live mixing

**Encoder audio FIFO**
- Added `AVAudioFifo*` member to `Encoder` for proper frame-size reframing
- Incoming audio chunks (arbitrary size from WASAPI: 480-4096 samples) are resampled then pushed into FIFO
- FIFO drains in exact codec `frame_size` chunks (AAC=1024, Opus=960)
- On `close()`: remaining FIFO samples are padded with silence and flushed as a final frame
- Skipped for PCM codecs where `frame_size == 0` (variable)
- Fixes potential audio corruption when WASAPI chunk size ≠ codec frame size

**CMake UNITY_BUILD**
- Enabled `UNITY_BUILD ON` for 7 libraries: `core`, `video`, `ui`, `compositing`, `display`, `effects`, `audio`
- Small libraries (`animation`, `recording`, `ai`, `gpu`) excluded — minimal benefit
- Reduces number of compiler invocations and cuts incremental build time

### Added — Rendering Pipeline Optimizations (v2.1.0)

**Ping-pong FBO for blend modes**
- Replaced per-layer `glCopyTexSubImage2D` (pipeline-flushing readback) with a dedicated ping-pong FBO (`m_ppFBO` / `m_ppTexture`)
- Uses `glBlitFramebuffer` for fast GPU-to-GPU blit that runs on the copy engine
- Eliminates ~40% GPU stalls on scenes with non-Normal blend modes (Multiply, Screen, Overlay, etc.)
- Old standalone `m_backBufferTexture` removed in favor of proper FBO-attached texture

**PBO async texture upload**
- Added triple-buffered `GL_PIXEL_UNPACK_BUFFER` ring (`kPBORingSize = 3`) in Compositor
- `uploadFrameToTexture()` now maps PBO with `GL_MAP_INVALIDATE_BUFFER_BIT`, copies frame data, then calls `glTexSubImage2D(nullptr)` for async DMA
- CPU proceeds with next layer while GPU transfers previous frame's pixels in parallel
- Automatic PBO resize when frame data exceeds current capacity
- Graceful fallback to direct upload if PBO mapping fails
- PBOs pre-allocated at output-resolution size during `initializeGL()`

**Single-context render loop**
- Added `Compositor::beginFrame()` / `endFrame()` public API
- `MixBus::onRenderTick()` wraps all compose/blend calls in a single `beginFrame`/`endFrame` pair
- `composeInternal()`, `blend()`, and `readback()` detect `m_contextActive` and skip redundant `makeCurrent`/`doneCurrent`
- Reduces GL context switches from 2–3 per tick to exactly 1
- Single `glFlush()` at `endFrame()` instead of per-pass flushes

### Fixed — Rendering Pipeline Audit

**PBO per-buffer capacity tracking (was GPU OOB write)**
- `m_pboCapacity` was a single value shared across all 3 PBOs; after a resolution change only the resized PBO's capacity was updated while the others kept the old smaller allocation — subsequent `glMapBufferRange` on a stale PBO could write beyond its storage
- Replaced with per-PBO capacity array `m_pboCapacity[kPBORingSize]`; each PBO is checked and resized independently

**FTB black-texture ghost (was visual artefact)**
- Fade-to-Black overlay was binding `m_ppTexture` (ping-pong texture that holds blend-mode blit data) instead of a true black texture; under certain blend-mode sequences the FTB quad could render visible image ghosting
- Added a dedicated 1×1 opaque-black texture (`m_blackTexture`) created in `createFBO()` and bound by the FTB overlay

**PBO ring cycling strategy**
- PBO ring index was incremented per `uploadTex` call (3× per YUV layer); with 10 layers × 3 planes the 3-PBO ring cycled 30× per frame, defeating the async DMA pipeline benefit
- Ring now advances once per frame inside `beginFrame()`, so all uploads within a single render tick share one PBO while the GPU asynchronously reads from the previous frame's buffer

**readback() thread-safety documentation**
- Documented that `readback()` reads `m_contextActive` without synchronisation and must be called from the same thread as `compose()`, or externally serialised

---

## [2.1.0] — 2026-02-13

### Added — Hyper-Stability & Hardware Protection (v2.1.0)

**MemoryBudgetManager** — RAM-aware buffer & pool sizing
- Queries total/available physical RAM via `GlobalMemoryStatusEx` (Windows)
- 5-tier classification: Minimal (< 8 GB), Low (8–16), Medium (16–32), High (32–64), Ultra (> 64 GB)
- Per-tier recommended values: decode queue (2–6 frames), record queue (5–30), stream queue (4–15), capture queue (2–4)
- Texture pool budget: 128 MB (Minimal) → 1024 MB (Ultra)
- PBO staging buffers: 2 (Minimal) → 4 (Ultra); max layers: 6 → 32; max sources: 6 → 32
- Process RAM ceiling clamped to 50% of total physical memory
- Integrated into Application lifecycle as first subsystem initialized
- `MemoryBudget` struct accessible via `budget()` for other subsystems

**DependencyManager — SHA-256 download verification**
- `verifySHA256()` with `QCryptographicHash::Sha256` verifies downloaded files
- `onDownloadFinished()` checks SHA-256 when hash is provided; rejects corrupted files
- Logs "SHA-256 verified OK" or "SHA-256 hash not available — skipping integrity check"
- `dependencies.json` includes `sha256_note` documenting rolling-URL limitation

**DependencyManager — FFmpeg one-click install (ZIP extraction)**
- New `installAction` field in `DependencyInfo`: `"run"` (default, execute installer) or `"extract"` (ZIP extraction)
- New `extractPath` field: relative path from application root for extraction target
- `extractArchive()`: PowerShell `Expand-Archive -Force` on Windows, `unzip -o` on Unix
- Async QProcess with error reporting on all platforms; cleans up archive after successful extraction
- FFmpeg entry configured: `installAction: "extract"`, `extractPath: "third_party/ffmpeg"`

**ApplicationWatchdog** — Pipeline freeze detection
- Monitors MixBus `programFrameReady` heartbeat (1 s check interval, 5 s timeout)
- Emits `freezeDetected` on pipeline stall → triggers `emergencyStopRequested`
- Emits `freezeRecovered` when frames resume after a freeze
- Configurable timeout threshold via `setTimeoutThresholdMs()`
- Integrated into Application lifecycle: init after AdaptiveQualityController, wired to MixBus, shutdown before ThermalMonitor

**ConfigManager validation** — Schema-like config checking on load
- New `validate()` method: checks required sections, key types, numeric ranges
- Validates: `application.version` (required), `application.log_level` (enum), `performance.target_fps` (1-240), `performance.max_latency_ms` (1-1000), `video.max_input_sources` (1-64), `video.decoder_threads` (0-32), `audio.sample_rate` (standard rates), `audio.buffer_size` (32-8192), `monitoring.alert_thresholds.gpu_temp_celsius` (50-100)
- Warns about unknown top-level keys
- `validateAndLog()` called automatically after successful `loadFromFile()`
- `ConfigValidationResult` struct with `valid`, `warnings`, `errors` fields
- Improved JSON parse error reporting with offset and error string

**NDI receive timeout & reconnect** — Automatic recovery from network loss
- `QElapsedTimer`-based timeout tracking in NDI capture loop (5 s threshold)
- Automatic reconnection: destroys/recreates NDI receiver (max 10 attempts, 2 s delay)
- New signals: `connectionLost(sourceName)`, `connectionRestored(sourceName)`
- Atomic `m_connectionLost` flag for thread-safe state tracking

**GL_CHECK() debug macro** — OpenGL error visibility
- New header `src/gpu/gl_utils.h` with `GL_CHECK(stmt)` and `GL_CHECK_ERRORS()` macros
- Debug builds: executes GL call, then checks `glGetError()` and logs via `Logger::error` with file/line/statement
- Release builds: zero-overhead no-ops (macros expand to just the statement)
- `glErrorString()` helper converts GLenum to human-readable string

**Undo system — ID-based lookup** — Eliminates use-after-free
- All 8 undo command classes rewritten to store `MixBus*` + `sceneId` + `layerId` (QString UUIDs) instead of raw `Layer*`/`Scene*` pointers
- New `resolveLayer()` and `resolveScene()` free functions: look up fresh pointers at undo/redo time via MixBus
- `UndoManager` gained `setMixBus()` / `mixBus()` API
- `LayerRemoveCommand` stores all property snapshots as constructor parameters
- Merge methods now compare `sceneId` in addition to `layerId`

**AdaptiveQualityController** — Runtime quality adaptation
- Five quality levels: Ultra → High → Medium → Low → Minimal
- Per-level settings for effects, textures, layers, decode threads, output resolution
- Automatic downgrade on FPS < 55, VRAM > 80%, CPU > 85%, GPU temp > 78°C
- Hysteresis timers prevent oscillation (2s downgrade delay, 10s upgrade cooldown)
- `forceQualityLevel()` for manual override; `enableAutoAdaptation()` to resume
- Signals: `qualityLevelChanged`, `qualitySettingsChanged`, `performanceCritical`, `thermalThrottleChanged`
- Fully integrated into `Application` lifecycle: init, signal wiring, shutdown

**ThermalMonitor** — GPU temperature monitoring via NVML
- Dynamic loading of `nvml.dll` (NVIDIA Management Library) — no build-time dependency
- Reads: temperature, fan speed, power draw/limit, GPU/VRAM utilization, clock speeds
- Throttle detection via `nvmlDeviceGetCurrentClocksThrottleReasons`
- Thermal state machine: Normal → Warning (78°C) → Critical (85°C) → Shutdown (95°C)
- Hysteresis recovery at 72°C to prevent alarm oscillation
- AMD ADL support scaffolded (atiadlxx.dll dynamic loading, stub implementation)
- Emergency stop path: thermal shutdown → `Application::emergencyStopRequested`

**Capture Device Watchdog** — Prevents hung decode thread
- FFmpeg `interrupt_callback` installed on `AVFormatContext` in `CaptureDeviceSource`
- `av_read_frame()` aborted after configurable timeout (5s default, 8s for DeckLink)
- Watchdog ping/check pattern using `std::chrono::steady_clock` atomic deadline
- New signal: `watchdogTimeout()` for UI/recovery integration
- `signalLost()` emitted on watchdog trip for automatic recovery path

### Changed — Architecture Improvements

**Animation per-timeline loop** — Fixed loop drift for concurrent timelines
- Each `KeyframeTimeline` now stores its own `m_currentTimeMs` elapsed clock
- `AnimationEngine::tick()` advances per-timeline time independently
- Looping timelines wrap at their own `durationMs()`; non-looping timelines clamp
- `seekTo()` and `stop()` sync all per-timeline clocks to the requested position
- Fixes: timeline A (2 s loop) and timeline B (5 s loop) now loop correctly at their own intervals

**Compositor rotation anchor** — Fixed transform pivot point
- `renderLayer()` now applies translate-to-anchor → rotate → translate-back pattern
- Reads `LayerTransform::anchorX` / `anchorY` (previously ignored, always rotated around origin)
- Anchor point computed in NDC space accounting for scale and position

**Input source limit enforcement** — Prevents resource exhaustion
- `InputManager` now enforces `max_input_sources` (default 32) via `isAtSourceLimit()`
- All 7 `add*Source` methods check capacity before creating the source object
- Logs error and returns empty `QString` when limit is reached
- New `kDefaultMaxSources` constant and `m_maxSources` field

**Structured logging (JSON)** — Production-ready log format
- New `Logger::setJsonFormat(bool)` enables JSON structured output
- JSON fields: `ts` (ISO 8601 with ms), `level`, `msg`, `sub` (subsystem), `thread`
- New `Logger::setLogFile(const QString&)` for optional file output alongside stderr
- All `debug/info/warn/error` methods accept optional `subsystem` parameter
- Backward-compatible: default remains human-readable `[timestamp] [LEVEL] message`

**OutputRouter lifetime safety**
- Added `ScopedTargetAccessor` RAII class: holds mutex while target pointer is in use
- New `scopedTarget(id)` method returns a scoped accessor — safe against concurrent `removeTarget()`
- New `withTarget(id, callback)` method executes a callable under lock
- Legacy `target(id)` method preserved but documented as deprecated
- Move-only semantics: no copy, proper destructor unlocks mutex

**Version consistency**
- Unified version to 2.1.0 across: CMakeLists.txt `project(VERSION)`, `config/default.json`, `installer/LEDWallProMixer.iss`
- `config_version` bumped from 1.0 to 2.0

**Dependency Manager updates**
- Added GPU driver entries: NVIDIA GeForce/Quadro, AMD Adrenalin, Intel Graphics
- Vendor-specific registry detection for each driver family
- FFmpeg entry updated: v7.0, direct download URL, `extractPath` field for one-click extraction
- `app_self_update.minVersion` updated to 2.1.0
- `dependencies.json` version bumped to 2.0

### Documentation

**PERFORMANCE_GUIDE v2.1.0 update**
- Marked `AdaptiveQualityController`, `ThermalMonitor`, `PerformanceMonitor` as [PARTIALLY IMPLEMENTED]
- Updated "Metrics to Monitor" section with active enforcement note
- Updated "Optimized Application Configuration" section — config enforcement now active

**TDR Timeout documentation** — Windows GPU driver timeout guidance
- Added full "Windows TDR" section to PERFORMANCE_GUIDE
- Diagnosis via Event Viewer (Event ID 4101, source `nvlddmkm`)
- PowerShell commands: `TdrDelay`, `TdrDdiDelay`, `TdrDebugMode` registry tweaks
- Best practices: dispatch splitting, `glFinish()` strategy, AdaptiveQualityController

---

## [2.0.0] — 2026-02-11

### Changed — Full Codebase Audit & Refactor (3 passes)

**Pass 3 — Final Audit (February 11, 2026)**

Four parallel audits across all 12 libraries found ~62 issues. All high and medium severity items fixed; minor refactoring applied. Build verified at 0 errors, 0 warnings.

*Critical Fixes*
- `SystemInfo::logGPUInfo()`: VRAM registry read changed from `DWORD` (4 bytes) to `quint64` (8 bytes) to match `REG_QWORD` — old code always silently failed
- `ErrorRecoveryManager::executeRecovery()`: `swFallbackActivated(true)` was emitted inside mutex lock causing deadlock — now deferred via flag and emitted outside lock
- `Compositor::applyEffectChain()`: added `QVariantList` handler in `setUniforms` for vec2/vec3/vec4 — ColorGradingEffect lift/gamma/gain uniforms were silently dropped
- `MotionBlurEffect` shader: fixed div/0 when `n=1` (`float(i) / float(n-1)` → guarded with `n > 1` ternary)
- `DeinterlaceEffect` shader: blend mode even/odd lines now use different mix factors (0.3 vs 0.5) — were identical
- `BorderEffect` shader: rounded-rectangle SDF now returns after drawing — dead code removed
- `ShadowEffect` shader: alpha compositing fixed from incorrect `mix()` to proper over-compositing formula
- `MixBus::onRenderTick()`: TOCTOU race — `programScene()` and `previewScene()` now grabbed under single lock
- `MixBus::startRenderLoop()`: div/0 guard for `fps <= 0` — now defaults to 60

*Medium Fixes*
- `PerformanceBarWidget`: first-tick CPU reading was garbage — added baseline-only first call
- `PresetPage::onLoadPreset()`: file was opened but never read — now reads JSON data with `QJsonDocument::fromJson()`
- `MainWindow` shutdown: null-check on `previewMonitor()` / `programMonitor()` before accessing `viewport()`
- `MainWindow`: CUT tooltip corrected from "Space" to "Ctrl+Shift+C"
- `MainWindow`: FTB button hover (`#3a1a1a`) differentiated from checked (`AccentRed`); added `checked:hover` state
- `RecordingEngine`: `submitVideoFrame()` return value now checked in both encode loop and drain loop — failures logged as dropped frames

*Refactoring & Minor Fixes*
- `DependencyManager`: include paths changed from bare (`"dependency_manager.h"`) to fully-qualified (`"core/dependency_manager.h"`)
- `PerformanceMonitor`: added missing `#include <algorithm>` for `std::min`, `std::max`, `std::clamp`
- `VideoDecoder`: `pause()` and `resume()` now call `setState()` so `stateChanged` signal fires (was directly setting `m_state`)
- `LEDWallMapper::PanelColorCalibration::isNeutral()`: float equality (`== 0.0f`) replaced with epsilon comparison (`std::abs(x) < 1e-5f`)
- `LEDWallMapper`: added `#include <cmath>` for `std::abs()` in epsilon comparison
- `AudioMixer`: added missing `#include <QStringList>` for `m_pgmSources`/`m_pvwSources` member type
- `AudioMixer`: removed dead `m_mixBuffer` member and its allocation (allocated but never indexed)
- `MixBus::cut()` and `autoTransition()`: added `QMutexLocker` before reading `m_previewSceneId` / `m_programSceneId`
- `OutputWindowManager`: bounds-clamped `tierNames[]` index with `std::clamp()`, added `#include <algorithm>`
- `Compositor::applyEffectChain()`: suppressed unused `width`/`height` parameter warnings

**Pass 1–2 — Initial Audit (earlier February 2026)**

**Critical Fixes**
- `main.cpp`: moved `setupOpenGL()` before `QApplication` construction — Qt creates shared GL context during ctor, setting format after has no effect
- `ErrorRecoveryManager`: `fatalError` and `healthChanged` signals now emitted outside mutex scope to prevent deadlock when slots call back into the manager
- `Encoder::submitVideoFrame()`: added `av_frame_make_writable(m_videoFrame)` before `sws_scale` — codec B-frame lookahead holds internal ref, causing silent video corruption
- `Encoder::submitAudioSamples()`: same `av_frame_make_writable()` fix for audio frame
- `InputSource::m_firstFrameDelivered`: changed from `bool` to `std::atomic<bool>` — data race from DeckLink callback thread
- `InputSource::recordFrameDelivered()`: emit `firstFrameReady()` outside mutex lock
- `Encoder::cleanup()`: fixed file handle leak when `avformat_write_header()` fails — now checks `m_fmtCtx->pb` instead of `m_headerWritten`
- `Encoder::submitAudioSamples()`: fixed stereo audio corruption — pass all `m_audioFrame->data` output planes to `swr_convert`
- `StreamDeckProvider::openDevice()`: added `FILE_FLAG_OVERLAPPED` to `CreateFileW` — the read loop uses overlapped I/O, which is undefined behavior without this flag
- `XKeysProvider::openDevice()`: same `FILE_FLAG_OVERLAPPED` fix
- `DeckLinkInputSource::QueryInterface()`: validate IID against `IID_IUnknown` and `IID_IDeckLinkInputCallback` before returning
- `LEDWallMapper::contentRect()`: clamp width/height to `std::max(0, ...)` to prevent negative-dimension `QRect`
- `LEDWallMapper::panel()`: return `std::optional<PanelConfig>` by value instead of raw pointer into `m_panels` vector

**High-Priority Fixes**
- `MainWindow` about dialog: version updated from "v1.4.0" to "v2.0.0", "OpenGL 4.6" to "OpenGL 3.3"
- `VirtualConsolePage`: version command now uses `QCoreApplication::applicationVersion()` dynamically
- `DeckLinkOutput::deviceName()`: added `SysFreeString()` on BSTR from `GetDisplayName()` — was leaking COM-allocated string
- `VideoEngine::m_nextId`: changed from `mutable int` to `mutable std::atomic<int>{1}` — data race fix
- `LEDWallMapper::fromJson()`: emit `layoutChanged()` outside lock scope
- `DependencyManager::detectRegistry()`: reset `bufSize` before second `RegQueryValueExW` call; fixed brace mismatch
- `StreamOutput::submitVideoFrame()`: return value now checked; warns on failure
- `StreamDeckProvider` + `XKeysProvider`: `WriteFile` calls now use proper `OVERLAPPED` struct for overlapped handles
- `RecordingEngine::stopRecording()`: check `wait()` return — call `terminate()` + `wait()` if thread does not stop within 10 s
- `StreamOutput::stopStream()`: same terminate-on-timeout pattern
- `MixBus::s_nextSceneNum`: changed from `static int` to `static std::atomic<int>`
- `MediaPool::clear()`: emit `mediaRemoved` for each item so connected UI stays in sync

**Medium Fixes**
- `ProjectManager::writeToFile()`: check `file.write()` return value; call `file.flush()` before close
- `Layer::setSource()`: added `m_sourceMutex` protection for `m_sourceId`/`m_source` data race between UI and render thread; `sourceId()` and `source()` getters now lock
- `EffectChain`: added `QMutex m_mutex` — all methods (`addEffect`, `removeEffect`, `moveEffect`, `clear`, `effectCount`, `effectAt`, `findById`, `enabledEffects`, `hasEnabledEffects`, `toJson`) now lock for thread safety; signals emitted outside lock
- `Encoder::open()` / `close()`: `stateChanged` signal emitted outside `QMutexLocker` scope
- `AudioBackend`: track `m_comInitialized` state; `CoUninitialize()` only called if COM init succeeded (not `RPC_E_CHANGED_MODE`)
- `CaptureDeviceManager::mergeDeviceList()`: replaced unlock/relock pattern with collect-then-emit to prevent iterator invalidation from re-entrant slot calls

**Documentation**
- Replaced `README.md` with comprehensive English user-facing documentation
- Replaced `docs/ARCHITECTURE.md` with comprehensive English developer reference
- Created `ROADMAP.md` with v2.1 – v3.0 future plans
- All sidebar page names translated to English (Inputs, Outputs, Effects)

**Internationalisation**
- Translated **all** Italian UI strings to English across 20+ source files (~160+ strings total)
- `pip_presets.cpp`: "Schermo intero" → "Full Screen", "Centro (1/3)" → "Center (1/3)"
- Version updated to 2.0.0 across `main.cpp`, `CMakeLists.txt`, and documentation

---

## [0.8.0-alpha] — 2026-02-10

### Added

**Audio Engine (Phase 6)**
- `AudioBuffer` (`audio/audio_buffer.h/cpp`): lock-free SPSC ring buffer for low-latency audio
  - Power-of-two capacity, interleaved Float32 storage
  - Producer: `write(data, frames)`, `writeSilence(frames)`
  - Consumer: `read(dest, frames)`, `peek()`, `skip()`
  - Atomic read/write positions with acquire/release ordering
  - `alignas(64)` for cache-line separation (false sharing prevention)
- `AudioBackend` (`audio/audio_backend.h/cpp`): WASAPI event-driven audio backend
  - Device enumeration via `IMMDeviceEnumerator`
  - Shared mode rendering with `IAudioClient` + `IAudioRenderClient`
  - Dedicated render thread (`THREAD_PRIORITY_TIME_CRITICAL`)
  - Event-driven: `WaitForMultipleObjects` on stop + render events
  - `RenderCallback`: `function<void(float*, int, int)>` for mixing
  - `DeviceInfo` struct: id, name, maxChannels, sampleRate, isDefault
  - Metrics: estimated latency, underrun counter
  - Compilable stub for non-Windows platforms
- `AudioChannel` (`audio/audio_channel.h/cpp`): per-source audio channel
  - Atomic volume (0–1, default 0.8), pan (-1 left → +1 right)
  - Mute/solo with atomic bool and global solo state propagation
  - VU metering: RMS + peak levels in dB with peak hold (2 s) and falloff (26 dB/s)
  - Clipping detection (threshold -0.1 dB)
  - Integrated `AudioBuffer` (SPSC ring buffer)
- `AudioMixer` (`audio/audio_mixer.h/cpp`): multi-channel mixer orchestrator
  - Channel CRUD with sourceId-based lookup
  - Master bus: volume, mute, VU metering with peak hold
  - **Audio Follows Video (AFV)**: cross-fade gain based on PGM/PVW source lists and transition progress
  - `renderCallback()` (hot path): mix channels → volume × pan × AFV gain → master volume → clamp → VU metering
  - JSON serialization of all channel settings + master config
  - Solo state propagation across channels
- `AudioSync` (`audio/audio_sync.h/cpp`): A/V synchronization
  - `CorrectionMode` enum: None, SpeedAdjust, FrameSkip, HardResync
  - Drift history (moving average, 16 samples)
  - Adaptive thresholds: <5 ms = locked, 20–50 ms = speed adjust (±2 %), 50–200 ms = frame skip, >200 ms = hard resync
  - `correctionFactor()` for resampler speed adjustment
  - Configurable lip-sync compensation offset
  - Signals: `syncStateChanged`, `hardResyncTriggered`, `driftUpdated`
- `audio_types.h`: audio constants (48 kHz, stereo, 1024 frames buffer), `SampleFormat` enum, `AudioFormat` struct, utility functions (`linearToDb`, `dbToLinear`, `clampSample`, `equalPowerPan`)

### Changed
- `CMakeLists.txt`: version bumped to 0.8.0, added `audio` library (5 .cpp), linked to `core Qt6::Core`, Windows: `ole32 uuid`
- `Application`: `AudioMixer` created after MixBus, initialized, exposed to MainWindow via `setAudioEngine()`, shutdown after MixBus
- `MainWindow`: added `setAudioEngine(audio::AudioMixer*)` to receive audio engine pointer
- Libraries `ui` and `LEDWallProMixer` linked to `audio`

### Fixed
- `compositor.cpp`: clarified misleading comment on blend mode shader (applyBlend defined but not called, added TODO for ping-pong FBO)
- `mix_bus.cpp`: fixed race condition in `swapPreviewProgram()` — capture scene IDs before unlocking mutex
- `transition.cpp`: fixed double `progressChanged` signal in `tick()` — reordered: check completion first, then emit
- `compositor.cpp`: replaced hardcoded `3.14159265f` with `M_PI`, added `#define _USE_MATH_DEFINES` for MSVC

---

## [0.7.0-alpha] — 2026-02-10

### Added

**Compositing & Layer System + Transitions (Phase 4 + Phase 5)**
- `Layer` (`compositing/layer.h/cpp`): single compositing layer with InputSource, 2D transform, blend mode, opacity, z-order
  - 16 blend modes (Normal → Luminosity, matching GLSL constants)
  - `LayerTransform` struct: posX/Y, scaleX/Y, rotation, anchor, crop (4 edges), isIdentity(), visibleRect(), reset()
  - Thread-safe: `std::atomic` for scalars (visible, solo, locked, opacity, blendMode, zOrder), `QMutex` for transform/name/tint
  - UUID-based layer IDs via `QUuid`
  - Hot-swap source with `setSource()`
- `Scene` (`compositing/scene.h/cpp`): ordered layer collection (z-order bottom-to-top)
  - Layer management: add, insert, remove, move, swap, duplicate, clear
  - Solo support: `visibleLayers()` respects solo flag (if any layer is solo, show only those)
  - Configurable background color
  - Full JSON serialization (layers, transform, tint, blend mode, source IDs)
  - `fromJson()` with `sourceLookup` callback for reconstruction from InputManager
- `Compositor` (`compositing/compositor.h/cpp`): GPU off-screen compositing pipeline
  - Shared OpenGL context (shared with main app context)
  - Dual FBO: compositing (RGBA8 + depth24) + blending (for transitions)
  - Inline GLSL shaders (330 core):
    - Layer vertex/fragment: transform matrix, 12 blend mode functions, crop discard, tint, opacity
    - Blend fragment: `mix(textureA, textureB, progress)` for transitions
  - Multi-format texture upload: RGBA32, BGRA32, RGB24, BGR24, YUV420P (Y-plane), NV12 (Y-plane)
  - Pre-allocated texture cache (max 32 layer textures, frame-to-frame reuse)
  - Fullscreen quad VAO/VBO
  - `compose(Scene*)` → `CompositeFrame` (textureId + metadata)
  - `blend(frameA, frameB, progress)` → blended frame for transitions
  - `readback()` → `QImage` for preview thumbnails
  - Metrics: `lastComposeTimeMs`, `totalFramesComposited`
- `TransitionEngine` (`compositing/transition.h/cpp`): PVW → PGM transition engine
  - 15 transition types: Cut, Dissolve, Wipe (L/R/U/D/Diag), Slide (L/R/U/D), Push (L/R), Zoom (In/Out)
  - 5 easing curves: Linear, EaseIn, EaseOut, EaseInOut, Smooth (smoothstep Hermite)
  - `TransitionConfig` struct: type, durationMs, easing, reverse
  - Timer-based auto-transition with nanosecond precision (`QElapsedTimer`)
  - Manual T-Bar: `startManualTransition()`, `setManualProgress()`, `completeManualTransition()`, `cancelManualTransition()`
  - `tick()` per-frame: advance progress, emit `progressChanged()`, complete with `completed()`
  - Instant cut via `cut()`
- `MixBus` (`compositing/mix_bus.h/cpp`): central orchestrator
  - Scene management: create, remove, lookup by ID/index, scenes list
  - Preview/Program: `setProgramScene()`, `setPreviewScene()`, automatic swap
  - Render loop: `QTimer`-driven at configurable Hz, `renderOnce()` for thumbnails
  - Tick flow: compose PGM → (if transition active) compose PVW + blend → emit frames
  - Automatic PVW ↔ PGM swap on transition completion
  - `autoTransition()`, `cut()`, direct access to `TransitionEngine`
  - Layer shortcuts: `addLayerToProgram()`, `addLayerToPreview()`
  - Full JSON serialization (scenes + PVW/PGM state + transition config)
  - Signals: `programFrameReady`, `previewFrameReady`, `scenesChanged`, `programPreviewSwapped`, `renderMetrics`

### Changed
- `CMakeLists.txt`: added `compositing` library (layer.cpp, scene.cpp, compositor.cpp, transition.cpp, mix_bus.cpp), linked to core, video, display, Qt6::Core/Gui/OpenGL/OpenGLWidgets
- `Application`: MixBus created and initialized after OutputWindowManager, shutdown before DisplayManager
- `MainWindow`: added `setMixBus()` to receive MixBus pointer
- Version bumped from 0.6.0 to 0.7.0

---

## [0.6.0-alpha] — 2026-02-10

### Added

**Hardware Optimization (Phase 3.5)**
- `HWAccelManager`: select best HW decoder per codec + GPU with probe of 8 codecs × 4 APIs
  - Priority chain: NVIDIA (NVDEC = 100, D3D11VA = 80), AMD (D3D11VA = 100, AMF = 90), Intel (QSV = 100)
  - HW device context creation (`av_hwdevice_ctx_create`) for CUDA / D3D11VA / QSV
  - HW frame transfer GPU → CPU (`av_hwframe_transfer_data`) with metadata copy
  - Automatic fallback to software decoder if HW unavailable
- `DeviceProfileDatabase`: optimized profiles for professional hardware
  - Blackmagic DeckLink (4K/8K Extreme, Duo/Quad, Mini Recorder): PCIe DMA, UYVY422, forceFlush
  - Elgato (4K60 Pro, Cam Link, HD60): NV12, buffer 128–256 MB
  - Roland (V-8HD, VR series, UVC-01): YUYV422, broadcast-oriented
  - Focusrite (18i20, 4i4, 2i2, Solo, Clarett): ASIO low-latency audio profiles
  - Behringer (UMC404, X32, Xenyx): versatile audio profiles
  - Automatic brand detection by device name
- GPU Vendor Detection: PCI Vendor ID (0x10DE = NVIDIA, 0x1002 = AMD, 0x8086 = Intel)
  - Fallback detection via name heuristics (GeForce, Radeon, Iris)
  - Vendor-specific PerformanceHints and HW decode suffix configuration

### Changed
- `GPUManager`: vendor detection via PCI Vendor ID, HW decoder suffix config per vendor
- `VideoDecoder`: `tryOpenHWCodec()` with auto-fallback SW, `isHWPixelFormat()` detection
  - StreamInfo extended with `hwAccelerated` flag + `hwDecoderName`
- `CaptureDeviceSource`: auto-detect brand and apply optimized profile on open
- `CaptureDeviceManager`: auto-classify brand/category during DirectShow enumeration
- `InputManager`: accepts GPUManager, creates HWAccelManager, wires HW decode to every FileInputSource
- `Application`: `initializeManagers()` passes GPUManager to InputManager (full wiring)

### Fixed
- `Application::initializeManagers()`: InputManager now receives GPUManager (HW accel was inactive)
- `CaptureDeviceSource::nextFrame()`: uses `m_profile.maxConsecutiveErrors` instead of hardcoded constant
- `CaptureDeviceProfile::interface` → `deviceInterface` (Windows macro conflict with `objbase.h`)

---

## [0.5.0-alpha] — 2026-02-10

### Added

**Input Management System (Phase 3)**
- `InputSource`: abstract class with lifecycle (Created → Opening → Ready → Streaming → Stopped → Error)
  - 8 source types: VideoFile, CaptureDevice, Image, AudioFile, PDF, TestPattern, Color, NDI
- `FileInputSource`: video file from disk, any FFmpeg codec
- `ImageInputSource`: static images + animated GIF (PNG, JPG, BMP, TIFF, WebP, TGA, ICO, SVG, EXR, HDR — 19 formats)
- `AudioInputSource`: audio with VU-meter/waveform (MP3, WAV, AAC, FLAC, OGG, OPUS, WMA, AIFF, M4A, AC3, DTS — 18 formats)
  - `std::atomic<float>` for thread-safe VU levels
- `ColorInputSource`: solid RGBA32 color source with color picker
- `TestPatternSource`: 6 broadcast patterns (SMPTE, ColorBars, Gradient, Grid, Checkerboard, White)
- `CaptureDeviceSource`: live DirectShow capture (USB/PCIe), pixel format mapping (YUYV422, UYVY422, NV12, GRAY8)
- `CaptureDeviceManager`: DirectShow enumeration, hot-plug detection, format query
- `CodecManager`: runtime FFmpeg codec scan, HW decode detection (DXVA2, CUDA, QSV, D3D11VA, Vulkan)
- `InputManager`: centralized management with 6 add methods, QMutex thread-safe, signal routing
- `InputManagerPage`: source table, File/Capture/Color/Pattern buttons, device dropdown, refresh codecs

### Changed
- Build: added `libavdevice` to FFmpeg dependencies
- CMake: new source files for input/capture/codec manager

---

## [0.3.0-alpha] — [0.4.0-alpha] — 2026-02-10

### Added

**Output Management System (Phase 2)**
- `GPUManager` complete: DXGI enumeration, auto-select discrete GPU by VRAM, GPU tier, PerformanceHints
- `DisplayManager` complete: robust hot-plug with 250 ms debounce, stable MD5 IDs, config cache, smart 3-step merge
- PVW ↔ PGM 8-slot: bidirectional sync, "None" combo, duplicate detection with warning
- `FullscreenOutputWindow`: borderless QOpenGLWidget, 8 SMPTE test patterns, identify overlay (3 s)
  - Continuous render timer, VSync/swap configurable, hidden cursor
- `OutputWindowManager`: 8 max slots, save/load JSON, hot-plug reaction, FeedRole guard (Preview never goes live)
- `OutputManagerPage`: 8-row table, test pattern combo, fullscreen toggle, identify, global actions

### Changed
- `Application`: full wiring GPUManager → OutputWindowManager → PerformanceHints
- Main window: integrated OutputManagerPage as tab/page

---

## [0.2.0-alpha] — 2026-02-09

### Added

**Video Engine (Phase 1)**
- `VideoDecoder`: complete FFmpeg 8.0 video decoder with `#ifdef HAVE_FFMPEG`
  - File open via `avformat_open_input`, best stream detection
  - Multi-threaded decoding (`FF_THREAD_FRAME | FF_THREAD_SLICE`)
  - Precise seek with `avformat_seek_file` + `avcodec_flush_buffers`
  - Stream info: width, height, fps, duration, codec, pixel format
  - All FFmpeg codecs supported (H.264, H.265, ProRes, VP9, AV1, etc.)
- `VideoFrame`: multi-plane struct for decoded pixel data
  - Enum `PixelFormat`: YUV420P, NV12, YUV422P, YUV444P, RGB24, RGBA32, BGR24, BGRA32, P010LE
  - `OwnedVideoFrame`: deep-copy with ownership via `unique_ptr<uint8_t[]>`
- `VideoEngine` rewritten: video source management with decoder, add/remove source

**GPU / Rendering**
- `ShaderManager`: OpenGL shader compilation, linking and caching
  - Built-in inline shaders: YUV420 → RGB (BT.709), NV12 → RGB, RGBA passthrough
  - File loading via QFile with error reporting
- `VideoViewport`: QOpenGLWidget for real-time video rendering
  - Separate Y/U/V textures (GL_R8) with `glTexSubImage2D` upload
  - Fullscreen quad with VAO/VBO, shader switching per pixel format
  - FPS measurement with `QElapsedTimer`
  - Uses `QOpenGLExtraFunctions` for VAO support (OpenGL 3.0+)

**UI**
- `MainWindow` rewritten with splitter layout: sources | viewport + controls | outputs
- Add Source: QFileDialog with video filters (MP4, MKV, AVI, MOV, WebM)
- Playback controls: Play / Pause / Stop
- Seek slider with time display (mm:ss)
- Real-time FPS indicator
- Source list with selection for playback

**Build System**
- FFmpeg 8.0 dev SDK integrated in `third_party/ffmpeg/`
- CMake: auto-detect FFmpeg, IMPORTED targets, DLL auto-copy post-build
- `ENABLE_FFMPEG` option (ON by default)
- `HAVE_FFMPEG` compile definition for conditional compilation
- VS Code tasks updated for VS2022 BuildTools + CMAKE_PREFIX_PATH
- Removed deprecated Qt 5 flags (`AA_EnableHighDpiScaling`, `AA_UseHighDpiPixmaps`)

### Changed
- `main.cpp`: removed deprecated Qt 5 `setAttribute` (HiDPI is default in Qt 6)
- `application.cpp`: `sourceCount()` instead of `compositorCount()`
- `.gitignore`: added `third_party/ffmpeg/ffmpeg-*/`

---

## [0.1.0-alpha] — 2026-02-09

### Added

**Build System**
- CMake configuration with modular targets (core, gpu, video, display, ai, ui)
- Ninja and MSVC builds supported
- VS Code tasks for configure, build debug/release, clean, run
- Build scripts for Windows and Linux

**Core**
- `Logger`: thread-safe logging with 4 levels, UTC timestamp, global filter
- `ConfigManager`: JSON config load/save, get/set values
- `SystemInfo`: OS, kernel, CPU architecture detection
- `PerformanceMonitor`: complete header (436 lines) with data structures for system, application, and alert metrics — .cpp implementation planned

**GPU**
- `GPUManager`: adapter detection structure — initially uses Qt screen info placeholder
- `AdapterInfo`: struct with id, name, isPrimary

**Video**
- `VideoEngine`: compositor map management (name + active state) — no actual video
- `VideoCompositor`: base struct with name and active flag

**Display**
- `DisplayManager`: Qt display scanning, custom resolution per output, virtual display fallback
- `OutputState/DisplayInfo/OutputConfiguration`: complete data structures

**AI**
- `AIProcessor`: structure with hardcoded model list — no inference

**UI**
- `MainWindow`: File/Help menus, toolbar, source list, output table, status bar
- `OutputConfigDialog`: custom resolution configuration (width/height/refresh rate)
- Emergency stop handler

**Shaders**
- `vertex_shader.glsl`: transform pipeline with instanced rendering and LED wall support
- `fragment_shader.glsl`: 16 blend modes, color grading, LED calibration, AI enhancement
- `compute_ai_upscale.glsl`: compute shader for upscaling with bilateral denoise

**Application**
- `Application`: main controller with lifecycle management and snapshot timer
- `main.cpp`: entry point with OpenGL 4.6 setup, Vulkan fallback, CLI parsing

**Documentation**
- README.md, PROJECT_OVERVIEW.md, ROADMAP.md, CHANGELOG.md
- docs/ARCHITECTURE.md, docs/PERFORMANCE_GUIDE.md, docs/QUICK_START.md
- Default and debug configuration files (default.json, debug.json)

### Not Yet Implemented
- Video pipeline (FFmpeg, decode, playback)
- OpenGL rendering pipeline (context, render loop, FBO)
- Real GPU detection (DXGI, NVML)
- Input sources
- Transitions
- Audio
- Recording / Streaming
- AI inference

---

## Future Versions

See [ROADMAP.md](ROADMAP.md) for the full development plan (v2.1 → v3.0).
