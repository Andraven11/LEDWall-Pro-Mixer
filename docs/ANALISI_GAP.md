# LEDWall Pro Mixer — Analisi Gap e Raccomandazioni

> Analisi eseguita: Febbraio 2026 — Codice non modificato (solo analisi)

---

## Obiettivi di Progetto (dall’utente)

- Player per eventi live e LED wall fuori formato
- Mix vMix + Resolume Arena
- **Iper-stabilità** e performance su input/output
- **Auto-ottimizzazione** (CPU, RAM, GPU)
- **Un clic** per aggiornare codec, driver, dipendenze
- **Non rompere hardware**

---

## 1. Gap Rispetto agli Obiettivi

### 1.1 Auto-ottimizzazione configurazioni PC

| Area | Stato attuale | Gap |
|------|----------------|-----|
| **CPU** | `default.json` ha `cpu_thread_count: -1` (auto) | Non è chiaro dove venga usato; FFmpeg thread count dovrebbe derivare da `GPUManager::PerformanceHints::decodeThreads` |
| **RAM** | Nessun budget RAM esplicito | Mancano limiti su buffer frame, texture pool in base a RAM disponibile |
| **GPU** | GPUManager tier system (VRAM-based) | ✅ Tier e PerformanceHints già configurati |
| **Adattamento dinamico** | PerformanceMonitor raccoglie metriche | Non c’è logica che riduca qualità (es. effetti, risoluzione) in base a FPS/VRAM/CPU in tempo reale |

**Raccomandazione:** Introdurre un modulo **AdaptiveQualityController** che reagisca a soglie (FPS < 55, VRAM > 85%) riducendo progressivamente effetti, texture quality o frame queue.

---

### 1.2 Aggiornamento codec/driver con un clic

| Componente | Stato | Gap |
|------------|-------|-----|
| **DependencyManager** | ✅ Implementato | Pagina System (sidebar 12) con scan, download, install |
| **dependencies.json** | ✅ 8 entry (NDI, DeckLink, VC++, FFmpeg, CUDA, AJA, Stream Deck, self-update) | SHA256 vuoti → nessuna verifica integrità download |
| **Driver GPU** | Non incluso | Nessun entry per driver NVIDIA/AMD/Intel |
| **FFmpeg** | URL GitHub releases | FFmpeg non si installa “con un clic” (ZIP, estrazione manuale) |

**Raccomandazione:**
- Aggiungere entry per **driver GPU** (NVIDIA GeForce/Quadro, AMD, Intel) con link ufficiali
- Popolare `sha256` dove possibile per verifica download
- Considerare script/installer per FFmpeg (es. estrazione in `third_party/ffmpeg/`)

---

### 1.3 Non rompere hardware

| Area | Stato | Gap |
|------|-------|-----|
| **PerformanceMonitor** | Soglie CPU, RAM, VRAM, FPS | ✅ |
| **GPU temperatura** | NON monitorata | Mancano: NVML (NVIDIA), AMD/Intel equivalenti per lettura temp |
| **Power limit** | `default.json` ha `power_limit_watts: 0` | Nessuna implementazione effettiva di limitazione |
| **Thermal throttle** | Non presente | Nessuna riduzione automatica carico in caso di surriscaldamento |

**Raccomandazione:** Aggiungere lettura ** temperatura GPU** (NVML su Windows) e logica di **thermal throttle** (ridurre decode threads, quality) quando temp > 80°C.

---

### 1.4 Iper-stabilità input/output

| Area | Stato | Gap |
|------|-------|-----|
| **ErrorRecoveryManager** | ✅ Fallback HW→SW, retry, recovery | Copre GPU, Decoder, Display, AI, Audio, Recording |
| **Capture timeout** | ROADMAP v2.1 | `av_read_frame()` può bloccare il decode thread su device hung |
| **OutputRouter::target()** | ROADMAP v2.1 | Ritorna raw pointer; rischio dangling dopo `removeTarget()` |
| **NDI** | NDI lib dynamic | Timeout su receive; reconnect automatico |

**Raccomandazione:** Dare priorità a **Capture device watchdog** (timeout su `av_read_frame`) e a **OutputRouter** con `shared_ptr` o scoped accessor.

---

## 2. Gap nella Documentazione

| Documento | Gap |
|-----------|-----|
| **README** | Versione dice 2.0.0; CMakeLists.txt e installer dicono 1.0.0 — incoerenza |
| **ARCHITECTURE** | `SystemInfo` ha solo `logSystemSummary()` — API molto limitata |
| **PERFORMANCE_GUIDE** | Molte sezioni [PLANNED] — BoundedQueue, PBO, Frame dropping non implementate |
| **dependencies.json** | Manca descrizione struttura per nuovi entry |

**Raccomandazione:** Unificare la versione (2.0.0 vs 1.0.0) e aggiornare PERFORMANCE_GUIDE con stato reale (implementato vs planned).

---

## 3. Gap Architetturali (da ROADMAP)

| Priorità | Elemento | Impatto |
|----------|----------|---------|
| Alta | Undo system — ID-based lookup | Evita use-after-free su layer delete + undo |
| Alta | Ping-pong FBO per blend | Riduce stall GPU ~40% |
| Media | PBO async texture upload | Overlap upload con decode |
| Media | Single-context render loop | Meno context switch per tick |
| Media | Frame pool per recording | Evita alloc nel render path |

---

## 4. Configurazione e Coerenza

| File | Considerazione |
|------|----------------|
| **config/default.json** | `application.version` = 1.0.0; `max_input_sources` = 32; README dice 8 input — verificare limite effettivo |
| **config/dependencies.json** | `app_self_update.minVersion` = 1.17.0 — probabilmente obsoleto |

---

## 5. Riepilogo Priorità Implementazione

1. **Alta:** Capture device watchdog, OutputRouter lifetime, thermal monitoring (o almeno alert)
2. **Media:** Adaptive quality controller, SHA256 per dependencies, FFmpeg one-click
3. **Bassa:** Documentazione versioni, PERFORMANCE_GUIDE vs codice reale

---

## 6. File Coinvolti (per interventi futuri)

| Modulo | File principali |
|--------|------------------|
| Performance | `performance_monitor.cpp`, `gpu_manager.cpp` |
| Dependencies | `dependency_manager.cpp`, `config/dependencies.json` |
| Capture | `capture_device_source.cpp`, `video_decoder.cpp` |
| Output | `output_router.cpp`, `output_target.h` |
| Config | `config/default.json`, `CMakeLists.txt` |

---

*Nessuna modifica al codice è stata effettuata in questa analisi.*
