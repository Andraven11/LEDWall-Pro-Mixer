# Riferimento API — Controllo Remoto

**LEDWall Pro Mixer v3.0.0** · Documentazione API WebSocket & REST

---

## Panoramica

LEDWall Pro Mixer fornisce due API di rete per il controllo esterno:

| Protocollo | Porta | Stile | Caso d'Uso |
|---|---|---|---|
| **WebSocket** | 9800 | Persistente, bidirezionale | Pannelli di controllo in tempo reale, monitoraggio eventi |
| **REST** | 9801 | HTTP stateless | Query semplici, script di automazione |

> **Nota**: Il Controllo Remoto richiede `Qt6::WebSockets` al momento della compilazione. Se il modulo non è disponibile, il server remoto è disabilitato.

---

## API WebSocket (porta 9800)

### Connessione
```
ws://hostname:9800
```

### Formato Richiesta
```json
{
  "id": 1,
  "method": "cut",
  "params": {}
}
```

| Campo | Tipo | Richiesto | Descrizione |
|---|---|---|---|
| `id` | intero | Sì | Identificatore univoco della richiesta (ripetuto nella risposta) |
| `method` | stringa | Sì | Nome del comando (vedi Riferimento Comandi) |
| `params` | oggetto | No | Parametri del comando (default: `{}`) |

### Formato Risposta
```json
{
  "id": 1,
  "result": { ... },
  "error": null
}
```

| Campo | Tipo | Descrizione |
|---|---|---|
| `id` | intero | ID richiesta ripetuto |
| `result` | oggetto/null | Risultato del comando (null in caso di errore) |
| `error` | stringa/null | Messaggio di errore (null in caso di successo) |

### Eventi (Server → Client)
Il server invia eventi broadcast a tutti i client WebSocket connessi:
```json
{
  "event": "sceneChanged",
  "data": {
    "programScene": "Scena 2",
    "previewScene": "Scena 3"
  }
}
```

---

## API REST (porta 9801)

### URL Base
```
http://hostname:9801/api/
```

### Richiesta
```
POST http://hostname:9801/api/{metodo}
Content-Type: application/json

{ ...parametri... }
```

### Risposta
```json
{
  "result": { ... },
  "error": null
}
```

### CORS
L'API REST include gli header CORS per client basati su browser:
```
Access-Control-Allow-Origin: *
Access-Control-Allow-Methods: GET, POST, OPTIONS
Access-Control-Allow-Headers: Content-Type
```

---

## Riferimento Comandi

### getStatus
Ottieni lo stato corrente dell'applicazione.

**Parametri**: nessuno

**Risposta**:
```json
{
  "result": {
    "programScene": "Scena 1",
    "previewScene": "Scena 2",
    "recording": false,
    "streaming": false,
    "masterVolume": 0.85,
    "masterMuted": false
  }
}
```

---

### cut
Esegui una transizione Cut istantanea (Preview → Program).

**Parametri**: nessuno

**Risposta**:
```json
{ "result": { "success": true } }
```

---

### autoTransition
Esegui una transizione Auto temporizzata usando il tipo e la durata attualmente selezionati.

**Parametri**: nessuno

**Risposta**:
```json
{ "result": { "success": true } }
```

---

### setProgramScene
Cambia la scena del bus Program.

**Parametri**:
| Param | Tipo | Richiesto | Descrizione |
|---|---|---|---|
| `name` | stringa | Sì | Nome della scena |

**Richiesta**:
```json
{ "method": "setProgramScene", "params": { "name": "Scena 3" } }
```

**Risposta**:
```json
{ "result": { "success": true } }
```

---

### setPreviewScene
Cambia la scena del bus Preview.

**Parametri**:
| Param | Tipo | Richiesto | Descrizione |
|---|---|---|---|
| `name` | stringa | Sì | Nome della scena |

**Richiesta**:
```json
{ "method": "setPreviewScene", "params": { "name": "Scena 1" } }
```

---

### getScenes
Elenca tutte le scene disponibili.

**Parametri**: nessuno

**Risposta**:
```json
{
  "result": {
    "scenes": [
      { "name": "Scena 1", "layerCount": 4 },
      { "name": "Scena 2", "layerCount": 2 },
      { "name": "Camera Principale", "layerCount": 1 }
    ]
  }
}
```

---

### setMasterVolume
Imposta il volume dell'output master.

**Parametri**:
| Param | Tipo | Range | Descrizione |
|---|---|---|---|
| `volume` | float | 0.0 – 1.0 | Livello volume master |

**Richiesta**:
```json
{ "method": "setMasterVolume", "params": { "volume": 0.75 } }
```

---

### setMasterMuted
Mute o unmute dell'output master.

**Parametri**:
| Param | Tipo | Descrizione |
|---|---|---|
| `muted` | bool | `true` per mutare, `false` per smutare |

---

### setChannelVolume
Imposta il volume di un canale audio specifico.

**Parametri**:
| Param | Tipo | Descrizione |
|---|---|---|
| `channel` | int | Indice canale (basato su 0) |
| `volume` | float | Livello volume (0.0 – 1.0) |

