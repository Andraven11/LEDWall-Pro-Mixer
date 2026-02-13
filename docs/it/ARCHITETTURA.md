# Architettura Software

**LEDWall Pro Mixer v3.0.0** · Riferimento Tecnico Completo

---

## Principi Architetturali

1. **Isolamento dei Moduli** — ogni sottosistema compila in una libreria statica indipendente
2. **Rendering GPU-First** — tutto il compositing e gli effetti vivono nella pipeline OpenGL
3. **Audio Lock-Free** — l'audio real-time usa atomic e ring buffer, mai mutex
4. **Separazione dei Thread** — render, audio, decodifica e UI girano su thread dedicati
5. **Zero-Allocation nel Percorso Critico** — i callback render e audio non allocano mai memoria heap
6. **Cablaggio Signal-Slot** — la classe Application connette i moduli solo via signals/slots Qt
7. **Degradazione Graduale** — hardware o librerie mancanti vengono rilevati e bypassati

---

## Mappa dei Moduli

```
┌──────────────────────────────────────────────────────┐
│                   APPLICAZIONE                       │
│  main.cpp → Application (cablaggio, ciclo di vita)   │
├──────────┬───────────┬───────────┬───────────────────┤
│   UI     │ DISPLAY   │COMPOSITING│   REGISTRAZIONE   │
│  Qt6     │ Output    │ MixBus    │   Encoding FFmpeg  │
│ widget   │ Multiview │ Scene     │   SRT / RTMP       │
│ toolbar  │ LED map   │ Livelli   │   output stream    │
│ sidebar  │ NDI out   │ Transiz.  │                    │
│          │           │ Pipe HDR  │                    │
├──────────┼───────────┼───────────┼───────────────────┤
│  VIDEO   │   GPU     │ EFFETTI   │   AUDIO            │
│ sorgenti │ OpenGL    │ LUT       │   Motore WASAPI    │
│ FFmpeg   │ shader    │ chroma    │   mixer / canali   │
│ NDI in   │ Pool FBO  │ colore    │   effetti DSP      │
│ cattura  │ gest. tex │ sfocatura │   ring buffer      │
├──────────┼───────────┼───────────┤                    │
│ANIMAZIONE│    AI     │ REMOTO    │                    │
│ keyframe │ rilevam.  │ WebSocket │                    │
│ easing   │ scene     │ API REST  │                    │
│ timeline │           │ (condiz.) │                    │
├──────────┴───────────┴───────────┴───────────────────┤
│                      CORE                            │
│  Config · Macch. a stati · FPS · Timecode · Versione │
└──────────────────────────────────────────────────────┘
```

---

## Albero Sorgenti

```
src/  (~130 .cpp + ~130 .h file)
├── main.cpp
├── application.h / .cpp
│
├── core/          (18 file)  Configurazione, StateMachine, FPSCounter, TimecodeGenerator,
│                             VersionInfo, AdaptiveQualityController, DependencyManager,
│                             ThermalMonitor, AutoUpdate
│
├── gpu/           (14 file)  ShaderProgram, FrameBufferObject, TextureManager,
│                             ShaderCache, GLFormatHelper, GPUMemoryTracker
│
├── video/         (20 file)  MediaSource, FFmpegDecoder, CaptureSource, NDISource,
│                             ColorGenerator, TestPatternGenerator, InputManager,
│                             VideoFormat, ImageSource, AudioFileSource
│
├── display/       (14 file)  OutputWindow, MultiViewRenderer, LEDPanelMapper,
│                             NDIOutput, DeckLinkOutput, AJAOutput, VirtualCameraOutput,
│                             OutputRouter
│
├── audio/         (22 file)  WASAPIEngine, AudioMixer, AudioChannel, RingBuffer,
│                             VUMeter, AudioEffect, AudioEffectChain, EqEffect,
│                             CompressorEffect, LimiterEffect, DelayEffect
│
├── effects/       (14 file)  ColorGrading, LUTProcessor, ChromaKey, BlurEffect,
│                             SharpenEffect, CropEffect, BorderEffect, DeinterlaceEffect,
│                             MotionBlurEffect, MaskEffect
│
├── compositing/   (16 file)  Scene, Layer, BlendMode, TransitionEngine, MixBus,
│                             Compositor, USKBus, DSKBus, HDRPipeline,
│                             StingerTransition
│
├── animation/     (8 file)   Keyframe, EasingFunctions, AnimationTimeline,
│                             PropertyAnimator
│
├── recording/     (10 file)  RecordingEngine, EncoderSession, StreamOutput,
│                             SRTOutput, RecordingFormat
│
├── remote/        (4 file)   RemoteControlServer (condizionale su Qt6::WebSockets)
│
├── ai/            (6 file)   SceneDetector, AutoCut, ContentAnalyzer
│
├── ui/            (30+ file) MainWindow, Toolbar, SidebarManager, 18 pagine laterali,
│                             PreviewWidget, ProgramWidget, dialoghi
│
└── shaders/       (12 file)  vertex.glsl, blend_*.glsl, chroma_key.glsl, lut.glsl,
                              transition_*.glsl, pq_transfer.glsl, hdr_tonemap.glsl
```

