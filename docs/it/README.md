# LEDWall Pro Mixer

**Mixer Video Professionale per LED Wall, Installazioni Multi-Schermo & Broadcast**

Versione **3.0.0** · Windows 10/11 · Qt 6.6 · OpenGL 3.3+ · FFmpeg 8.0

---

## Funzionalità

### Mixing Video
- **8 Sorgenti di Input** — file video, immagini, cattura live (USB/PCIe), NDI, generatori colore, pattern di test, file audio
- **Gestione Scene** — scene illimitate con compositing multi-livello, z-order, opacità e **18 modalità di fusione** (Normal → Maschera Luminanza)
- **Transizioni** — 14 tipi con accelerazione GPU: Dissolve, Wipe ×5, Slide ×4, Push ×2, Zoom ×2, Stinger
- **Preview / Program** — bus PVW e PGM indipendenti con Cut istantaneo o transizione Auto temporizzata
- **T-Bar** — controllo manuale della transizione tramite hardware o fader MIDI
- **USK / DSK** — bus Upstream e Downstream keyer per grafica sovrapposta

### Output
- **Output a Schermo Intero** — fino a 8 finestre di output indipendenti su monitor separati
- **Multi-View** — griglia configurabile (2×2 / 3×3 / 4×4 / personalizzata) con bordi tally e etichette
- **Mappatura LED Wall** — risoluzione e rapporto d'aspetto personalizzato per output, letterbox/pillarbox, compensazione cornice
- **Output NDI** — output video di rete per ricevitori compatibili NDI
- **I/O Professionale** — supporto Blackmagic DeckLink (UYVY/V210, SDI/HDMI) e AJA NTV2
- **Webcam Virtuale** — espone l'output Program come dispositivo fotocamera di sistema (Zoom, Teams, OBS)
- **Streaming SRT** — modalità Caller/Listener/Rendezvous con passphrase e impostazioni di latenza

### Audio
- **Motore WASAPI** — audio a bassa latenza event-driven con volume, pan, mute, solo e VU meter per canale
- **Audio Segue Video (AFV)** — routing audio automatico basato sulla scena PGM attiva
- **Sincronizzazione A/V** — correzione del drift con sincronizzazione frame-accurate
- **Effetti Audio DSP** — EQ parametrico per canale (8 bande), compressore (soft-knee), limiter (brickwall), delay

### Registrazione & Streaming
- **Registrazione** — H.264, H.265, NVENC encoding hardware via FFmpeg
- **Streaming** — protocolli RTMP e SRT
- **Simultaneo** — registrazione e streaming funzionano indipendentemente

### Effetti
- **Color Grading** — controlli Lift / Gamma / Gain
- **3D LUT** — supporto file .cube e .3dl
- **Chroma Key** — rimozione green/blue screen con accelerazione GPU
- **Sfocatura / Nitidezza** — sfocatura gaussiana con raggio configurabile
- **Effetti Utility** — ritaglio, bordo, ombra, deinterlaccia, motion blur
- **Maschera / Stencil** — livelli maschera alpha e luminanza
- **Catene di Effetti** — più effetti impilabili per livello

### Pipeline 10-bit / HDR (v3.0.0)
- **Rendering HDR** — FBO GL_RGBA16F per precisione 10/16-bit
- **Funzioni di Trasferimento** — PQ (ST 2084), HLG, Lineare, sRGB
- **Gamut Ampio** — spazi colore BT.2020 e DCI-P3
- **Tone Mapping** — Reinhard Extended, ACES Filmic, Hable (Uncharted 2)

### Controllo Remoto (v3.0.0)
- **API WebSocket** (porta 9800) — controllo in tempo reale JSON-RPC con broadcast eventi
- **API REST** (porta 9801) — endpoint HTTP con CORS per client browser
- **15 Comandi** — cambio scena, controllo audio, registrazione, streaming

### Superfici di Controllo
- **MIDI** — Akai APC40 / APC Mini con feedback LED, MIDI Learn, mappatura fader
- **Stream Deck** — Elgato Stream Deck (tutti e 5 i modelli), immagini pulsanti e luminosità
- **X-Keys** — XK-24, XK-60 con feedback LED retroilluminato
- **ShuttlePRO** — Contour ShuttlePRO v2 jog/shuttle/15 pulsanti
- **Sistema Macro** — sequenze di azioni scriptabili con 20+ comandi instradabili

### Sistema
- **Qualità Adattiva** — ridimensionamento automatico della qualità basato su FPS, VRAM, CPU, temperatura GPU
- **Monitoraggio Termico GPU** — rilevamento temperatura, velocità ventola, throttling basato su NVML
- **Gestore Dipendenze** — installazione/aggiornamento one-click per FFmpeg, driver, codec
- **Internazionalizzazione** — interfaccia in Inglese e Italiano

---

## Requisiti di Sistema

| Componente | Minimo | Consigliato |
|---|---|---|
| **SO** | Windows 10 64-bit | Windows 11 |
| **CPU** | Intel Core i5-12400 / AMD Ryzen 5 5600X | Intel Core i7-13700K / AMD Ryzen 9 7900X |
| **RAM** | 16 GB | 32 GB DDR5 |
| **GPU** | NVIDIA GTX 1660 (6 GB, OpenGL 3.3) | NVIDIA RTX 4070 Ti (12 GB+, NVENC) |
| **Archiviazione** | 256 GB SSD | 1 TB NVMe SSD |
| **Display** | 1920×1080 | Configurazione doppio monitor |

