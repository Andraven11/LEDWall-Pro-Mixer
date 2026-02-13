#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  VirtualOutput — virtual output destinations for content sharing.
//
//  Provides output to software receivers without physical displays:
//    • Spout (Windows): shared OpenGL texture between applications
//    • NDI (stub): NewTek NDI network output (requires NDI SDK)
//    • Virtual Webcam: shared-memory virtual camera (Windows)
//
//  Each virtual output is an independent target that receives composited
//  frames from the OutputRouter and makes them available to consumers.
//
//  Spout implementation uses OpenGL shared textures via the Spout2 SDK.
//  If Spout2 is not available, a no-op stub is compiled instead.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QSize>
#include <QMutex>
#include <QJsonObject>

#include <atomic>
#include <cstdint>

namespace display {

/// Type of virtual output.
enum class VirtualOutputType : int {
    Spout         = 0,   ///< Spout shared texture (Windows)
    NDI           = 1,   ///< NDI network output
    VirtualWebcam = 2    ///< Virtual camera device
};

// ═══════════════════════════════════════════════════════════════════════════════
//  VirtualOutput — base class for all virtual outputs
// ═══════════════════════════════════════════════════════════════════════════════

class VirtualOutput : public QObject {
    Q_OBJECT

public:
    explicit VirtualOutput(VirtualOutputType type, const QString& name,
                           QObject* parent = nullptr);
    ~VirtualOutput() override;

    // ── Identity ─────────────────────────────────────────────────

    [[nodiscard]] VirtualOutputType type() const noexcept { return m_type; }
    [[nodiscard]] QString name() const;
    void setName(const QString& name);

    // ── State ────────────────────────────────────────────────────

    [[nodiscard]] bool isActive() const noexcept { return m_active.load(std::memory_order_relaxed); }

    /// Start the virtual output. Returns true on success.
    virtual bool start();

    /// Stop the virtual output.
    virtual void stop();

    // ── Resolution ───────────────────────────────────────────────

    [[nodiscard]] int width() const noexcept { return m_width.load(std::memory_order_relaxed); }
    [[nodiscard]] int height() const noexcept { return m_height.load(std::memory_order_relaxed); }
    [[nodiscard]] QSize resolution() const { return {width(), height()}; }
    virtual void setResolution(int w, int h);

    // ── Frame delivery ───────────────────────────────────────────

    /// Send a frame to this virtual output.
    /// The data must be RGBA32 interleaved, row-major, top-left origin.
    /// This is called from the render thread.
    virtual void sendFrame(const unsigned char* data, int width, int height, int stride);

    // ── Statistics ───────────────────────────────────────────────

    [[nodiscard]] uint64_t framesSent() const noexcept {
        return m_framesSent.load(std::memory_order_relaxed);
    }

    // ── Serialization ────────────────────────────────────────────

    [[nodiscard]] virtual QJsonObject toJson() const;

signals:
    void started();
    void stopped();
    void error(const QString& message);

protected:
    VirtualOutputType m_type;
    mutable QMutex    m_mutex;
    QString           m_name;
    std::atomic<bool> m_active{false};
    std::atomic<int>  m_width{1920};
    std::atomic<int>  m_height{1080};
    std::atomic<uint64_t> m_framesSent{0};
};

// ═══════════════════════════════════════════════════════════════════════════════
//  SpoutOutput — Spout shared texture (Windows only)
// ═══════════════════════════════════════════════════════════════════════════════

class SpoutOutput : public VirtualOutput {
    Q_OBJECT

public:
    explicit SpoutOutput(const QString& name = QStringLiteral("LEDWallProMixer"),
                         QObject* parent = nullptr);
    ~SpoutOutput() override;

    bool start() override;
    void stop() override;
    void setResolution(int w, int h) override;
    void sendFrame(const unsigned char* data, int width, int height, int stride) override;