---

## Sistema di Build

### Struttura CMake
- **`CMakeLists.txt` Radice** — definizione progetto, opzioni, 13 librerie statiche + 1 eseguibile
- **GoogleTest v1.14.0** — scaricato via `FetchContent`, 192 test in 12 suite
- **Remote Condizionale** — `find_package(Qt6 COMPONENTS WebSockets QUIET)` controlla la libreria remote

### Librerie Statiche (13)
| Libreria | Dipendenze |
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
| `remote` | core, compositing, audio, recording, Qt6::WebSockets (condizionale) |

### Opzioni CMake Principali
| Opzione | Default | Descrizione |
|---|---|---|
| `ENABLE_FFMPEG` | OFF | Abilita decodifica/codifica video FFmpeg |
| `ENABLE_NDI` | OFF | Abilita I/O video NDI |
| `ENABLE_DECKLINK` | OFF | Abilita supporto Blackmagic DeckLink |
| `ENABLE_AJA` | OFF | Abilita supporto AJA NTV2 |
| `ENABLE_CUDA_OPTIMIZATION` | OFF | Abilita calcolo GPU CUDA |
| `CUDA_ARCHITECTURES` | 75 | Compute capability CUDA target |

---

## Modello dei Thread

```
┌─────────────┐  ┌──────────────┐  ┌───────────────┐
│  Main/UI    │  │  Render      │  │  Audio        │
│  (ciclo     │  │  (timer      │  │  (callback    │
│   eventi Qt)│  │   60 Hz)     │  │   WASAPI)     │
│             │  │              │  │               │
│ • widget    │  │ • composit.  │  │ • ring buffer │
│ • segnali   │  │ • transizioni│  │ • catena DSP  │
│ • MixBus    │  │ • effetti    │  │ • VU metering │
│ • remoto    │  │ • output     │  │               │
└─────────────┘  └──────────────┘  └───────────────┘

┌─────────────┐  ┌──────────────┐  ┌───────────────┐
│  Decode ×N  │  │  Record      │  │  NDI I/O      │
│  (worker    │  │  (encoding   │  │  (thread      │
│   FFmpeg)   │  │   FFmpeg)    │  │   libndi)     │
│             │  │              │  │               │
│ • per-sorg. │  │ • H.264/H265│  │ • NDI recv    │
│ • upload GPU│  │ • SRT/RTMP   │  │ • NDI send    │
└─────────────┘  └──────────────┘  └───────────────┘
```

### Comunicazione Inter-Thread
- **UI → Render**: flag `std::atomic<>`, snapshot di scena lock-free
- **UI → Audio**: `std::atomic<float>` per volume/mute, `AudioEffectChain::Snapshot` per parametri DSP
- **Decode → Render**: Triple-buffer con swap atomico dell'indice
- **Callback audio**: letture ring buffer lock-free, nessuna allocazione heap
- **Remote → UI**: segnali Qt accodati tra thread

---

## Pipeline OpenGL

### Ordine dei Pass di Rendering
1. **Upload Sorgente** — frame decodificati → texture GPU (`GL_TEXTURE_2D`)
2. **Pass Effetti** — effetti per livello (LUT, chroma key, sfocatura, color grading)
3. **Pass Compositing** — fusione livelli con 18 modalità, z-order, opacità
4. **Pass Transizioni** — transizione PVW→PGM (dissolve, wipe, slide, push, zoom, stinger)
5. **Pass Output** — framebuffer finale → finestre output, NDI, registrazione, webcam virtuale