---

## Installazione

### Da Installer
1. Scarica `LEDWallProMixer-Setup.exe`
2. Esegui l'installer — VC++ Runtime 2022 è incluso automaticamente
3. Avvia dal Menu Start → **LEDWall Pro Mixer**

### Portatile (Senza Installazione)
1. Scarica il pacchetto ZIP
2. Estrai in qualsiasi cartella
3. Esegui `LEDWallProMixer.exe`

> **Nota**: VC++ Redistributable 2022 deve essere già installato per la versione portatile.

### Opzioni da Riga di Comando
```
LEDWallProMixer.exe [opzioni]
  --debug       Abilita log di debug dettagliati
  --config DIR  Sovrascrive la directory di configurazione
```

---

## Avvio Rapido

### 1. Aggiungi Sorgenti di Input
Apri la pagina laterale **Input** → clicca **+ File**, **+ Cattura**, **+ Colore** o **+ Pattern**.

### 2. Costruisci le Scene
Ogni scena contiene più livelli. Assegna le sorgenti ai livelli, regola posizione, scala, rotazione, ritaglio, opacità e modalità di fusione.

### 3. Imposta Preview e Program
Seleziona una scena nel bus **Preview**. Usa **Cut** (istantaneo) o **Auto** (transizione temporizzata) per mandarla in onda sul bus **Program**.

### 4. Apri Output a Schermo Intero
Vai nella barra laterale **Output** → seleziona un monitor → clicca **Apri**.

### 5. Configura il LED Wall
Apri la pagina laterale **LED Wall** per risoluzione personalizzata, layout pannelli, compensazione cornice e mappatura pixel.

### 6. Registra o Trasmetti
Apri la pagina laterale **Registrazione** → seleziona codec, percorso di output e bitrate → clicca **Avvia Registrazione** o configura RTMP/SRT per lo streaming.

---

## Scorciatoie da Tastiera

| Scorciatoia | Azione |
|---|---|
| `Spazio` | Transizione Cut |
| `Invio` | Transizione Auto |
| `1` – `9` | Seleziona scena Preview |
| `F11` | Attiva/Disattiva output schermo intero |
| `Ctrl+S` | Salva progetto |
| `Ctrl+Z` / `Ctrl+Y` | Annulla / Ripristina |
| `Ctrl+R` | Avvia / Ferma registrazione |

---

## Formati Supportati

### Input Video
MP4, AVI, MKV, MOV, WMV, FLV, WebM, TS, MXF — tutti i formati supportati da FFmpeg.

### Input Immagine
PNG, JPG, BMP, GIF (animato), TIFF, WebP, TGA, SVG, EXR, HDR, ICO — 19 formati.

### Input Audio
MP3, WAV, AAC, FLAC, OGG, OPUS, WMA, AIFF, M4A, AC3, DTS — 18 formati.

### File di Progetto
`.lwpm` — file di progetto JSON contenente scene, livelli, impostazioni, riferimenti media.

---

## Risoluzione Problemi

### L'Applicazione Non Si Avvia
- Assicurati che **VC++ Redistributable 2022** sia installato
- Verifica che la GPU supporti **OpenGL 3.3** o superiore
- Esegui con flag `--debug` per output log dettagliato

### Nessun Video sulla Finestra di Output
- Conferma che una sorgente sia assegnata alla scena Program attiva
- Verifica che il monitor di output sia abilitato nelle impostazioni **Output**
- Aggiorna il driver GPU all'ultima versione

### Audio con Crepitio o Interruzioni
- Aumenta la dimensione del buffer audio nella configurazione
- Chiudi altre applicazioni audio che usano il dispositivo WASAPI

### Controller MIDI Non Rilevato
- Installa i driver MIDI del produttore
- Apri la pagina laterale **MIDI** per verificare la lista dei dispositivi
- Usa la modalità **MIDI Learn** per mappare i controlli interattivamente

---

## Documentazione

| Documento | Destinatari | Descrizione |
|---|---|---|
| [AVVIO_RAPIDO.md](AVVIO_RAPIDO.md) | Sviluppatori | Guida alla configurazione dell'ambiente di sviluppo |
| [ARCHITETTURA.md](ARCHITETTURA.md) | Sviluppatori | Riferimento completo dell'architettura software |
| [GUIDA_PRESTAZIONI.md](GUIDA_PRESTAZIONI.md) | Operatori | Ottimizzazione e tuning delle prestazioni |
| [GUIDA_UTENTE.md](GUIDA_UTENTE.md) | Utenti Finali | Guida completa all'uso |
| [RIFERIMENTO_API.md](RIFERIMENTO_API.md) | Integratori | Documentazione API di controllo remoto |
| [../../CHANGELOG.md](../../CHANGELOG.md) | Tutti | Storico versioni e note di rilascio |
| [../../ROADMAP.md](../../ROADMAP.md) | Tutti | Roadmap di sviluppo |

---

## Licenza

Proprietario — Tutti i diritti riservati.
