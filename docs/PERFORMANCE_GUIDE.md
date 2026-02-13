# LEDWall Pro Mixer — Performance Guide

> Last updated: February 2026 — Version: 2.1.0
>
> This guide covers optimization principles and performance targets.
> Sections marked [PLANNED] describe optimizations to be implemented in future releases.

---

## Performance Targets

| Resolution | Target FPS | Max Latency | Min VRAM | Min GPU |
|------------|-----------|-------------|----------|---------|
| Full HD (1920×1080) | 60 | 16ms | 4 GB | GTX 1660 |
| 4K (3840×2160) | 60 | 16ms | 8 GB | RTX 4070 Ti |
| 8K (7680×4320) | 30 | 33ms | 12 GB | RTX 4080 |
| LED Custom (e.g. 5760×1080) | 60 | 16ms | 6 GB+ | RTX 4070 |

---

## Recommended Hardware

### Minimum Configuration (Development / Testing)

```
GPU:     NVIDIA GTX 1660+ (6 GB VRAM)
CPU:     Intel i5-12400 / AMD Ryzen 5 5600X (6 cores)
RAM:     16 GB DDR4-3200
Storage: 256 GB SSD (NVMe preferred)
OS:      Windows 10/11 64-bit
```

### Recommended Configuration (4K Production)

```
GPU:     NVIDIA RTX 4070 Ti / RTX 4080 (12–16 GB VRAM)
CPU:     Intel i7-13700K / AMD Ryzen 9 7900X (12+ cores)
RAM:     32–64 GB DDR5-5600
Storage: 1 TB NVMe SSD (for media cache)
OS:      Windows 11 Pro 64-bit
```

### High-End Configuration (Large-Scale LED Walls)

```
GPU:     2× NVIDIA RTX 4090 (24 GB VRAM each)
CPU:     AMD Ryzen 9 7950X / Intel i9-13900K (16+ cores)
RAM:     64–128 GB DDR5 ECC
Storage: 2× 2 TB NVMe in RAID 0 for cache
Network: 10 GbE (for NDI and high-bitrate streaming)
OS:      Windows 11 Pro 64-bit
```

### GPU Notes

- **NVIDIA** — full support: NVENC/NVDEC hardware encode/decode + CUDA compute
- **AMD** — hardware decode via AMF + D3D11VA; full OpenGL rendering
- **Intel** — hardware decode via QSV + VAAPI/D3D11VA (integrated and Arc GPUs)
- The system automatically detects the GPU and selects the optimal HW API (v2.0.0+)
- For multi-GPU setups, at least PCIe Gen 4 ×8 per GPU is required

---

## Optimization Principles

### 1. Zero-Allocation in the Render Loop [PLANNED]

The render loop (running 60 times per second) must never allocate memory. All resources are pre-allocated:

```cpp
// CORRECT: pre-allocated pool
class TexturePool {
    std::vector<GLuint> m_available;  // textures ready to use
    std::vector<GLuint> m_inUse;     // textures currently in use

    GLuint acquire() {
        if (m_available.empty()) return 0;  // fallback, never new
        auto tex = m_available.back();
        m_available.pop_back();
        m_inUse.push_back(tex);
        return tex;
    }

    void release(GLuint tex) {
        // return to pool, no deallocation
        m_inUse.erase(std::remove(m_inUse.begin(), m_inUse.end(), tex));
        m_available.push_back(tex);
    }
};

// WRONG: allocation in the render loop
void renderFrame() {
    auto* texture = new Texture(1920, 1080);  // NEVER do this
    // ...
    delete texture;
}
```

### 2. GPU-First Processing [PLANNED]

All video data should remain on the GPU as long as possible:

```
IDEAL:    HW decode (NVDEC/AMF/QSV) → GPU memory → compositing → display
AVOID:    CPU decode → RAM → upload GPU → compositing → readback → display
```

Techniques:
- **PBO (Pixel Buffer Objects)**: asynchronous texture upload/download
- **FBO (Framebuffer Objects)**: off-screen rendering without readback
- **HW decode→OpenGL interop**: decoded frame directly as texture (NVDEC, AMF, QSV)
- **Compute shaders**: GPU-side processing without returning to CPU
- **HWAccelManager** (v2.0.0): automatic HW codec management with software fallback

### 3. Thread Separation [PLANNED]

The UI thread must never wait on slow operations:

