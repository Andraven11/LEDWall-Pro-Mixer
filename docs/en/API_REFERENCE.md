# API Reference — Remote Control

**LEDWall Pro Mixer v3.0.0** · WebSocket & REST API Documentation

---

## Overview

LEDWall Pro Mixer provides two network APIs for external control:

| Protocol | Port | Style | Use Case |
|---|---|---|---|
| **WebSocket** | 9800 | Persistent, bi-directional | Real-time control panels, event monitoring |
| **REST** | 9801 | Stateless HTTP | Simple queries, automation scripts |

> **Note**: Remote Control requires `Qt6::WebSockets` at build time. If the module is not available, the remote server is disabled.

---

## WebSocket API (port 9800)

### Connection
```
ws://hostname:9800
```

### Request Format
```json
{
  "id": 1,
  "method": "cut",
  "params": {}
}
```

| Field | Type | Required | Description |
|---|---|---|---|
| `id` | integer | Yes | Unique request identifier (echoed in response) |
| `method` | string | Yes | Command name (see Command Reference) |
| `params` | object | No | Command parameters (default: `{}`) |

### Response Format
```json
{
  "id": 1,
  "result": { ... },
  "error": null
}
```

| Field | Type | Description |
|---|---|---|
| `id` | integer | Echoed request ID |
| `result` | object/null | Command result (null on error) |
| `error` | string/null | Error message (null on success) |

### Events (Server → Client)
The server broadcasts events to all connected WebSocket clients:
```json
{
  "event": "sceneChanged",
  "data": {
    "programScene": "Scene 2",
    "previewScene": "Scene 3"
  }
}
```

---

## REST API (port 9801)

### Base URL
```
http://hostname:9801/api/
```

### Request
```
POST http://hostname:9801/api/{method}
Content-Type: application/json

{ ...params... }
```

### Response
```json
{
  "result": { ... },
  "error": null
}
```

### CORS
The REST API includes CORS headers for browser-based clients:
```
Access-Control-Allow-Origin: *
Access-Control-Allow-Methods: GET, POST, OPTIONS
Access-Control-Allow-Headers: Content-Type
```

---

## Command Reference

### getStatus
Get the current application state.

**Parameters**: none

**Response**:
```json
{
  "result": {
    "programScene": "Scene 1",
    "previewScene": "Scene 2",
    "recording": false,
    "streaming": false,
    "masterVolume": 0.85,
    "masterMuted": false
  }
}
```

---

### cut
Perform an instant Cut transition (Preview → Program).

**Parameters**: none

**Response**:
```json
{ "result": { "success": true } }
```

---

### autoTransition
Perform a timed Auto transition using the currently selected transition type and duration.

**Parameters**: none

**Response**:
```json
{ "result": { "success": true } }
```

---

### setProgramScene
Switch the Program bus to a specific scene.

**Parameters**:
| Param | Type | Required | Description |
|---|---|---|---|
| `name` | string | Yes | Scene name |

**Request**:
```json
{ "method": "setProgramScene", "params": { "name": "Scene 3" } }
```

**Response**:
```json
{ "result": { "success": true } }
```

---

### setPreviewScene
Switch the Preview bus to a specific scene.

**Parameters**:
| Param | Type | Required | Description |
|---|---|---|---|
| `name` | string | Yes | Scene name |

**Request**:
```json
{ "method": "setPreviewScene", "params": { "name": "Scene 1" } }
```

---

### getScenes
List all available scenes.

**Parameters**: none

**Response**:
```json
{
  "result": {
    "scenes": [
      { "name": "Scene 1", "layerCount": 4 },
      { "name": "Scene 2", "layerCount": 2 },
      { "name": "Main Camera", "layerCount": 1 }
    ]
  }
}
```

---

### setMasterVolume
Set the master output volume.

**Parameters**:
| Param | Type | Range | Description |
|---|---|---|---|
| `volume` | float | 0.0 – 1.0 | Master volume level |

**Request**:
```json
{ "method": "setMasterVolume", "params": { "volume": 0.75 } }
```

---

### setMasterMuted
Mute or unmute the master output.

