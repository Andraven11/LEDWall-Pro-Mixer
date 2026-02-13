#pragma once

#include <QObject>
#include <QString>
#include <QImage>
#include <QElapsedTimer>
#include <QMutex>
#include <QThread>
#include <QQueue>
#include <QWaitCondition>

#include <vector>
#include <memory>
#include <map>
#include <atomic>

#ifdef HAVE_ONNX
#include <onnxruntime_cxx_api.h>
#endif

namespace gpu { class GPUManager; }

namespace ai {

// ── Enumerations ──────────────────────────────────────────────────────────────

enum class AIBackend {
    CPU,            // Software fallback — slow but universal
    OpenGLCompute,  // GLSL compute shaders (our compute_ai_upscale.glsl)
    ONNX,           // ONNX Runtime (when available)
};

enum class AIModelType {
    Upscale,            // Super-resolution (Real-ESRGAN style)
    Denoise,            // Video denoising (temporal + spatial)
    BackgroundRemoval,  // Semantic segmentation for BG removal
    FaceEnhance,        // Face restoration (GFPGAN style)
    SuperResolution,    // Generic super-resolution
    StyleTransfer,      // Artistic style transfer
    ColorMatch,         // AI color matching between sources
};

enum class AIProcessingState {
    Idle,
    Loading,
    Processing,
    Error,
};

// ── Model Info ────────────────────────────────────────────────────────────────

struct AIModelInfo {
    QString         id;             // unique identifier
    QString         name;           // display name
    QString         description;    // user-facing description
    AIModelType     type    = AIModelType::Upscale;
    AIBackend       backend = AIBackend::OpenGLCompute;
    QString         filePath;       // path to .onnx / .engine / .glsl
    int             inputWidth  = 0; // 0 = dynamic
    int             inputHeight = 0;
    int             scaleFactor = 1; // for upscaling models
    float           estimatedLatencyMs = 0.0f;
    bool            loaded  = false;
    bool            enabled = false;
};

// ── Processing Request ────────────────────────────────────────────────────────

struct AIProcessRequest {
    QImage          inputFrame;
    int             outputWidth  = 0;
    int             outputHeight = 0;
    QString         modelId;
    float           strength = 1.0f;    // blend: 0 = original, 1 = full AI
    int             requestId = 0;      // caller-assigned ID for async tracking
};

struct AIProcessResult {
    QImage          outputFrame;
    float           processingTimeMs = 0.0f;
    bool            success = false;
    QString         errorMessage;
    int             requestId = 0;      // matches the request
};

// ── Performance Stats ─────────────────────────────────────────────────────────

struct AIPerformanceStats {
    float           averageLatencyMs  = 0.0f;
    float           lastFrameTimeMs   = 0.0f;
    int             framesProcessed   = 0;
    float           fps               = 0.0f;
    int             queueDepth        = 0;
    float           gpuMemoryUsedMB   = 0.0f;
    AIProcessingState state           = AIProcessingState::Idle;
    bool            onnxAvailable     = false;
    QString         onnxProviders;    // e.g. "CPU, CUDA, DirectML"
};

// ══════════════════════════════════════════════════════════════════════════════
//  AIWorkerThread — background thread for async AI inference
// ══════════════════════════════════════════════════════════════════════════════

class AIProcessor;

class AIWorkerThread : public QThread {
    Q_OBJECT

public:
    explicit AIWorkerThread(AIProcessor* processor, QObject* parent = nullptr);
    ~AIWorkerThread() override;

    /// Enqueue a processing request (thread-safe)
    void enqueue(const AIProcessRequest& request);

    /// Number of pending requests
    [[nodiscard]] int queueDepth() const;

    /// Request graceful stop
    void requestStop();

signals:
    void resultReady(ai::AIProcessResult result);

protected:
    void run() override;

private:
    AIProcessor*                m_processor = nullptr;
    mutable QMutex              m_queueMutex;
    QWaitCondition              m_queueCondition;
    QQueue<AIProcessRequest>    m_queue;
    std::atomic<bool>           m_stopRequested{false};
};

// ══════════════════════════════════════════════════════════════════════════════
//  AIProcessor — Central AI processing engine
// ══════════════════════════════════════════════════════════════════════════════

class AIProcessor : public QObject {
    Q_OBJECT

public:
    explicit AIProcessor(QObject* parent = nullptr);
    ~AIProcessor() override;

    // ── Lifecycle ──
    bool initialize();
    void shutdown();
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    // ── Backend ──
    [[nodiscard]] AIBackend activeBackend() const noexcept { return m_activeBackend; }
    void setPreferredBackend(AIBackend backend);
    [[nodiscard]] static QStringList availableBackendNames();
    [[nodiscard]] static QString backendName(AIBackend backend);
    [[nodiscard]] bool isOnnxAvailable() const noexcept { return m_onnxAvailable; }