### Pipeline HDR (v3.0.0)
- Formato FBO: `GL_RGBA16F` (HDR) o `GL_RGBA8` (SDR)
- Shader PQ EOTF: linearizza i dati codificati ST 2084
- Compositing in luce lineare (gamut BT.2020 o DCI-P3)
- Tone mapping: Reinhard Extended / ACES Filmic / Hable prima dell'output
- Shader PQ OETF: ri-codifica per output display HDR

### Modalità di Fusione (18)
Normal, Multiply, Screen, Overlay, Darken, Lighten, Color Dodge, Color Burn, Hard Light, Soft Light, Difference, Exclusion, Hue, Saturation, Color, Luminosity, Mask Alpha, Mask Luminance.

---

## Integrazione FFmpeg

### Pipeline di Decodifica
```
File → avformat_open_input → av_read_frame → avcodec_send_packet
    → avcodec_receive_frame → sws_scale (in RGBA) → upload texture GL
```

### Pipeline di Codifica
```
GL read pixels → sws_scale (RGBA→YUV) → avcodec_send_frame
    → avcodec_receive_packet → av_interleaved_write_frame → File/SRT/RTMP
```

### Codec Supportati
- **Decodifica**: Tutti i codec FFmpeg 8.0 (H.264, H.265, VP8, VP9, AV1, ProRes, DNxHD, ecc.)
- **Codifica**: H.264 (`libx264`), H.265 (`libx265`), NVENC (`h264_nvenc`, `hevc_nvenc`)

---

## Pipeline Audio

```
┌──────────┐    ┌──────────────┐    ┌──────────────────────────────┐
│ Decodifica│───▶│ Ring Buffer  │───▶│ Catena DSP (per canale)      │
│ (FFmpeg)  │   │ (lock-free)  │    │ EQ → Compress → Limit → Delay│
└──────────┘    └──────────────┘    └──────────────┬───────────────┘
                                                   │
                                    ┌──────────────▼───────────────┐
                                    │ Volume / Pan / Mute / Solo   │
                                    └──────────────┬───────────────┘
                                                   │
                                    ┌──────────────▼───────────────┐
                                    │ Bus di Mix (somma canali)    │
                                    └──────────────┬───────────────┘
                                                   │
                                    ┌──────────────▼───────────────┐
                                    │ Output WASAPI (event-driven) │
                                    └──────────────────────────────┘
```

### Effetti DSP (v3.0.0)
| Effetto | Algoritmo | Parametri Chiave |
|---|---|---|
| **EQ** | Biquad IIR a 8 bande | Frequenza, guadagno, Q, tipo filtro ×8 |
| **Compressore** | Feed-forward RMS | Soglia, rapporto, attacco, rilascio, makeup, knee |
| **Limiter** | Brickwall peak | Ceiling, rilascio (attacco 0.1ms fisso) |
| **Delay** | Buffer circolare | Tempo (0–2s), feedback, mix wet/dry |

---

## API di Controllo Remoto (v3.0.0)

### Architettura
- **WebSocket** (porta 9800): Connessione persistente, bidirezionale, broadcast eventi
- **REST** (porta 9801): HTTP stateless, CORS abilitato, request/response JSON
- Build condizionale — richiede `Qt6::WebSockets`

### Set di Comandi (15 comandi)
| Comando | Descrizione |
|---|---|
| `getStatus` | Scena program/preview corrente, stato registrazione/streaming |
| `cut` | Transizione Cut istantanea |
| `autoTransition` | Transizione Auto temporizzata |
| `setProgramScene` | Cambia scena program per nome |
| `setPreviewScene` | Cambia scena preview per nome |
| `getScenes` | Lista tutte le scene |
| `setMasterVolume` | Imposta volume master (0.0–1.0) |
| `setMasterMuted` | Mute/unmute master |
| `setChannelVolume` | Imposta volume canale per indice |
| `setChannelMuted` | Mute/unmute canale per indice |
| `getAudioState` | Stato completo del mixer audio |
| `startRecording` | Avvia registrazione |
| `stopRecording` | Ferma registrazione |
| `startStreaming` | Avvia streaming |
| `stopStreaming` | Ferma streaming |

