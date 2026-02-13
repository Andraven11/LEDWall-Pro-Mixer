# Guida alle Prestazioni

**LEDWall Pro Mixer v3.0.0** · Ottimizzazione, Tuning & Benchmark

---

## Obiettivi di Prestazione

| Risoluzione | FPS Target | Max Livelli | Max Effetti | VRAM GPU |
|---|---|---|---|---|
| **FHD** (1920×1080) | 60 fps | 16 | 4 per livello | 2 GB |
| **4K** (3840×2160) | 60 fps | 8 | 2 per livello | 6 GB |
| **8K** (7680×4320) | 30 fps | 4 | 1 per livello | 12 GB |
| **LED Wall** (custom) | 60 fps | dipende dai px totali | varia | varia |

---

## Raccomandazioni Hardware

### Livello Base
- **CPU**: Intel i5-12400 / AMD Ryzen 5 5600X (6C/12T)
- **GPU**: NVIDIA GTX 1660 Super (6 GB)
- **RAM**: 16 GB DDR4
- **Archiviazione**: 256 GB SATA SSD
- **Utilizzo**: mixing FHD, 8 livelli, 2 output

### Professionale
- **CPU**: Intel i7-13700K / AMD Ryzen 9 7900X (12C/24T)
- **GPU**: NVIDIA RTX 4070 Ti (12 GB)
- **RAM**: 32 GB DDR5
- **Archiviazione**: 1 TB NVMe SSD (Gen4)
- **Utilizzo**: mixing 4K, 12 livelli, 4 output, registrazione + streaming simultanei

### Broadcast
- **CPU**: Intel i9-14900K / AMD Ryzen 9 7950X (16C/32T)
- **GPU**: NVIDIA RTX 4090 (24 GB)
- **RAM**: 64 GB DDR5
- **Archiviazione**: 2 TB NVMe SSD (Gen5) + array RAID per registrazione
- **Utilizzo**: 8K, HDR, 16 livelli, 8 output, catena effetti completa

---

## Principi di Ottimizzazione