**Parameters**:
| Param | Type | Description |
|---|---|---|
| `muted` | bool | `true` to mute, `false` to unmute |

---

### setChannelVolume
Set the volume of a specific audio channel.

**Parameters**:
| Param | Type | Description |
|---|---|---|
| `channel` | int | Channel index (0-based) |
| `volume` | float | Volume level (0.0 – 1.0) |

---

### setChannelMuted
Mute or unmute a specific audio channel.

**Parameters**:
| Param | Type | Description |
|---|---|---|
| `channel` | int | Channel index (0-based) |
| `muted` | bool | `true` to mute, `false` to unmute |

---

### getAudioState
Get the full audio mixer state including all channels.

**Parameters**: none

**Response**:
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
Start recording the Program output.

**Parameters**: none

**Response**:
```json
{ "result": { "success": true } }
```

> Uses the recording settings configured in the application (codec, bitrate, output path).

---

### stopRecording
Stop the current recording.

**Parameters**: none

---

### startStreaming
Start streaming the Program output.

**Parameters**: none

> Uses the streaming settings configured in the application (RTMP/SRT, URL, key).

---

### stopStreaming
Stop the current stream.

**Parameters**: none

---

## Events

Events are broadcast to all connected WebSocket clients. REST clients do not receive events.

### sceneChanged
Fired when the Program or Preview scene changes.
```json
{
  "event": "sceneChanged",
  "data": {
    "programScene": "Scene 2",
    "previewScene": "Scene 3"
  }
}
```

### transitionStarted
Fired when an Auto transition begins.
```json
{
  "event": "transitionStarted",
  "data": {
    "type": "dissolve",
    "duration": 1000,
    "fromScene": "Scene 1",
    "toScene": "Scene 2"
  }
}
```

### transitionCompleted
Fired when the transition finishes.
```json
{
  "event": "transitionCompleted",
  "data": {
    "programScene": "Scene 2"
  }
}
```

### audioLevelUpdate
Periodic audio level update (10 Hz).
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

## Error Handling

### Error Responses
```json
{
  "id": 5,
  "result": null,
  "error": "Unknown method: invalidCommand"
}
```

### Common Errors
| Error | Cause |
|---|---|
| `"Unknown method: ..."` | Invalid command name |
| `"Missing parameter: name"` | Required parameter not provided |
| `"Recording already in progress"` | `startRecording` called while recording |
| `"Not recording"` | `stopRecording` called while not recording |
| `"Recording engine not available"` | No recording engine configured |

---

## Integration Examples

### curl (REST)
```bash
# Get current status
curl http://localhost:9801/api/getStatus

# Cut transition
curl -X POST http://localhost:9801/api/cut

# Set preview scene
curl -X POST http://localhost:9801/api/setPreviewScene \
  -H "Content-Type: application/json" \
  -d '{"name": "Camera 2"}'

# Set master volume to 80%
curl -X POST http://localhost:9801/api/setMasterVolume \
  -H "Content-Type: application/json" \
  -d '{"volume": 0.8}'
```

### JavaScript (WebSocket)
```javascript
const ws = new WebSocket('ws://localhost:9800');

ws.onopen = () => {
  // Request current status
  ws.send(JSON.stringify({
    id: 1,
    method: 'getStatus',
    params: {}
  }));
};

ws.onmessage = (event) => {
  const message = JSON.parse(event.data);
  
  if (message.event) {
    // Handle event
    console.log('Event:', message.event, message.data);
  } else {
    // Handle response
    console.log('Response:', message.id, message.result);
  }
};
```

### Python
```python
import json
import requests

BASE = 'http://localhost:9801/api'

# Get status
status = requests.post(f'{BASE}/getStatus').json()
print(status['result']['programScene'])

# Switch preview
requests.post(f'{BASE}/setPreviewScene',
              json={'name': 'Scene 2'})

# Cut
requests.post(f'{BASE}/cut')
```

### Bitfocus Companion
Configure a **Generic HTTP** module with:
- Base URL: `http://<mixer-ip>:9801/api`
- Method: POST
- Button actions → `cut`, `autoTransition`, `setProgramScene`, etc.