### Eventi (broadcast a tutti i client WebSocket)
`sceneChanged`, `transitionStarted`, `transitionCompleted`, `audioLevelUpdate`

---

## Pattern di Design

| Pattern | Utilizzo |
|---|---|
| **Observer** | Segnali/slot Qt per tutta la comunicazione tra moduli |
| **Strategy** | Modalità fusione per livello, tipo transizione per mix |
| **Factory** | `MediaSource::create()` basato sul tipo di sorgente |
| **Singleton** | Nessuno — tutti gli oggetti sono posseduti da `Application` |
| **RAII** | Risorse OpenGL, contesti FFmpeg, stream WASAPI |
| **Triple Buffer** | Passaggio frame decodifica → render |
| **Ring Buffer** | Trasporto campioni audio |
| **Snapshot** | Letture configurazione lock-free (parametri DSP audio, stato scena) |
| **Command** | Mappa dispatch comandi RemoteControlServer |
| **Macchina a Stati** | Stati ciclo di vita applicazione (Init → Ready → Running → Shutdown) |

---

## Convenzioni di Codifica

### Nomenclatura
- **Classi**: `PascalCase` (es. `AudioEffectChain`)
- **Metodi**: `camelCase` (es. `processBlock()`)
- **Membri**: `m_camelCase` (es. `m_enabled`)
- **Costanti**: `UPPER_SNAKE_CASE` o `constexpr` (es. `MAX_BANDS`)
- **Namespace**: `lowercase` (es. `audio`, `compositing`, `remote`)

### Header
- `#pragma once` — nessun include guard
- Forward-declare dove possibile
- Ordine include: stesso modulo, progetto, Qt, STL, terze parti

### Thread Safety
- Parametri percorso critico: `std::atomic<float>` / `std::atomic<bool>`
- Stato complesso: pattern snapshot-copy (scrittura sotto lock, lettura lock-free)
- Mai chiamare `new` / `delete` nei callback render o audio
- Callback WASAPI e render devono essere wait-free

### Memoria
- Smart pointer: `std::unique_ptr` ovunque, `std::shared_ptr` solo dove serve proprietà condivisa
- Buffer pre-allocati per tutti i percorsi real-time
- Nessun container STL nei percorsi critici (ring buffer e array fissi pre-allocati)

### Gestione Errori
- `qWarning()` / `qCritical()` per errori recuperabili
- `Q_ASSERT` per invarianti in fase di sviluppo
- Degradazione graduale: funzionalità mancanti loggano un warning e si disabilitano

---

## Ordine di Shutdown

```
1.  Ferma streaming
2.  Ferma registrazione
3.  Ferma server controllo remoto
4.  Ferma superfici di controllo MIDI
5.  Ferma timeline animazioni
6.  Ferma timer di render
7.  Svuota MixBus
8.  Rilascia finestre output
9.  Rilascia output NDI
10. Ferma motore WASAPI
11. Rilascia canali audio
12. Rilascia worker di decodifica
13. Rilascia risorse GPU (pool FBO, texture, cache shader)
14. Rilascia contesti FFmpeg
15. Distruggi Application
```

---

## Limitazioni Note

| Area | Limitazione | Stato |
|---|---|---|
| GPU | Richiede OpenGL 3.3+, nessun percorso Vulkan/Metal ancora | Aperto |
| Audio | Solo WASAPI (no ASIO, CoreAudio, ALSA) | Aperto |
| NDI | Richiede NDI SDK runtime installato separatamente | Di progetto |
| DeckLink | Solo Windows (Blackmagic Desktop Video) | Aperto |
| AJA | Solo Windows (NTV2 SDK) | Aperto |
| Remote | Richiede Qt6::WebSockets — disabilitato senza | Di progetto |
| HDR | Nessun passthrough metadati HDR al display ancora | Aperto |
| Streaming | Solo RTMP/SRT — no HLS, DASH | Aperto |
| 8K | Sperimentale — richiede RTX 4090+ | Aperto |