```
UI Thread:     Qt events only, widget updates (< 1ms per frame)
Decode Thread: FFmpeg decode, may block on disk I/O
Render Thread: OpenGL, tight budget (< 16ms per frame)
Encode Thread: NVENC, runs at low priority
Audio Thread:  WASAPI RT callback, < 10ms budget, no locks allowed
```

Inter-thread communication via bounded queues:

```cpp
// Frame queue with size limit (prevents memory accumulation)
template<typename T>
class BoundedQueue {
    std::queue<T> m_queue;
    std::mutex m_mutex;
    std::condition_variable m_notFull, m_notEmpty;
    size_t m_maxSize;

public:
    void push(T item) {
        std::unique_lock lock(m_mutex);
        m_notFull.wait(lock, [&] { return m_queue.size() < m_maxSize; });
        m_queue.push(std::move(item));
        m_notEmpty.notify_one();
    }

    T pop() {
        std::unique_lock lock(m_mutex);
        m_notEmpty.wait(lock, [&] { return !m_queue.empty(); });
        T item = std::move(m_queue.front());
        m_queue.pop();
        m_notFull.notify_one();
        return item;
    }
};
```

### 4. Intelligent Frame Dropping [PARTIALLY IMPLEMENTED]

If rendering cannot keep up, it is better to drop frames than accumulate latency:

```
Strategy:
1. If decoder → renderer queue has > 3 frames, drop the oldest
2. If render time exceeds 16ms, skip non-essential effects
3. If GPU utilization > 95%, progressively reduce effect quality  ← AdaptiveQualityController (v2.1.0)
4. Never drop audio (audio stuttering is far more noticeable)
```

> **v2.1.0**: `AdaptiveQualityController` automatically lowers quality level (resolution
> scale, effect complexity) when FPS drops or GPU utilization exceeds thresholds.
> See `src/gpu/adaptive_quality_controller.h`.

---

## Operating System Tuning

### Windows 11

```powershell
# Power plan: High Performance
powercfg -setactive 8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c

# Disable Game Mode (competes for GPU scheduling)
# Settings → Gaming → Game Mode → Off

# NVIDIA Control Panel (global settings for the application):
# - Power management mode: Prefer maximum performance
# - Low Latency Mode: Ultra
# - Threaded optimization: On
# - Triple Buffering: Off (we manage buffering ourselves)
# - V-Sync: Off (we manage synchronization ourselves)
```

### Linux (Ubuntu 22.04)

```bash
# CPU governor to performance
echo performance | sudo tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor

# NVIDIA persistence mode
sudo nvidia-smi -pm 1

# Reduce swappiness
echo 'vm.swappiness=1' | sudo tee -a /etc/sysctl.conf

# Low-latency kernel (optional for time-critical events)
sudo apt install linux-lowlatency
```

---

## Metrics to Monitor [PARTIALLY IMPLEMENTED]

> **v2.1.0**: `ThermalMonitor` (GPU temperature monitoring) and `PerformanceMonitor`
> (FPS, frame times, GPU utilisation) are now active. Thresholds below are enforced
> in the `AdaptiveQualityController` and `ThermalMonitor` components.

### Critical Metrics

| Metric | Warning Threshold | Critical Threshold | Action |
|--------|-------------------|-------------------|--------|
| Current FPS | < 55 fps | < 30 fps | Reduce effects |
| Dropped frames | > 5/min | > 20/min | Alert operator |
| GPU temperature | > 78°C | > 85°C | Thermal throttle |
| GPU utilization | > 90% | > 98% | Reduce quality |
| VRAM usage | > 85% | > 95% | Free cache |
| Render time | > 14ms | > 20ms | Skip effects |
| Audio/video sync | > 20ms drift | > 50ms drift | Re-sync |

### Profiling Tools

```bash
# Continuous NVIDIA GPU monitoring
nvidia-smi dmon -s pucvmet -d 1

# NVIDIA Nsight Graphics for render profiling
# Download: https://developer.nvidia.com/nsight-graphics

# Windows Performance Analyzer for CPU profiling
# Included in Windows SDK
```

---

## Optimized Application Configuration [PARTIALLY IMPLEMENTED]

> **v2.1.0**: Many of these settings are now read from `config/default.json` and
> enforced at runtime. `config_manager` validates all values on load.
> `max_input_sources` is enforced by `InputManager` (limit: 32).