    // ── Model Management ──
    [[nodiscard]] const std::vector<AIModelInfo>& models() const noexcept { return m_models; }
    [[nodiscard]] int modelCount() const noexcept { return static_cast<int>(m_models.size()); }
    [[nodiscard]] const AIModelInfo* modelById(const QString& id) const;
    [[nodiscard]] std::vector<const AIModelInfo*> modelsByType(AIModelType type) const;

    bool loadModel(const QString& modelId);
    void unloadModel(const QString& modelId);
    void unloadAll();

    bool enableModel(const QString& modelId, bool enabled);
    [[nodiscard]] bool isModelLoaded(const QString& modelId) const;
    [[nodiscard]] bool isModelEnabled(const QString& modelId) const;

    // ── Synchronous Processing ──
    AIProcessResult processFrame(const AIProcessRequest& request);

    /// Convenience wrapper that sets output dims from scale factor
    AIProcessResult processFrameGPU(const QImage& input, const QString& modelId,
                                     float strength = 1.0f);

    // ── Async Processing ──
    /// Queue a frame for background processing. Result arrives via resultReady signal.
    void processFrameAsync(const AIProcessRequest& request);

    // ── Performance ──
    [[nodiscard]] AIPerformanceStats performanceStats() const;
    void resetStats();

    // ── GPU reference ──
    void setGPUManager(std::shared_ptr<gpu::GPUManager> gpuMgr);

    // ── Compute shader parameters ──
    void setDenoiseStrength(float v)  { m_denoiseStrength = v; }
    void setSharpenAmount(float v)    { m_sharpenAmount = v; }
    void setContrastBoost(float v)    { m_contrastBoost = v; }
    void setColorEnhance(float v)     { m_colorEnhance = v; }

    [[nodiscard]] float denoiseStrength() const { return m_denoiseStrength; }
    [[nodiscard]] float sharpenAmount()   const { return m_sharpenAmount; }
    [[nodiscard]] float contrastBoost()   const { return m_contrastBoost; }
    [[nodiscard]] float colorEnhance()    const { return m_colorEnhance; }

signals:
    void modelLoaded(const QString& modelId);
    void modelUnloaded(const QString& modelId);
    void modelEnabledChanged(const QString& modelId, bool enabled);
    void processingStarted(const QString& modelId);
    void processingFinished(const QString& modelId, float elapsedMs);
    void processingError(const QString& modelId, const QString& error);
    void stateChanged(ai::AIProcessingState state);
    void resultReady(ai::AIProcessResult result);

private:
    friend class AIWorkerThread;

    void registerBuiltinModels();
    void detectBackendCapabilities();
    AIProcessResult processCPUFallback(const AIProcessRequest& request);
    AIProcessResult processComputeShader(const AIProcessRequest& request);
#ifdef HAVE_ONNX
    AIProcessResult processONNX(const AIProcessRequest& request);
    bool initOnnxSession(const QString& modelPath);
    void destroyOnnxSession();
#endif

    void setState(AIProcessingState state);

    bool                              m_initialized = false;
    AIBackend                         m_activeBackend = AIBackend::CPU;
    AIBackend                         m_preferredBackend = AIBackend::OpenGLCompute;
    AIProcessingState                 m_state = AIProcessingState::Idle;
    bool                              m_onnxAvailable = false;

    std::vector<AIModelInfo>          m_models;
    std::map<QString, bool>           m_loadedModels;  // modelId → loaded
    std::shared_ptr<gpu::GPUManager>  m_gpuManager;

    // Async worker thread
    std::unique_ptr<AIWorkerThread>   m_workerThread;

    // Processing params (for compute shader)
    float m_denoiseStrength = 0.0f;
    float m_sharpenAmount   = 0.0f;
    float m_contrastBoost   = 0.0f;
    float m_colorEnhance    = 0.0f;

    // ONNX Runtime session (conditionally compiled)
#ifdef HAVE_ONNX
    std::unique_ptr<Ort::Env>              m_ortEnv;
    std::unique_ptr<Ort::Session>          m_ortSession;
    std::unique_ptr<Ort::SessionOptions>   m_ortSessionOptions;
    std::vector<std::string>               m_ortInputNames;
    std::vector<std::string>               m_ortOutputNames;
    std::vector<int64_t>                   m_ortInputShape;
    QString                                m_ortLoadedModelPath;
#endif

    // Stats
    mutable QMutex                    m_statsMutex;
    std::atomic<int>                  m_framesProcessed{0};
    float                             m_totalLatencyMs  = 0.0f;
    float                             m_lastFrameTimeMs = 0.0f;
    QElapsedTimer                     m_fpsTimer;
    int                               m_fpsFrameCount   = 0;
    float                             m_currentFps      = 0.0f;
};

} // namespace ai