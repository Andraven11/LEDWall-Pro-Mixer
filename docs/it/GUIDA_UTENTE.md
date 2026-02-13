# Guida Utente

**LEDWall Pro Mixer v3.0.0** · Manuale Completo per l'Utente Finale

---

## Indice

1. [Per Iniziare](#per-iniziare)
2. [Panoramica dell'Interfaccia](#panoramica-dellinterfaccia)
3. [Sorgenti di Input](#sorgenti-di-input)
4. [Scene e Livelli](#scene-e-livelli)
5. [Preview e Program](#preview-e-program)
6. [Transizioni](#transizioni)
7. [Effetti](#effetti)
8. [Mixing Audio](#mixing-audio)
9. [Output](#output)
10. [Configurazione LED Wall](#configurazione-led-wall)
11. [Registrazione e Streaming](#registrazione-e-streaming)
12. [Superfici di Controllo](#superfici-di-controllo)
13. [Controllo Remoto](#controllo-remoto)
14. [Modalità HDR](#modalità-hdr)
15. [Scorciatoie da Tastiera](#scorciatoie-da-tastiera)
16. [Risoluzione Problemi](#risoluzione-problemi)

---

## Per Iniziare

### Primo Avvio
1. Avvia **LEDWall Pro Mixer** dal Menu Start o esegui `LEDWallProMixer.exe`
2. L'applicazione si apre con un progetto predefinito contenente una scena vuota
3. Aggiungi sorgenti di input, costruisci le scene e apri le finestre di output

### Flusso di Lavoro Principale
```
Aggiungi Sorgenti → Costruisci Scene → Preview → Cut/Auto → Program → Output
```

---

## Panoramica dell'Interfaccia

### Layout Finestra Principale
```
┌──────────────────────────────────────────────────────┐
│  Barra Strumenti                                      │
├────────────┬─────────────────────────┬───────────────┤
│            │                         │               │
│  Pagine    │     Monitor             │   Pannello    │
│  Laterali  │     Preview / Program   │   Proprietà   │
│  (18 tab)  │                         │               │
│            ├─────────────────────────┤               │
│            │  Lista Scene / Timeline │               │
├────────────┴─────────────────────────┴───────────────┤
│  Barra di Stato (FPS, timecode, stato registrazione)  │
└──────────────────────────────────────────────────────┘
```

### Pagine Laterali (18)
| Pagina | Funzione |
|---|---|
| **Input** | Gestione sorgenti video/immagine/audio |
| **Scene** | Creazione e organizzazione scene |
| **Livelli** | Stack di livelli con modalità di fusione |
| **Transizioni** | Tipo e durata transizione |
| **Effetti** | Effetti visivi per livello |
| **Audio** | Mixer, canali, VU meter |
| **Audio FX** | Effetti DSP per canale |
| **Output** | Finestre output a schermo intero |
| **LED Wall** | Mappatura e configurazione pannelli |
| **Registrazione** | Impostazioni e controlli registrazione |
| **Streaming** | Impostazioni streaming RTMP/SRT |
| **NDI** | Configurazione input/output NDI |
| **MIDI** | Mappatura controller MIDI |
| **Stream Deck** | Pulsanti Elgato Stream Deck |
| **Macro** | Editor e lista macro |
| **Impostazioni** | Preferenze applicazione |
| **Prestazioni** | Metriche e monitoraggio in tempo reale |
| **Info** | Informazioni versione e licenze |

---

## Sorgenti di Input

### Aggiungere Sorgenti
1. Vai alla pagina laterale **Input**
2. Clicca uno dei pulsanti **Aggiungi**:

| Pulsante | Tipo Sorgente | Descrizione |
|---|---|---|
| **+ File** | File video / immagine / audio | Apre il selettore file |
| **+ Cattura** | Dispositivo cattura USB / PCIe | Webcam, schede di cattura |
| **+ NDI** | Video NDI di rete | Scopre sorgenti NDI nella rete |
| **+ Colore** | Generatore colore solido | Seleziona qualsiasi colore RGBA |
| **+ Pattern** | Generatore pattern di test | Barre, griglia, gradiente, scacchiera |

### Proprietà Sorgente
- **Nome** — etichetta personalizzata per la sorgente
- **Risoluzione** — risoluzione nativa o sovrascritta
- **Frame Rate** — abbina alla sorgente o forza il target
- **Alpha** — abilita canale alpha (per immagini con trasparenza)
- **Loop** — riproduzione ciclica automatica dei file video

---

## Scene e Livelli

### Creare una Scena
1. Vai nella barra laterale **Scene** → clicca **+ Nuova Scena**
2. Assegna un nome alla scena
3. Aggiungi livelli e assegna sorgenti

### Proprietà del Livello
| Proprietà | Descrizione |
|---|---|
| **Sorgente** | Sorgente di input assegnata |
| **Posizione** | Coordinate X, Y (pixel) |
| **Dimensione** | Larghezza, Altezza (pixel o %) |
| **Rotazione** | Rotazione 0–360° |
| **Opacità** | Trasparenza 0–100% |
| **Modalità Fusione** | Una delle 18 modalità di fusione |
| **Z-Order** | Ordine di sovrapposizione livelli (basso→alto) |
| **Visibile** | Interruttore mostra/nascondi |
| **Bloccato** | Previene modifiche accidentali |

### Modalità di Fusione
Normal, Multiply, Screen, Overlay, Darken, Lighten, Color Dodge, Color Burn, Hard Light, Soft Light, Difference, Exclusion, Hue, Saturation, Color, Luminosity, Mask Alpha, Mask Luminance.

---

## Preview e Program

### Architettura a Due Bus
- **Preview (PVW)** — la prossima scena da mandare in onda, visibile sul monitor preview
- **Program (PGM)** — la scena attualmente in onda, inviata a tutti gli output

### Commutazione
- **Cut** — commutazione istantanea (PVW diventa PGM)
- **Auto** — transizione temporizzata usando l'effetto transizione selezionato
- **T-Bar** — transizione manuale controllata da fader hardware o MIDI

---

## Transizioni

### Transizioni Disponibili (14)
| Tipo | Varianti |
|---|---|
| **Dissolve** | Dissolvenza incrociata |
| **Wipe** | Sinistra, Destra, Alto, Basso, Diagonale |
| **Slide** | Sinistra, Destra, Alto, Basso |
| **Push** | Orizzontale, Verticale |
| **Zoom** | Ingresso, Uscita |
| **Stinger** | Animazione overlay personalizzata |

### Impostazioni
- **Durata** — 0.1s a 5.0s
- **Easing** — Lineare, Ease In, Ease Out, Ease In-Out
- **Sorgente Stinger** — file video con canale alpha

---

## Effetti

### Effetti per Livello
Applica effetti a singoli livelli dalla barra laterale **Effetti**:

| Effetto | Parametri |
|---|---|
| **Color Grading** | Lift, Gamma, Gain (per canale RGB) |
| **3D LUT** | Carica file .cube o .3dl |
| **Chroma Key** | Colore chiave, tolleranza, morbidezza, soppressione spill |
| **Sfocatura** | Raggio gaussiano (0–50 px) |
| **Nitidezza** | Forza (0–200%) |
| **Ritaglio** | Sinistra, Destra, Alto, Basso (pixel o %) |
| **Bordo** | Larghezza, colore, raggio angoli |
| **Deinterlaccia** | Bob, Weave, Field-adaptive |
| **Motion Blur** | Forza, angolo |
| **Maschera** | Maschera alpha o luminanza da un'altra sorgente |

### Catene di Effetti
Più effetti possono essere impilati su un singolo livello. Trascina per riordinare.

---

## Mixing Audio

### Panoramica Mixer
Ogni sorgente di input con audio crea un **Canale Audio** nel mixer.

| Controllo | Funzione |
|---|---|
| **Fader Volume** | Volume canale (–∞ a +12 dB) |
| **Pan** | Pan sinistra/destra (–100 a +100) |
| **Mute** | Silenzia il canale |
| **Solo** | Isola il canale (silenzia tutti gli altri) |
| **AFV** | Audio Segue Video — routing auto basato su PGM |

### VU Metering
Indicatori peak e RMS in tempo reale per ogni canale e il bus master.

### Effetti Audio (v3.0.0)
Apri la pagina laterale **Audio FX** per DSP per canale:

| Effetto | Descrizione |
|---|---|
| **EQ Parametrico** | EQ a 8 bande con 5 tipi di filtro (Peaking, Low/High Shelf, Low/High Pass) |
| **Compressore** | Controllo della dinamica con soft-knee, attacco/rilascio, makeup gain |
| **Limiter** | Limiter brickwall per prevenire il clipping |
| **Delay** | Effetto eco/delay con feedback e mix wet/dry |

Ordine di processamento: **EQ → Compressore → Limiter → Delay → Volume/Pan → Mix**

---

## Output

### Output a Schermo Intero
1. Vai nella barra laterale **Output**
2. Seleziona un monitor collegato dal menu a discesa
3. Clicca **Apri** per mostrare l'output Program a schermo intero
4. Fino a 8 output a schermo intero simultanei

### Multi-View
Mostra più viste Preview/Program/sorgente su un singolo monitor:
- Layout griglia: 2×2, 3×3, 4×4, personalizzato
- Bordi tally (rosso = Program, verde = Preview)
- Etichette sorgente

### Webcam Virtuale
Espone il bus Program come dispositivo webcam virtuale per l'uso in Zoom, Teams, OBS, ecc.

### Output NDI
Invia il bus Program come sorgente NDI sulla rete locale.

---

## Configurazione LED Wall

### Mappatura Pannelli
1. Apri la barra laterale **LED Wall**
2. Imposta la risoluzione di output personalizzata (es. 960×320 per un array specifico di pannelli LED)
3. Configura la compensazione cornice
4. Mappa le regioni pixel ai pannelli fisici
5. Imposta la modalità letterbox/pillarbox

### Impostazioni Avanzate
- **Mappatura Pixel** — file di mappatura coordinate pixel personalizzato
- **Calibrazione Colore** — temperatura colore e gamma per pannello
- **Modalità Test** — mostra pattern di test sul LED wall per l'allineamento

---

## Registrazione e Streaming

### Registrazione
1. Apri la barra laterale **Registrazione**
2. Seleziona il codec di output:
   - **H.264** (`libx264`) — codifica CPU, compatibilità universale
   - **H.265** (`libx265`) — codifica CPU, migliore compressione
   - **NVENC H.264/H.265** — codifica hardware GPU NVIDIA (consigliato)
3. Imposta bitrate (5–100 Mbps), percorso output e template nome file
4. Clicca **Avvia Registrazione**

### Streaming
1. Apri la barra laterale **Streaming**
2. Configura il protocollo:
   - **RTMP** — inserisci URL server e chiave stream
   - **SRT** — configura modalità caller/listener, porta, passphrase, latenza
3. Clicca **Avvia Streaming**

> Registrazione e streaming possono funzionare simultaneamente e indipendentemente.

---

## Superfici di Controllo

### Controller MIDI
Dispositivi supportati:
- **Akai APC40 / APC Mini** — fader, pulsanti, feedback LED
- Qualsiasi controller MIDI generico tramite modalità **MIDI Learn**

#### MIDI Learn
1. Apri barra laterale **MIDI** → abilita **MIDI Learn**
2. Muovi un controllo sul tuo dispositivo MIDI
3. Clicca la funzione che vuoi assegnare nel software
4. La mappatura viene salvata automaticamente

### Stream Deck
- **Elgato Stream Deck** (tutti e 5 i modelli)
- Rilevamento automatico via USB
- Immagini e etichette personalizzate per i pulsanti
- Controllo luminosità

### Altri Dispositivi
- **X-Keys** XK-24, XK-60 — pulsanti programmabili con feedback LED
- **Contour ShuttlePRO v2** — rotella jog, anello shuttle, 15 pulsanti programmabili

---

## Controllo Remoto

### Panoramica (v3.0.0)
Applicazioni esterne possono controllare LEDWall Pro Mixer attraverso la rete:
- **WebSocket** sulla porta **9800** — controllo bidirezionale in tempo reale
- **API REST** sulla porta **9801** — richieste HTTP con risposte JSON

### Casi d'Uso
- App companion mobile su tablet
- Integrazione Bitfocus Companion
- Pannelli di controllo web personalizzati
- Script di automazione

> Vedi [RIFERIMENTO_API.md](RIFERIMENTO_API.md) per la documentazione completa del protocollo.

---

## Modalità HDR

### Abilitare HDR (v3.0.0)
1. Apri barra laterale **Impostazioni** → sezione **HDR**
2. Attiva **Abilita Rendering HDR**
3. Seleziona funzione di trasferimento: **PQ (ST 2084)**, HLG, Lineare o sRGB
4. Seleziona gamut colore: **BT.2020**, DCI-P3 o BT.709
5. Imposta luminanza massima display (100–10.000 nit)

### Tone Mapping
Per l'output di contenuti HDR su display SDR, un operatore di tone mapping converte:
- **Reinhard Extended** — aspetto naturale, preserva i dettagli delle alte luci
- **ACES Filmic** — look cinematografico, leggera curva a S
- **Hable (Uncharted 2)** — look gaming ad alto contrasto

### Impatto VRAM
La modalità HDR usa framebuffer `GL_RGBA16F`, consumando **2× VRAM** rispetto a SDR. Monitora la memoria GPU nella barra laterale **Prestazioni**.

---

## Scorciatoie da Tastiera

| Scorciatoia | Azione |
|---|---|
| `Spazio` | Transizione Cut |
| `Invio` | Transizione Auto |
| `1`–`9` | Seleziona scena Preview |
| `F11` | Attiva/Disattiva output schermo intero |
| `Ctrl+N` | Nuovo progetto |
| `Ctrl+O` | Apri progetto |
| `Ctrl+S` | Salva progetto |
| `Ctrl+Shift+S` | Salva progetto con nome |
| `Ctrl+Z` | Annulla |
| `Ctrl+Y` | Ripristina |
| `Ctrl+R` | Avvia / Ferma registrazione |
| `Ctrl+T` | Avvia / Ferma streaming |
| `Ctrl+M` | Mute/unmute audio master |
| `Canc` | Rimuovi livello selezionato |
| `Ctrl+D` | Duplica livello selezionato |
| `Ctrl+A` | Seleziona tutti i livelli |
| `Esc` | Deseleziona tutto / Chiudi dialogo |

---

## Risoluzione Problemi

### L'Applicazione Non Si Avvia
- Verifica che **VC++ Redistributable 2022** sia installato
- Conferma che la GPU supporti **OpenGL 3.3** o superiore
- Esegui con `--debug` per output log dettagliato

### Nessun Video sull'Output
- Conferma che una sorgente sia assegnata alla scena Program attiva
- Verifica che il monitor di output sia abilitato nelle impostazioni **Output**
- Aggiorna il driver GPU all'ultima versione

### Problemi Audio
- **Nessun suono**: Controlla la selezione del dispositivo WASAPI in Impostazioni → Audio
- **Crepitio**: Aumenta la dimensione del buffer audio o chiudi app audio concorrenti
- **Latenza**: Usa la Modalità Esclusiva per la minima latenza

### Problemi di Prestazioni
- Vedi [GUIDA_PRESTAZIONI.md](GUIDA_PRESTAZIONI.md) per ottimizzazione e tuning dettagliati
- Abilita la qualità adattiva per la gestione automatica delle prestazioni
- Monitora la temperatura GPU — il throttling inizia a 85°C

### Controller MIDI Non Rilevato
- Installa i driver MIDI del produttore
- Verifica che il dispositivo appaia nella barra laterale **MIDI**
- Usa **MIDI Learn** per creare le mappature

### Controllo Remoto Non Funzionante
- Verifica che `Qt6::WebSockets` fosse disponibile al momento della compilazione
- Controlla che il firewall permetta le porte 9800 (WebSocket) e 9801 (REST)
- Testa con `curl http://localhost:9801/api/getStatus`