    [[nodiscard]] QJsonObject toJson() const override;

private:
    // Spout2 handle (void* to avoid SDK header dependency)
    void* m_spoutSender = nullptr;
    unsigned int m_textureId = 0;      ///< Shared OpenGL texture
    bool m_spoutAvailable = false;     ///< Whether Spout2 is loaded
};

// ═══════════════════════════════════════════════════════════════════════════════
//  NDIOutput — NDI network output (stub — requires NewTek NDI SDK)
// ═══════════════════════════════════════════════════════════════════════════════

class NDIOutput : public VirtualOutput {
    Q_OBJECT

public:
    explicit NDIOutput(const QString& name = QStringLiteral("LEDWallProMixer NDI"),
                       QObject* parent = nullptr);
    ~NDIOutput() override;

    bool start() override;
    void stop() override;
    void sendFrame(const unsigned char* data, int width, int height, int stride) override;

    [[nodiscard]] QJsonObject toJson() const override;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  VirtualWebcamOutput — virtual camera device via shared memory.
//
//  Exposes the PGM output as a system-level virtual camera device that
//  appears in Zoom, Teams, OBS, and any DirectShow / Media Foundation app.
//
//  Architecture (Windows):
//    Application side (this class):
//      • Creates a named shared memory section sized for one RGBA frame
//      • On sendFrame(), converts RGBA → NV12 into the shared buffer
//      • Signals a named event so the virtual camera driver picks up the frame
//
//    Driver side (separate DLL, not built here):
//      • A registered DirectShow source filter opens the same shared memory
//      • On the named event, copies the NV12 data into its output pin
//      • Appears as "LEDWallProMixer Camera" in device enumeration
//
//  The shared memory protocol uses a header:
//    [0..3]   uint32_t width
//    [4..7]   uint32_t height
//    [8..11]  uint32_t stride (NV12 Y-plane stride = width)
//    [12..15] uint32_t frameNum (monotonic counter)
//    [16..]   NV12 pixel data (Y plane + interleaved UV plane)
//
//  Named objects:
//    Shared memory: "Local\\LEDWallProMixer_VCam_Frame"
//    Frame event:   "Local\\LEDWallProMixer_VCam_FrameReady"
//    Stop event:    "Local\\LEDWallProMixer_VCam_Stop"
// ═══════════════════════════════════════════════════════════════════════════════

class VirtualWebcamOutput : public VirtualOutput {
    Q_OBJECT

public:
    explicit VirtualWebcamOutput(const QString& name = QStringLiteral("LEDWallProMixer Camera"),
                                 QObject* parent = nullptr);
    ~VirtualWebcamOutput() override;

    bool start() override;
    void stop() override;
    void setResolution(int w, int h) override;
    void sendFrame(const unsigned char* data, int width, int height, int stride) override;

    /// Whether the shared memory channel is active and a driver could connect.
    [[nodiscard]] bool isSharedMemoryActive() const noexcept { return m_shmHandle != nullptr; }

    [[nodiscard]] QJsonObject toJson() const override;

private:
    bool createSharedMemory(int w, int h);
    void destroySharedMemory();
    void rgbaToNV12(const unsigned char* rgba, int w, int h, int rgbaStride,
                    unsigned char* nv12Y, unsigned char* nv12UV, int nv12Stride) const;

    // Shared memory handle (Windows HANDLE, stored as void* to avoid header dep.)
    void*          m_shmHandle     = nullptr;   ///< HANDLE from CreateFileMappingW
    unsigned char* m_shmPtr        = nullptr;   ///< Mapped view pointer
    size_t         m_shmSize       = 0;         ///< Total shared memory size

    // Synchronisation events
    void*          m_frameEvent    = nullptr;   ///< Named event: frame ready
    void*          m_stopEvent     = nullptr;   ///< Named event: output stopped

    // Frame header offsets
    static constexpr size_t kHeaderSize = 16;   ///< 4 × uint32_t
    std::atomic<uint32_t> m_frameNum{0};         ///< Monotonic frame counter
};

} // namespace display