```json
{
    "performance": {
        "target_fps": 60,
        "max_latency_ms": 16,
        "frame_queue_size": 3,
        "enable_frame_dropping": true,
        "enable_adaptive_quality": true,
        "gpu_memory_budget_percent": 85,
        "render_thread_priority": "realtime"
    },
    "video": {
        "decode_threads": 2,
        "use_hardware_decode": true,
        "pbo_count": 3,
        "texture_format": "rgba8"
    },
    "output": {
        "vsync": false,
        "triple_buffer": true,
        "fullscreen_exclusive": true
    }
}
```

---

## Troubleshooting

### Occasional Frame Drops

| Cause | Diagnosis | Solution |
|-------|-----------|----------|
| Thermal throttling | `nvidia-smi` shows reduced clock | Improve ventilation |
| VRAM exhausted | Texture creation fails | Reduce resolution or cache |
| Driver timeout (TDR) | Momentary black screen | Increase TDR timeout (see below) |
| Background processes | Task Manager shows CPU spikes | Close unnecessary applications |

### Windows TDR (Timeout Detection and Recovery)

Windows monitors GPU commands and resets the driver if a single command takes longer
than the TDR delay (default **2 seconds**). Heavy compositing or large AI models can
trip this threshold, causing a momentary black screen and a "Display driver stopped
responding" message.

#### Diagnosis

- **Event Viewer** → Windows Logs → System → look for `nvlddmkm` or `Display` events
  with source "Display" and Event ID 4101.
- A TDR reset drops all OpenGL contexts → the application loses its render state.

#### Registry Fix (Run as Administrator)

```powershell
# Increase TDR delay to 10 seconds (default is 2)
New-ItemProperty -Path "HKLM:\SYSTEM\CurrentControlSet\Control\GraphicsDrivers" `
    -Name "TdrDelay" -Value 10 -PropertyType DWord -Force

# Increase TDR DDI delay to 10 seconds
New-ItemProperty -Path "HKLM:\SYSTEM\CurrentControlSet\Control\GraphicsDrivers" `
    -Name "TdrDdiDelay" -Value 10 -PropertyType DWord -Force

# (Optional) Raise the debug-mode delay to avoid TDR while stepping through shaders
New-ItemProperty -Path "HKLM:\SYSTEM\CurrentControlSet\Control\GraphicsDrivers" `
    -Name "TdrDebugMode" -Value 1 -PropertyType DWord -Force
```

> **Reboot required** after changing TDR registry values.

#### Best Practices

- Keep individual GPU dispatches under 2 seconds.
- Split heavy shaders (e.g., AI inference) into multiple smaller dispatches.
- Use `glFinish()` sparingly but strategically to avoid queuing too many commands.
- The `AdaptiveQualityController` (v2.1.0) automatically reduces work when GPU
  utilisation is high, which helps prevent TDR events.

### High Latency (> 30ms)

| Cause | Diagnosis | Solution |
|-------|-----------|----------|
| Forced V-Sync | GPU idle between frames | Disable V-Sync |
| Buffers too large | Frame queue full | Reduce queue size to 2–3 |
| CPU decode | FFmpeg using CPU only | Enable hardware decode (NVDEC/AMF/QSV) |
| GPU readback | `glReadPixels` blocks | Use asynchronous PBO |

### Insufficient VRAM

| Cause | Diagnosis | Solution |
|-------|-----------|----------|
| Too many 4K sources | Each 4K frame ≈ 32 MB | Reduce active sources |
| Texture cache full | Pool not releasing | Implement LRU eviction |
| Large AI models | FP32 models too large | Convert to FP16/INT8 |
| Memory leak | VRAM growing over time | Profile with Nsight |

---

## Acceptance Benchmark Targets

Before each release, verify:

```
Test 1: Single 4K@60fps source playback
  → Stable FPS > 59    → Latency < 16ms    → 0 frame drops in 5 min

Test 2: 4× 1080p sources composited
  → Stable FPS > 55    → Latency < 20ms    → < 5 frame drops in 5 min

Test 3: Dissolve transition between 2× 4K sources
  → Smooth transition  → No visual glitches → Consistent latency

Test 4: Fullscreen output on secondary monitor
  → No tearing         → Latency < 20ms    → Native resolution

Test 5: 1-hour continuous stress test
  → Stable FPS         → Stable VRAM       → Stable temperatures
  → No crashes         → No memory leaks
```

---

## References

- [ROADMAP.md](../ROADMAP.md) — Development plan
- [ARCHITECTURE.md](ARCHITECTURE.md) — Software architecture
- [CHANGELOG.md](../CHANGELOG.md) — Version history
