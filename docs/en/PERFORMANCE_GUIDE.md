# Performance Guide

**LEDWall Pro Mixer v3.0.0** · Optimization, Tuning & Benchmarks

---

## Performance Targets

| Resolution | Target FPS | Max Layers | Max Effects | GPU VRAM |
|---|---|---|---|---|
| **FHD** (1920×1080) | 60 fps | 16 | 4 per layer | 2 GB |
| **4K** (3840×2160) | 60 fps | 8 | 2 per layer | 6 GB |
| **8K** (7680×4320) | 30 fps | 4 | 1 per layer | 12 GB |
| **LED Wall** (custom) | 60 fps | depends on px count | varies | varies |

---

## Hardware Recommendations

### Entry Level
- **CPU**: Intel i5-12400 / AMD Ryzen 5 5600X (6C/12T)
- **GPU**: NVIDIA GTX 1660 Super (6 GB)
- **RAM**: 16 GB DDR4
- **Storage**: 256 GB SATA SSD
- **Use case**: FHD mixing, 8 layers, 2 outputs

### Professional
- **CPU**: Intel i7-13700K / AMD Ryzen 9 7900X (12C/24T)
- **GPU**: NVIDIA RTX 4070 Ti (12 GB)
- **RAM**: 32 GB DDR5
- **Storage**: 1 TB NVMe SSD (Gen4)
- **Use case**: 4K mixing, 12 layers, 4 outputs, recording + streaming simultaneously

### Broadcast
- **CPU**: Intel i9-14900K / AMD Ryzen 9 7950X (16C/32T)
- **GPU**: NVIDIA RTX 4090 (24 GB)
- **RAM**: 64 GB DDR5
- **Storage**: 2 TB NVMe SSD (Gen5) + RAID array for recording
- **Use case**: 8K, HDR, 16 layers, 8 outputs, full effects chain

---

## Optimization Principles

### 1. Zero-Allocation Hot Path
The render loop and audio callback **never** allocate heap memory during operation:
- Pre-allocated FBO pool (created at startup)
- Pre-allocated ring buffers (768 KB per audio channel)
- Pre-allocated texture upload buffers
- Effect parameter updates via `std::atomic<float>`

### 2. GPU-First Processing
All visual processing happens on the GPU:
- Layer blending → fragment shaders
- Transitions → fragment shaders
- Color grading, LUT, chroma key → fragment shaders
- HDR tone mapping → fragment shaders
- CPU only touches decoded frames before upload

### 3. Thread Separation
- **Render thread** (60 Hz timer): compositing, effects, output — never blocks on I/O
- **Audio thread** (WASAPI callback): ring buffer read, DSP chain — wait-free
- **Decode threads** (N workers): FFmpeg decode, `sws_scale` — independent per source
- **Record thread**: encoder, muxer — separate from render
- **UI thread**: widget updates, config changes — never blocks render

### 4. Lock-Free Communication
- Scene state: snapshot-copy pattern (UI writes → render reads atomically)
- Audio DSP params: `std::atomic<float>` for all knobs
- Audio effect chain: `AudioEffectChain::Snapshot` swapped atomically
- Frame handoff: triple-buffer with atomic index

### 5. Adaptive Quality
`AdaptiveQualityController` monitors:
- FPS drops below target → reduce layer count or effect quality
- VRAM usage above threshold → reduce texture resolution
- GPU temperature above threshold → throttle output resolution
- CPU usage above threshold → reduce decode quality

---

## OS Tuning (Windows)

### Power Plan
Set Windows power plan to **High Performance**:
```powershell
powercfg /setactive 8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c
```

### GPU Driver Settings (NVIDIA)
1. Open **NVIDIA Control Panel**
2. Set **Power management mode** → **Prefer maximum performance**
3. Set **Threaded optimization** → **On**
4. Set **Texture filtering quality** → **High performance**
5. Set **Vertical sync** → **Off** (for LEDWall Pro Mixer)

### WASAPI Audio
- Use **Exclusive Mode** for minimum latency (configured in app settings)
- Close other audio applications that may hold the device
- Use a dedicated USB audio interface for professional setups