---

### setChannelMuted
Mute o unmute di un canale audio specifico.

**Parametri**:
| Param | Tipo | Descrizione |
|---|---|---|
| `channel` | int | Indice canale (basato su 0) |
| `muted` | bool | `true` per mutare, `false` per smutare |

---

### getAudioState
Ottieni lo stato completo del mixer audio inclusi tutti i canali.

**Parametri**: nessuno

**Risposta**:
```json
{
  "result": {
    "masterVolume": 0.85,
    "masterMuted": false,
    "channels": [
      {
        "index": 0,
        "name": "Camera 1",
        "volume": 1.0,
        "muted": false,
        "peakL": -12.3,
        "peakR": -14.1
      }
    ]
  }
}
```

---

### startRecording
Avvia la registrazione dell'output Program.

**Parametri**: nessuno

**Risposta**:
```json
{ "result": { "success": true } }
```

> Usa le impostazioni di registrazione configurate nell'applicazione (codec, bitrate, percorso output).

---

### stopRecording
Ferma la registrazione corrente.

**Parametri**: nessuno

---

### startStreaming
Avvia lo streaming dell'output Program.

**Parametri**: nessuno

> Usa le impostazioni di streaming configurate nell'applicazione (RTMP/SRT, URL, chiave).

---

### stopStreaming
Ferma lo stream corrente.

**Parametri**: nessuno

---

## Eventi

Gli eventi sono inviati in broadcast a tutti i client WebSocket connessi. I client REST non ricevono eventi.

### sceneChanged
Emesso quando la scena Program o Preview cambia.
```json
{
  "event": "sceneChanged",
  "data": {
    "programScene": "Scena 2",
    "previewScene": "Scena 3"
  }
}
```

### transitionStarted
Emesso quando una transizione Auto inizia.
```json
{
  "event": "transitionStarted",
  "data": {
    "type": "dissolve",
    "duration": 1000,
    "fromScene": "Scena 1",
    "toScene": "Scena 2"
  }
}
```

### transitionCompleted
Emesso quando la transizione termina.
```json
{
  "event": "transitionCompleted",
  "data": {
    "programScene": "Scena 2"
  }
}
```

### audioLevelUpdate
Aggiornamento periodico dei livelli audio (10 Hz).
```json
{
  "event": "audioLevelUpdate",
  "data": {
    "master": { "peakL": -6.2, "peakR": -7.1 },
    "channels": [
      { "index": 0, "peakL": -12.3, "peakR": -14.1 },
      { "index": 1, "peakL": -18.0, "peakR": -19.5 }
    ]
  }
}
```

---

## Gestione Errori

### Risposte di Errore
```json
{
  "id": 5,
  "result": null,
  "error": "Unknown method: invalidCommand"
}
```

### Errori Comuni
| Errore | Causa |
|---|---|
| `"Unknown method: ..."` | Nome comando non valido |
| `"Missing parameter: name"` | Parametro richiesto non fornito |
| `"Recording already in progress"` | `startRecording` chiamato durante la registrazione |
| `"Not recording"` | `stopRecording` chiamato senza registrazione attiva |
| `"Recording engine not available"` | Nessun motore di registrazione configurato |

---

## Esempi di Integrazione

### curl (REST)
```bash
# Ottieni stato corrente
curl http://localhost:9801/api/getStatus

# Transizione Cut
curl -X POST http://localhost:9801/api/cut

# Imposta scena preview
curl -X POST http://localhost:9801/api/setPreviewScene \
  -H "Content-Type: application/json" \
  -d '{"name": "Camera 2"}'

# Imposta volume master all'80%
curl -X POST http://localhost:9801/api/setMasterVolume \
  -H "Content-Type: application/json" \
  -d '{"volume": 0.8}'
```

### JavaScript (WebSocket)
```javascript
const ws = new WebSocket('ws://localhost:9800');

ws.onopen = () => {
  // Richiedi stato corrente
  ws.send(JSON.stringify({
    id: 1,
    method: 'getStatus',
    params: {}
  }));
};

ws.onmessage = (event) => {
  const message = JSON.parse(event.data);
  
  if (message.event) {
    // Gestisci evento
    console.log('Evento:', message.event, message.data);
  } else {
    // Gestisci risposta
    console.log('Risposta:', message.id, message.result);
  }
};
```

### Python
```python
import json
import requests

BASE = 'http://localhost:9801/api'

# Ottieni stato
status = requests.post(f'{BASE}/getStatus').json()
print(status['result']['programScene'])

# Cambia preview
requests.post(f'{BASE}/setPreviewScene',
              json={'name': 'Scena 2'})

# Cut
requests.post(f'{BASE}/cut')
```

### Bitfocus Companion
Configura un modulo **Generic HTTP** con:
- URL Base: `http://<ip-mixer>:9801/api`
- Metodo: POST
- Azioni pulsante → `cut`, `autoTransition`, `setProgramScene`, ecc.
