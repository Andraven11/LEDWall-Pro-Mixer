# Avvio Rapido — Guida Sviluppatori

**LEDWall Pro Mixer v3.0.0** · Configurazione Ambiente di Build e Sviluppo

---

## Prerequisiti

| Strumento | Versione | Download |
|---|---|---|
| **Visual Studio 2022 Build Tools** | 17.x (MSVC v19.40+) | [visualstudio.microsoft.com](https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio-2022) |
| **CMake** | 3.25+ | [cmake.org](https://cmake.org/download/) |
| **Ninja** | 1.11+ | [github.com/ninja-build/ninja](https://github.com/nicoretti/ninja/releases) |
| **Qt** | 6.6.0 (msvc2019_64) | [qt.io](https://www.qt.io/download-qt-installer) |
| **FFmpeg** | 8.0 (shared GPL) | incluso in `third_party/ffmpeg/` |

### Moduli Qt Richiesti
Core, Gui, Widgets, OpenGL, OpenGLWidgets, Multimedia, Network, Svg, LinguistTools

### Moduli Qt Opzionali
- `Qt6::WebSockets` — abilita l'API di Controllo Remoto (server WebSocket + REST)

---

## Configurazione Ambiente

### 1. Clona il Repository
```bash
git clone <repo-url> "R-Video Player"
cd "R-Video Player"
```

### 2. Verifica l'Installazione Qt
Assicurati che Qt 6.6.0 sia installato in `C:/Qt/6.6.0/msvc2019_64` (o aggiorna il percorso nel comando di build).

### 3. Verifica FFmpeg
Le librerie condivise FFmpeg sono incluse in `third_party/ffmpeg/ffmpeg-master-latest-win64-gpl-shared/`.

---

## Compilazione

### Configura
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DENABLE_FFMPEG=ON -DCMAKE_PREFIX_PATH=C:/Qt/6.6.0/msvc2019_64
```

### Compila (Debug)
```bash
cmake --build build --config Debug --parallel 8
```

### Compila (Release)
```bash
cmake -B build_release -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_FFMPEG=ON -DCMAKE_PREFIX_PATH=C:/Qt/6.6.0/msvc2019_64
cmake --build build_release --config Release --parallel 8
```

> **Nota**: Su Windows, esegui questi comandi in un **Developer Command Prompt** o dopo aver chiamato `vcvarsall.bat x64`.

---

## Esecuzione

```bash
./build/LEDWallProMixer.exe --debug
```

Opzioni da riga di comando:
| Flag | Descrizione |
|---|---|
| `--debug` | Abilita log di debug dettagliati sulla console |
| `--config DIR` | Sovrascrive il percorso della directory di configurazione |

---

## Esecuzione Test

```bash
cd build
ctest --output-on-failure --timeout 30
```

Risultato atteso: **192 test, 0 fallimenti**.

Suite di test:
| Suite | Test | Copertura |
|---|---|---|
| `core/test_core` | 30 | Configurazione, contatore FPS, timecode, macchina a stati, versioning |
| `gpu/test_gpu` | 20 | Shader, FBO, upload texture, cache shader, conversione formato |
| `video/test_video` | 18 | Sorgente media, generatore colore, pattern di test, gestore input |
| `display/test_display` | 12 | Finestra output, multi-view, mappatura pannelli LED |
| `audio/test_audio` | 22 | Motore WASAPI, mixer, routing canali, VU metering |
| `audio/test_audio_effects` | 27 | EQ, compressore, limiter, delay, catena effetti |
| `effects/test_effects` | 15 | Color grading, LUT, chroma key, sfocatura/nitidezza |
| `compositing/test_compositing` | 16 | Fusione livelli, gestione scene, motore transizioni |
| `compositing/test_hdr_pipeline` | 15 | Formato HDR, clamping, define shader, serializzazione |
| `animation/test_animation` | 8 | Keyframe, easing, timeline |
| `recording/test_recording` | 5 | Sessione encoder, output SRT |
| `remote/test_remote_control` | 4 | Costruzione, serializzazione, null-safety (condizionale) |

---

## Struttura del Progetto

```
src/
├── main.cpp              Punto di ingresso dell'applicazione
├── application.h/.cpp    Cablaggio applicazione e ciclo di vita
├── core/                 Configurazione, macchina a stati, FPS, timecode, versioning
├── gpu/                  Astrazione OpenGL: shader, FBO, texture
├── video/                Sorgenti media, decodifica, gestione input
├── display/              Finestre output, multi-view, mappatura LED
├── audio/                Motore WASAPI, mixer, canali, effetti DSP
├── effects/              Post-processing: LUT, chroma key, sfocatura, grading
├── compositing/          Grafo scene, livelli, transizioni, MixBus, pipeline HDR
├── animation/            Motore keyframe, funzioni di easing, timeline
├── recording/            Encoding FFmpeg, streaming SRT/RTMP
├── remote/               Server WebSocket + REST per controllo remoto (condizionale)
├── ai/                   Rilevamento scene assistito da AI
├── ui/                   Widget Qt, toolbar, pagine laterali, dialoghi
└── shaders/              Shader GLSL vertex/fragment, trasferimento/tonemap HDR
```

---

## File di Configurazione

| File | Scopo |
|---|---|
| `config/default.json` | Impostazioni predefinite distribuite con l'applicazione |
| `config/debug.json` | Sovrascritture modalità debug |
| `config/dependencies.json` | Requisiti versione dipendenze esterne |
| `config/midi_profiles/` | Profili di mappatura controller MIDI |

La configurazione runtime è salvata in `%APPDATA%/LEDWallProMixer/`.

---

## Task VS Code

| Task | Descrizione |
|---|---|
| **CMake Configure** | Esegui configurazione CMake |
| **CMake Build Debug** | Compila configurazione debug (task build predefinito) |
| **CMake Build Release** | Compila configurazione release |
| **Clean Build** | Rimuovi directory di build |
| **Run Application** | Compila e avvia con --debug |
| **Format Code** | Esegui clang-format su tutti i file sorgente |

---

## Risoluzione Problemi

### Qt Non Trovato
```
Could not find a package configuration file provided by "Qt6"
```
→ Verifica che `CMAKE_PREFIX_PATH` punti alla tua installazione Qt (es. `C:/Qt/6.6.0/msvc2019_64`).

### Ninja Non Trovato
```
CMake Error: CMake was unable to find a build program corresponding to "Ninja".
```
→ Installa Ninja e assicurati che sia nel PATH di sistema.

### Errori OpenGL a Runtime
→ Aggiorna il driver GPU all'ultima versione. LEDWall Pro Mixer richiede **OpenGL 3.3** o superiore.

### Modulo WebSocket Non Trovato
```
Could NOT find a suitable Qt6 component: WebSockets
```
→ L'API di Controllo Remoto verrà disabilitata automaticamente. Installa `Qt6::WebSockets` tramite Qt Maintenance Tool per abilitarla.

### Fallimenti nei Test
→ Assicurati che il modulo `Qt6::Test` sia installato. Esegui `ctest --output-on-failure` per output dettagliato degli errori.