### Disable Unnecessary Services
- Windows Update delivery optimization
- Windows Search indexer (on recording drive)
- Superfetch / SysMain (if using SSD already)

### TDR Timeout
If you experience TDR (Timeout Detection & Recovery) with complex GPU workloads:
```
HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Control\GraphicsDrivers
  TdrDelay (DWORD) = 10
  TdrDdiDelay (DWORD) = 10
```
> **Warning**: Only modify TDR settings if you experience GPU resets. Increasing values can make actual GPU hangs take longer to recover.

---

## Metrics & Monitoring

### Built-in Metrics
| Metric | Source | Threshold |
|---|---|---|
| **FPS** | `FPSCounter` | < 55 fps = warning |
| **Frame time** | Render loop | > 18 ms = warning |
| **GPU VRAM** | `GPUMemoryTracker` | > 80% = warning |
| **GPU Temp** | `ThermalMonitor` (NVML) | > 85°C = throttle |
| **CPU Usage** | System monitor | > 90% = warning |
| **Audio Buffer** | Ring buffer fill | < 25% = underrun risk |
| **Decode Queue** | Triple buffer | Stall count > 0 = slow source |

### Debug Mode
Run with `--debug` flag for real-time console output of all metrics.

### Configuration
Performance thresholds can be set in `config/default.json`:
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

## Benchmarks

### FHD (1920×1080) — RTX 4070 Ti

| Scenario | FPS | GPU % | VRAM | CPU % |
|---|---|---|---|---|
| 1 layer, no effects | 60 | 8% | 180 MB | 3% |
| 4 layers, dissolve transition | 60 | 22% | 420 MB | 8% |
| 8 layers, chroma key + LUT | 60 | 45% | 820 MB | 12% |
| 16 layers, full effects chain | 60 | 68% | 1.4 GB | 18% |
| 16 layers + recording H.265 | 60 | 72% | 1.6 GB | 25% |

### 4K (3840×2160) — RTX 4070 Ti

| Scenario | FPS | GPU % | VRAM | CPU % |
|---|---|---|---|---|
| 1 layer, no effects | 60 | 15% | 520 MB | 5% |
| 4 layers, dissolve transition | 60 | 48% | 1.8 GB | 14% |
| 8 layers, chroma key + LUT | 58 | 78% | 3.6 GB | 22% |
| 8 layers + NVENC recording | 55 | 82% | 4.1 GB | 28% |

### HDR (v3.0.0) — GL_RGBA16F

HDR rendering uses `GL_RGBA16F` FBOs, which consume **2× VRAM** compared to SDR (`GL_RGBA8`):

| Scenario | FPS Impact | VRAM Overhead |
|---|---|---|
| FHD HDR, 8 layers | -2 fps | +800 MB |
| 4K HDR, 4 layers | -5 fps | +1.8 GB |
| 4K HDR, 8 layers + tone mapping | -8 fps | +3.2 GB |

---

## Troubleshooting

### Frame Drops (FPS < 60)
1. Reduce layer count or disable per-layer effects
2. Check GPU temperature — throttling starts at 85°C
3. Close background GPU applications
4. Enable adaptive quality in settings
5. If using HDR, check VRAM availability (2× overhead)

### TDR / GPU Reset
1. Increase TDR timeout (see OS Tuning section)
2. Reduce output resolution
3. Update GPU driver
4. Check for GPU hardware issues

### Audio Crackling
1. Increase audio buffer size (default 480 samples at 48 kHz = 10 ms)
2. Close other audio applications
3. Ensure audio thread priority is set to `THREAD_PRIORITY_TIME_CRITICAL`
4. Disable heavy DSP effects if CPU is overloaded

### High CPU Usage
1. Reduce number of decode sources (each source uses a decode thread)
2. Use hardware-accelerated decode (NVDEC) when available
3. Lower recording quality or switch to NVENC encoding
4. Disable unused input sources

### VRAM Exhaustion
1. Monitor with GPU Memory Tracker in debug mode
2. Reduce texture resolution for sources larger than output
3. Limit number of simultaneous 4K+ sources
4. Disable HDR if not needed (saves 2× FBO memory)
