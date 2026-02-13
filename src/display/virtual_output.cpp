#include "display/virtual_output.h"
#include "core/logger.h"

#include <QMutexLocker>

#include <algorithm>
#include <cstring>

#ifdef Q_OS_WIN
#  include <windows.h>
#endif

namespace display {

// ═══════════════════════════════════════════════════════════════════════════════
//  VirtualOutput — base class
// ═══════════════════════════════════════════════════════════════════════════════

VirtualOutput::VirtualOutput(VirtualOutputType type, const QString& name,
                             QObject* parent)
    : QObject(parent)
    , m_type(type)
    , m_name(name) {
}

VirtualOutput::~VirtualOutput() {
    if (m_active.load(std::memory_order_relaxed)) {
        stop();
    }
}

QString VirtualOutput::name() const {
    QMutexLocker lock(&m_mutex);
    return m_name;
}

void VirtualOutput::setName(const QString& name) {
    QMutexLocker lock(&m_mutex);
    m_name = name;
}

bool VirtualOutput::start() {
    m_active.store(true, std::memory_order_relaxed);
    emit started();
    return true;
}

void VirtualOutput::stop() {
    m_active.store(false, std::memory_order_relaxed);
    emit stopped();
}

void VirtualOutput::setResolution(int w, int h) {
    m_width.store(std::max(1, w), std::memory_order_relaxed);
    m_height.store(std::max(1, h), std::memory_order_relaxed);
}

void VirtualOutput::sendFrame(const unsigned char* /*data*/, int /*width*/,
                              int /*height*/, int /*stride*/) {
    m_framesSent.fetch_add(1, std::memory_order_relaxed);
}

QJsonObject VirtualOutput::toJson() const {
    QMutexLocker lock(&m_mutex);
    QJsonObject json;
    json[QStringLiteral("type")]   = static_cast<int>(m_type);
    json[QStringLiteral("name")]   = m_name;
    json[QStringLiteral("width")]  = m_width.load(std::memory_order_relaxed);
    json[QStringLiteral("height")] = m_height.load(std::memory_order_relaxed);
    json[QStringLiteral("active")] = m_active.load(std::memory_order_relaxed);
    return json;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  SpoutOutput — Spout shared texture (Windows)
//
//  The actual Spout2 SDK calls are guarded by #ifdef HAVE_SPOUT.
//  Without the SDK, this compiles as a no-op stub that logs warnings.
// ═══════════════════════════════════════════════════════════════════════════════

SpoutOutput::SpoutOutput(const QString& name, QObject* parent)
    : VirtualOutput(VirtualOutputType::Spout, name, parent) {
#ifdef HAVE_SPOUT
    m_spoutAvailable = true;
#else
    m_spoutAvailable = false;
#endif
}

SpoutOutput::~SpoutOutput() {
    if (m_active.load(std::memory_order_relaxed)) {
        stop();
    }
}

bool SpoutOutput::start() {
    if (m_active.load(std::memory_order_relaxed)) return true;

    if (!m_spoutAvailable) {
        core::Logger::warn(QStringLiteral("SpoutOutput: Spout2 SDK not available — running as stub"));
        // Still mark as "active" so the rest of the pipeline can function
        m_active.store(true, std::memory_order_relaxed);
        emit started();
        return true;
    }

#ifdef HAVE_SPOUT
    // TODO: Initialize Spout2 sender
    // m_spoutSender = GetSpout();
    // CreateSender(m_name.toStdString().c_str(), m_width, m_height);
#endif

    m_active.store(true, std::memory_order_relaxed);
    core::Logger::info(QStringLiteral("SpoutOutput '%1': started (%2×%3)")
                           .arg(name()).arg(width()).arg(height()));
    emit started();
    return true;
}

void SpoutOutput::stop() {
    if (!m_active.load(std::memory_order_relaxed)) return;

#ifdef HAVE_SPOUT
    // TODO: Release Spout2 sender
    // ReleaseSender();
#endif

    m_spoutSender = nullptr;
    m_textureId = 0;
    m_active.store(false, std::memory_order_relaxed);
    core::Logger::info(QStringLiteral("SpoutOutput '%1': stopped").arg(name()));
    emit stopped();
}

void SpoutOutput::setResolution(int w, int h) {
    VirtualOutput::setResolution(w, h);

#ifdef HAVE_SPOUT
    if (m_active.load(std::memory_order_relaxed) && m_spoutSender) {
        // TODO: Update Spout sender resolution
        // UpdateSender(m_name.toStdString().c_str(), w, h);
    }
#endif
}

void SpoutOutput::sendFrame(const unsigned char* data, int width, int height, int stride) {
    if (!m_active.load(std::memory_order_relaxed)) return;

    Q_UNUSED(data)
    Q_UNUSED(width)
    Q_UNUSED(height)
    Q_UNUSED(stride)

#ifdef HAVE_SPOUT
    if (m_spoutSender) {
        // TODO: Upload pixel data to shared texture and send
        // SendImage(data, width, height, GL_RGBA, false);
    }
#endif

    m_framesSent.fetch_add(1, std::memory_order_relaxed);
}

QJsonObject SpoutOutput::toJson() const {
    QJsonObject json = VirtualOutput::toJson();
    json[QStringLiteral("spoutAvailable")] = m_spoutAvailable;
    return json;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  NDIOutput — NDI network output (stub)
// ═══════════════════════════════════════════════════════════════════════════════

NDIOutput::NDIOutput(const QString& name, QObject* parent)
    : VirtualOutput(VirtualOutputType::NDI, name, parent) {
}

NDIOutput::~NDIOutput() {
    if (m_active.load(std::memory_order_relaxed)) {
        stop();
    }
}

bool NDIOutput::start() {
    if (m_active.load(std::memory_order_relaxed)) return true;

    // NDI SDK not integrated — log and run as stub
    core::Logger::warn(QStringLiteral("NDIOutput '%1': NDI SDK not integrated — stub mode")
                           .arg(name()));

    m_active.store(true, std::memory_order_relaxed);
    emit started();
    return true;
}

void NDIOutput::stop() {
    if (!m_active.load(std::memory_order_relaxed)) return;

    m_active.store(false, std::memory_order_relaxed);
    core::Logger::info(QStringLiteral("NDIOutput '%1': stopped").arg(name()));
    emit stopped();
}

void NDIOutput::sendFrame(const unsigned char* data, int width, int height, int stride) {
    if (!m_active.load(std::memory_order_relaxed)) return;

    Q_UNUSED(data)
    Q_UNUSED(width)
    Q_UNUSED(height)
    Q_UNUSED(stride)

    // TODO: When NDI SDK is available:
    // NDIlib_video_frame_v2_t frame;
    // frame.xres = width;
    // frame.yres = height;
    // frame.p_data = data;
    // NDIlib_send_send_video_v2(m_ndiSender, &frame);

    m_framesSent.fetch_add(1, std::memory_order_relaxed);
}

QJsonObject NDIOutput::toJson() const {
    QJsonObject json = VirtualOutput::toJson();
    json[QStringLiteral("ndiAvailable")] = false;  // Will be true when SDK is linked
    return json;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  VirtualWebcamOutput — virtual camera via shared memory (Windows)
//
//  Creates a named shared memory section + named events.  On every
//  sendFrame(), RGBA pixels are converted to NV12 in-place inside the
//  shared buffer, a monotonic frame counter is bumped in the header, and
//  the "FrameReady" event is pulsed.  A companion DirectShow source filter
//  DLL (built separately and registered with regsvr32) opens the same named
//  objects and delivers NV12 frames to any application that enumerates it.
// ═══════════════════════════════════════════════════════════════════════════════

VirtualWebcamOutput::VirtualWebcamOutput(const QString& name, QObject* parent)
    : VirtualOutput(VirtualOutputType::VirtualWebcam, name, parent) {
}

VirtualWebcamOutput::~VirtualWebcamOutput() {
    if (m_active.load(std::memory_order_relaxed)) {
        stop();
    }
}

bool VirtualWebcamOutput::start() {
    if (m_active.load(std::memory_order_relaxed)) return true;

#ifdef Q_OS_WIN
    const int w = m_width.load(std::memory_order_relaxed);
    const int h = m_height.load(std::memory_order_relaxed);

    if (!createSharedMemory(w, h)) {
        emit error(QStringLiteral("VirtualWebcam: failed to create shared memory"));
        return false;
    }

    m_active.store(true, std::memory_order_relaxed);
    m_frameNum.store(0, std::memory_order_relaxed);
    core::Logger::info(QStringLiteral("VirtualWebcamOutput '%1': started shared-memory channel (%2×%3, NV12)")
                           .arg(name()).arg(w).arg(h));
    emit started();
    return true;
#else
    core::Logger::warn(QStringLiteral("VirtualWebcamOutput: only supported on Windows"));
    m_active.store(true, std::memory_order_relaxed);
    emit started();
    return true;
#endif
}

void VirtualWebcamOutput::stop() {
    if (!m_active.load(std::memory_order_relaxed)) return;

#ifdef Q_OS_WIN
    // Signal the stop event so the driver knows we're going away
    if (m_stopEvent) {
        SetEvent(static_cast<HANDLE>(m_stopEvent));
    }
#endif

    destroySharedMemory();
    m_active.store(false, std::memory_order_relaxed);
    m_frameNum.store(0, std::memory_order_relaxed);
    core::Logger::info(QStringLiteral("VirtualWebcamOutput '%1': stopped").arg(name()));
    emit stopped();
}

void VirtualWebcamOutput::setResolution(int w, int h) {
    const int prevW = m_width.load(std::memory_order_relaxed);
    const int prevH = m_height.load(std::memory_order_relaxed);
    VirtualOutput::setResolution(w, h);

    // Recreate shared memory if resolution changed while active
    if (m_active.load(std::memory_order_relaxed) && (w != prevW || h != prevH)) {
        destroySharedMemory();
        if (!createSharedMemory(w, h)) {
            core::Logger::error(QStringLiteral("VirtualWebcam: failed to recreate shared memory at %1×%2 — stopping output")
                                    .arg(w).arg(h));
            m_active.store(false, std::memory_order_relaxed);
            emit stopped();
        }
    }
}

void VirtualWebcamOutput::sendFrame(const unsigned char* data, int width,
                                     int height, int stride) {
    if (!m_active.load(std::memory_order_relaxed)) return;
    if (!data || width <= 0 || height <= 0) return;

#ifdef Q_OS_WIN
    if (!m_shmPtr) return;

    // Validate size: NV12 = width * height * 1.5
    const size_t nv12Size = static_cast<size_t>(width) * height * 3 / 2;
    if (kHeaderSize + nv12Size > m_shmSize) {
        // Resolution exceeds the allocated shared memory — skip frame
        return;
    }

    // Write NV12 data into shared buffer (after header)
    unsigned char* yPlane  = m_shmPtr + kHeaderSize;
    unsigned char* uvPlane = yPlane + (width * height);
    rgbaToNV12(data, width, height, stride, yPlane, uvPlane, width);

    // Write header (atomic from the driver's perspective: frameNum is written last)
    auto* header = reinterpret_cast<uint32_t*>(m_shmPtr);
    header[0] = static_cast<uint32_t>(width);
    header[1] = static_cast<uint32_t>(height);
    header[2] = static_cast<uint32_t>(width);  // NV12 Y-stride = width
    // Memory fence: ensure pixel data is visible before the frame counter
    MemoryBarrier();
    header[3] = m_frameNum.fetch_add(1, std::memory_order_relaxed) + 1;

    // Pulse the frame-ready event
    if (m_frameEvent) {
        SetEvent(static_cast<HANDLE>(m_frameEvent));
    }

    m_framesSent.fetch_add(1, std::memory_order_relaxed);
#else
    Q_UNUSED(data)
    Q_UNUSED(width)
    Q_UNUSED(height)
    Q_UNUSED(stride)
#endif
}

QJsonObject VirtualWebcamOutput::toJson() const {
    QJsonObject json = VirtualOutput::toJson();
    json[QStringLiteral("webcamAvailable")] = isSharedMemoryActive();
    json[QStringLiteral("frameNum")]        = static_cast<qint64>(m_frameNum.load(std::memory_order_relaxed));
    return json;
}

// ── Shared memory management ─────────────────────────────────────────────────

bool VirtualWebcamOutput::createSharedMemory(int w, int h) {
#ifdef Q_OS_WIN
    destroySharedMemory();

    // NV12: Y plane (w*h) + UV interleaved plane (w*h/2)
    m_shmSize = kHeaderSize + static_cast<size_t>(w) * h * 3 / 2;

    m_shmHandle = CreateFileMappingW(
        INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
        0, static_cast<DWORD>(m_shmSize),
        L"Local\\LEDWallProMixer_VCam_Frame");

    if (!m_shmHandle) {
        core::Logger::error(QStringLiteral("VirtualWebcam: CreateFileMapping failed (error %1)")
                                .arg(GetLastError()));
        return false;
    }

    m_shmPtr = static_cast<unsigned char*>(
        MapViewOfFile(m_shmHandle, FILE_MAP_ALL_ACCESS, 0, 0, m_shmSize));

    if (!m_shmPtr) {
        core::Logger::error(QStringLiteral("VirtualWebcam: MapViewOfFile failed"));
        CloseHandle(static_cast<HANDLE>(m_shmHandle));
        m_shmHandle = nullptr;
        return false;
    }

    // Zero the buffer
    std::memset(m_shmPtr, 0, m_shmSize);

    // Create synchronisation events (auto-reset)
    m_frameEvent = CreateEventW(nullptr, FALSE, FALSE,
                                L"Local\\LEDWallProMixer_VCam_FrameReady");
    m_stopEvent  = CreateEventW(nullptr, TRUE,  FALSE,
                                L"Local\\LEDWallProMixer_VCam_Stop");

    if (!m_frameEvent || !m_stopEvent) {
        core::Logger::error(QStringLiteral("VirtualWebcam: CreateEvent failed"));
        destroySharedMemory();
        return false;
    }

    // Reset the stop event (in case of restart)
    ResetEvent(static_cast<HANDLE>(m_stopEvent));

    core::Logger::info(QStringLiteral("VirtualWebcam: shared memory created (%1 bytes, %2×%3 NV12)")
                           .arg(m_shmSize).arg(w).arg(h));
    return true;
#else
    Q_UNUSED(w)
    Q_UNUSED(h)
    return false;
#endif
}

void VirtualWebcamOutput::destroySharedMemory() {
#ifdef Q_OS_WIN
    if (m_shmPtr) {
        UnmapViewOfFile(m_shmPtr);
        m_shmPtr = nullptr;
    }
    if (m_shmHandle) {
        CloseHandle(static_cast<HANDLE>(m_shmHandle));
        m_shmHandle = nullptr;
    }
    if (m_frameEvent) {
        CloseHandle(static_cast<HANDLE>(m_frameEvent));
        m_frameEvent = nullptr;
    }
    if (m_stopEvent) {
        CloseHandle(static_cast<HANDLE>(m_stopEvent));
        m_stopEvent = nullptr;
    }
    m_shmSize = 0;
#endif
}

// ── RGBA → NV12 conversion ──────────────────────────────────────────────────
//  BT.709 full-range coefficients:
//    Y  =  0.2126 R + 0.7152 G + 0.0722 B
//    Cb = -0.1146 R - 0.3854 G + 0.5000 B + 128
//    Cr =  0.5000 R - 0.4542 G - 0.0458 B + 128
//
//  NV12 layout: full-size Y plane, then half-size interleaved UV plane.
//  Every 2×2 block of Y pixels shares one (U, V) pair.

void VirtualWebcamOutput::rgbaToNV12(const unsigned char* rgba, int w, int h,
                                      int rgbaStride,
                                      unsigned char* nv12Y, unsigned char* nv12UV,
                                      int nv12Stride) const {
    for (int y = 0; y < h; ++y) {
        const unsigned char* row = rgba + y * rgbaStride;
        unsigned char* yRow = nv12Y + y * nv12Stride;

        for (int x = 0; x < w; ++x) {
            const int r = row[x * 4 + 0];
            const int g = row[x * 4 + 1];
            const int b = row[x * 4 + 2];

            // Y (full range)
            yRow[x] = static_cast<unsigned char>(
                std::clamp((( 54 * r + 183 * g + 19 * b + 128) >> 8), 0, 255));
        }

        // Subsample UV on even rows
        if ((y & 1) == 0 && (y + 1) < h) {
            const unsigned char* row0 = rgba + y * rgbaStride;
            const unsigned char* row1 = rgba + (y + 1) * rgbaStride;
            unsigned char* uvRow = nv12UV + (y / 2) * nv12Stride;

            for (int x = 0; x < w - 1; x += 2) {
                // Average 2×2 block
                const int r = (row0[x*4+0] + row0[(x+1)*4+0] +
                               row1[x*4+0] + row1[(x+1)*4+0] + 2) >> 2;
                const int g = (row0[x*4+1] + row0[(x+1)*4+1] +
                               row1[x*4+1] + row1[(x+1)*4+1] + 2) >> 2;
                const int b = (row0[x*4+2] + row0[(x+1)*4+2] +
                               row1[x*4+2] + row1[(x+1)*4+2] + 2) >> 2;

                // U (Cb)
                uvRow[x]   = static_cast<unsigned char>(
                    std::clamp(((-29 * r -  99 * g + 128 * b + 128) >> 8) + 128, 0, 255));
                // V (Cr)
                uvRow[x+1] = static_cast<unsigned char>(
                    std::clamp(((128 * r - 116 * g -  12 * b + 128) >> 8) + 128, 0, 255));
            }
        }
    }
}

} // namespace display