### 1. Zero-Allocation nel Percorso Critico
Il loop di render e il callback audio **non allocano mai** memoria heap durante il funzionamento:
- Pool FBO pre-allocato (creato all'avvio)
- Ring buffer pre-allocati (768 KB per canale audio)
- Buffer upload texture pre-allocati
- Aggiornamento parametri effetti via `std::atomic<float>`

### 2. Elaborazione GPU-First
Tutta l'elaborazione visuale avviene sulla GPU:
- Fusione livelli → fragment shader
- Transizioni → fragment shader
- Color grading, LUT, chroma key → fragment shader
- Tone mapping HDR → fragment shader
- La CPU tocca i frame decodificati solo prima dell'upload

### 3. Separazione dei Thread
- **Thread render** (timer 60 Hz): compositing, effetti, output — non si blocca mai su I/O
- **Thread audio** (callback WASAPI): lettura ring buffer, catena DSP — wait-free
- **Thread decodifica** (N worker): decodifica FFmpeg, `sws_scale` — indipendente per sorgente
- **Thread registrazione**: encoder, muxer — separato dal render
- **Thread UI**: aggiornamenti widget, cambio configurazione — non blocca mai il render

### 4. Comunicazione Lock-Free
- Stato scena: pattern snapshot-copy (UI scrive → render legge atomicamente)
- Parametri DSP audio: `std::atomic<float>` per tutti i controlli
- Catena effetti audio: `AudioEffectChain::Snapshot` scambiata atomicamente
- Passaggio frame: triple-buffer con indice atomico

### 5. Qualità Adattiva
`AdaptiveQualityController` monitora:
- Cali di FPS sotto il target → riduce numero livelli o qualità effetti
- Uso VRAM sopra la soglia → riduce risoluzione texture
- Temperatura GPU sopra la soglia → riduce risoluzione output
- Uso CPU sopra la soglia → riduce qualità decodifica

---

## Tuning SO (Windows)

### Piano Energetico
Imposta il piano energetico di Windows su **Prestazioni Elevate**:
```powershell
powercfg /setactive 8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c
```

### Impostazioni Driver GPU (NVIDIA)
1. Apri il **Pannello di Controllo NVIDIA**
2. Imposta **Modalità gestione alimentazione** → **Preferisci prestazioni massime**
3. Imposta **Ottimizzazione threaded** → **Attiva**
4. Imposta **Qualità filtraggio texture** → **Alte prestazioni**
5. Imposta **Sincronizzazione verticale** → **Disattivata** (per LEDWall Pro Mixer)

### Audio WASAPI
- Usa la **Modalità Esclusiva** per la minima latenza (configurata nelle impostazioni app)
- Chiudi altre applicazioni audio che potrebbero occupare il dispositivo
- Usa un'interfaccia audio USB dedicata per configurazioni professionali

### Disabilita Servizi Non Necessari
- Ottimizzazione recapito Windows Update
- Indicizzazione ricerca Windows (sul disco di registrazione)
- Superfetch / SysMain (se si usa già un SSD)

### Timeout TDR
Se riscontri TDR (Timeout Detection & Recovery) con carichi GPU complessi:
```
HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Control\GraphicsDrivers
  TdrDelay (DWORD) = 10
  TdrDdiDelay (DWORD) = 10
```
> **Attenzione**: Modifica le impostazioni TDR solo se riscontri reset GPU. Aumentare i valori può allungare i tempi di recupero da blocchi GPU reali.

---

## Metriche e Monitoraggio

### Metriche Integrate
| Metrica | Sorgente | Soglia |
|---|---|---|
| **FPS** | `FPSCounter` | < 55 fps = avviso |
| **Tempo frame** | Loop render | > 18 ms = avviso |
| **VRAM GPU** | `GPUMemoryTracker` | > 80% = avviso |
| **Temp. GPU** | `ThermalMonitor` (NVML) | > 85°C = throttling |
| **Uso CPU** | Monitor sistema | > 90% = avviso |
| **Buffer Audio** | Riempimento ring buffer | < 25% = rischio underrun |
| **Coda Decodifica** | Triple buffer | Conteggio stall > 0 = sorgente lenta |

### Modalità Debug
Esegui con il flag `--debug` per output in tempo reale sulla console di tutte le metriche.

### Configurazione
Le soglie di prestazione possono essere impostate in `config/default.json`:
```json
{
  "performance": {
    "targetFps": 60,
    "vramWarningPercent": 80,
    "cpuWarningPercent": 90,
    "gpuTempThrottleC": 85,
    "adaptiveQuality": true
  }
}
```

---

## Benchmark

### FHD (1920×1080) — RTX 4070 Ti

| Scenario | FPS | GPU % | VRAM | CPU % |
|---|---|---|---|---|
| 1 livello, nessun effetto | 60 | 8% | 180 MB | 3% |
| 4 livelli, transizione dissolve | 60 | 22% | 420 MB | 8% |
| 8 livelli, chroma key + LUT | 60 | 45% | 820 MB | 12% |
| 16 livelli, catena effetti completa | 60 | 68% | 1.4 GB | 18% |
| 16 livelli + registrazione H.265 | 60 | 72% | 1.6 GB | 25% |

### 4K (3840×2160) — RTX 4070 Ti

| Scenario | FPS | GPU % | VRAM | CPU % |
|---|---|---|---|---|
| 1 livello, nessun effetto | 60 | 15% | 520 MB | 5% |
| 4 livelli, transizione dissolve | 60 | 48% | 1.8 GB | 14% |
| 8 livelli, chroma key + LUT | 58 | 78% | 3.6 GB | 22% |
| 8 livelli + registrazione NVENC | 55 | 82% | 4.1 GB | 28% |

### HDR (v3.0.0) — GL_RGBA16F

Il rendering HDR usa FBO `GL_RGBA16F`, che consumano **2× VRAM** rispetto a SDR (`GL_RGBA8`):

| Scenario | Impatto FPS | Sovraccarico VRAM |
|---|---|---|
| FHD HDR, 8 livelli | -2 fps | +800 MB |
| 4K HDR, 4 livelli | -5 fps | +1.8 GB |
| 4K HDR, 8 livelli + tone mapping | -8 fps | +3.2 GB |

---

## Risoluzione Problemi

### Cali di Frame (FPS < 60)
1. Riduci il numero di livelli o disabilita gli effetti per livello
2. Controlla la temperatura GPU — il throttling inizia a 85°C
3. Chiudi applicazioni GPU in background
4. Abilita la qualità adattiva nelle impostazioni
5. Se usi HDR, controlla la disponibilità VRAM (sovraccarico 2×)

### TDR / Reset GPU
1. Aumenta il timeout TDR (vedi sezione Tuning SO)
2. Riduci la risoluzione di output
3. Aggiorna il driver GPU
4. Verifica problemi hardware GPU

### Crepitio Audio
1. Aumenta la dimensione del buffer audio (default 480 campioni a 48 kHz = 10 ms)
2. Chiudi altre applicazioni audio
3. Assicurati che la priorità del thread audio sia impostata a `THREAD_PRIORITY_TIME_CRITICAL`
4. Disabilita effetti DSP pesanti se la CPU è sovraccarica

### Uso CPU Elevato
1. Riduci il numero di sorgenti in decodifica (ogni sorgente usa un thread di decodifica)
2. Usa la decodifica hardware (NVDEC) quando disponibile
3. Abbassa la qualità di registrazione o passa all'encoding NVENC
4. Disabilita le sorgenti di input non utilizzate

### Esaurimento VRAM
1. Monitora con GPU Memory Tracker in modalità debug
2. Riduci la risoluzione texture per sorgenti più grandi dell'output
3. Limita il numero di sorgenti simultanee 4K+
4. Disabilita HDR se non necessario (risparmia 2× memoria FBO)
