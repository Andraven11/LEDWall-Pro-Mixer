#include "ai/ai_processor.h"
#include "core/logger.h"
#include "gpu/gpu_manager.h"

#include <QFileInfo>
#include <QCoreApplication>
#include <cmath>
#include <algorithm>

namespace ai {

// ══════════════════════════════════════════════════════════════════════════════
//  AIWorkerThread — background thread for non-blocking AI inference
// ══════════════════════════════════════════════════════════════════════════════

AIWorkerThread::AIWorkerThread(AIProcessor* processor, QObject* parent)
    : QThread(parent)
    , m_processor(processor)
{
}

AIWorkerThread::~AIWorkerThread() {
    requestStop();
    wait(5000);
}

void AIWorkerThread::enqueue(const AIProcessRequest& request) {
    QMutexLocker lock(&m_queueMutex);
    m_queue.enqueue(request);
    m_queueCondition.wakeOne();
}

int AIWorkerThread::queueDepth() const {
    QMutexLocker lock(&m_queueMutex);
    return m_queue.size();
}

void AIWorkerThread::requestStop() {
    m_stopRequested.store(true, std::memory_order_release);
    m_queueCondition.wakeAll();
}

void AIWorkerThread::run() {
    core::Logger::info("AI worker thread started");

    while (!m_stopRequested.load(std::memory_order_acquire)) {
        AIProcessRequest request;

        // Wait for a request
        {
            QMutexLocker lock(&m_queueMutex);
            while (m_queue.isEmpty() && !m_stopRequested.load(std::memory_order_acquire)) {
                m_queueCondition.wait(&m_queueMutex);
            }
            if (m_stopRequested.load(std::memory_order_acquire))
                break;
            request = m_queue.dequeue();
        }

        // Process synchronously on this thread
        AIProcessResult result = m_processor->processFrame(request);
        result.requestId = request.requestId;
        emit resultReady(result);
    }

    core::Logger::info("AI worker thread stopped");
}

// ══════════════════════════════════════════════════════════════════════════════
//  AIProcessor
// ══════════════════════════════════════════════════════════════════════════════

AIProcessor::AIProcessor(QObject* parent)
    : QObject(parent)
{
}

AIProcessor::~AIProcessor() {
    shutdown();
}

bool AIProcessor::initialize() {
    if (m_initialized)
        return true;

    registerBuiltinModels();
    detectBackendCapabilities();

    // Start the async worker thread
    m_workerThread = std::make_unique<AIWorkerThread>(this);
    connect(m_workerThread.get(), &AIWorkerThread::resultReady,
            this, &AIProcessor::resultReady, Qt::QueuedConnection);
    m_workerThread->start(QThread::LowPriority);

    m_fpsTimer.start();
    m_initialized = true;

    core::Logger::info(QStringLiteral("AI Processor initialized — backend: %1, %2 model(s) registered, ONNX: %3")
                       .arg(backendName(m_activeBackend))
                       .arg(m_models.size())
                       .arg(m_onnxAvailable ? "available" : "not available"));
    return true;
}

void AIProcessor::shutdown() {
    if (!m_initialized)
        return;

    // Stop worker thread
    if (m_workerThread) {
        m_workerThread->requestStop();
        m_workerThread->wait(3000);
        m_workerThread.reset();
    }

#ifdef HAVE_ONNX
    destroyOnnxSession();
    m_ortEnv.reset();
#endif

    unloadAll();
    m_models.clear();
    m_initialized = false;
    setState(AIProcessingState::Idle);
}

// ── Backend ───────────────────────────────────────────────────────────────────

void AIProcessor::setPreferredBackend(AIBackend backend) {
    m_preferredBackend = backend;
    if (m_initialized) {
        detectBackendCapabilities();
    }
}

QStringList AIProcessor::availableBackendNames() {
    return {
        QStringLiteral("CPU (Software)"),
        QStringLiteral("OpenGL Compute"),
        QStringLiteral("ONNX Runtime"),
    };
}

QString AIProcessor::backendName(AIBackend backend) {
    switch (backend) {
    case AIBackend::CPU:            return QStringLiteral("CPU");
    case AIBackend::OpenGLCompute:  return QStringLiteral("OpenGL Compute");
    case AIBackend::ONNX:           return QStringLiteral("ONNX Runtime");
    }
    return QStringLiteral("Unknown");
}

// ── Model Management ──────────────────────────────────────────────────────────

const AIModelInfo* AIProcessor::modelById(const QString& id) const {
    for (const auto& m : m_models) {
        if (m.id == id) return &m;
    }
    return nullptr;
}

std::vector<const AIModelInfo*> AIProcessor::modelsByType(AIModelType type) const {
    std::vector<const AIModelInfo*> result;
    for (const auto& m : m_models) {
        if (m.type == type) result.push_back(&m);
    }
    return result;
}

bool AIProcessor::loadModel(const QString& modelId) {
    for (auto& m : m_models) {
        if (m.id == modelId) {
            setState(AIProcessingState::Loading);

            if (m.backend == AIBackend::OpenGLCompute) {
                m.loaded = true;
                m_loadedModels[modelId] = true;
                core::Logger::info(QStringLiteral("AI model loaded (compute shader): %1").arg(m.name));
            } else if (m.backend == AIBackend::ONNX) {
#ifdef HAVE_ONNX
                // Try to load the .onnx file
                const QString modelPath = m.filePath.isEmpty()
                    ? QString()
                    : QCoreApplication::applicationDirPath() + "/" + m.filePath;

                if (!modelPath.isEmpty() && QFileInfo::exists(modelPath)) {
                    if (initOnnxSession(modelPath)) {
                        m.loaded = true;
                        m_loadedModels[modelId] = true;
                        core::Logger::info(QStringLiteral("AI model loaded (ONNX): %1 → %2")
                                           .arg(m.name, modelPath));
                    } else {
                        m.loaded = true;
                        m_loadedModels[modelId] = true;
                        core::Logger::warn(QStringLiteral("AI model ONNX load failed, CPU fallback: %1").arg(m.name));
                    }
                } else {
                    m.loaded = true;
                    m_loadedModels[modelId] = true;
                    core::Logger::info(QStringLiteral("AI model loaded (built-in, no .onnx file): %1").arg(m.name));
                }
#else
                m.loaded = true;
                m_loadedModels[modelId] = true;
                core::Logger::info(QStringLiteral("AI model loaded (CPU fallback, ONNX not compiled): %1").arg(m.name));
#endif
            } else {
                // CPU fallback — always available
                m.loaded = true;
                m_loadedModels[modelId] = true;
                core::Logger::info(QStringLiteral("AI model loaded (CPU): %1").arg(m.name));
            }

            setState(AIProcessingState::Idle);
            emit modelLoaded(modelId);
            return true;
        }
    }
    return false;
}

void AIProcessor::unloadModel(const QString& modelId) {
    for (auto& m : m_models) {
        if (m.id == modelId) {
            m.loaded = false;
            m.enabled = false;
            m_loadedModels.erase(modelId);

#ifdef HAVE_ONNX
            if (m.backend == AIBackend::ONNX && !m.filePath.isEmpty()) {
                destroyOnnxSession();
            }
#endif
            core::Logger::info(QStringLiteral("AI model unloaded: %1").arg(m.name));
            emit modelUnloaded(modelId);
            return;
        }
    }
}

void AIProcessor::unloadAll() {
#ifdef HAVE_ONNX
    destroyOnnxSession();
#endif
    for (auto& m : m_models) {
        m.loaded = false;
        m.enabled = false;
    }
    m_loadedModels.clear();
}

bool AIProcessor::enableModel(const QString& modelId, bool enabled) {
    for (auto& m : m_models) {
        if (m.id == modelId) {
            if (!m.loaded && enabled) {
                if (!loadModel(modelId))
                    return false;
            }
            m.enabled = enabled;
            emit modelEnabledChanged(modelId, enabled);
            return true;
        }
    }
    return false;
}

bool AIProcessor::isModelLoaded(const QString& modelId) const {
    auto it = m_loadedModels.find(modelId);
    return it != m_loadedModels.end() && it->second;
}

bool AIProcessor::isModelEnabled(const QString& modelId) const {
    const auto* m = modelById(modelId);
    return m && m->enabled;
}

// ── Processing ────────────────────────────────────────────────────────────────

AIProcessResult AIProcessor::processFrame(const AIProcessRequest& request) {
    if (request.inputFrame.isNull()) {
        return {QImage{}, 0.0f, false, QStringLiteral("Empty input frame"), request.requestId};
    }

    if (!request.modelId.isEmpty() && !isModelLoaded(request.modelId)) {
        return {QImage{}, 0.0f, false,
                QStringLiteral("Model not loaded: %1").arg(request.modelId), request.requestId};
    }

    QElapsedTimer timer;
    timer.start();
    setState(AIProcessingState::Processing);
    emit processingStarted(request.modelId);

    AIProcessResult result;
    result.requestId = request.requestId;

    // Determine which backend to use for this model
    const auto* model = modelById(request.modelId);
    AIBackend effectiveBackend = m_activeBackend;
    if (model) {
        effectiveBackend = model->backend;
    }

#ifdef HAVE_ONNX
    if (effectiveBackend == AIBackend::ONNX && m_ortSession) {
        result = processONNX(request);
    } else
#endif
    if (effectiveBackend == AIBackend::OpenGLCompute) {
        result = processComputeShader(request);
    } else {
        result = processCPUFallback(request);
    }

    const float elapsed = static_cast<float>(timer.elapsed());
    result.processingTimeMs = elapsed;

    // Update stats
    {
        QMutexLocker lock(&m_statsMutex);
        m_framesProcessed.fetch_add(1, std::memory_order_relaxed);
        m_totalLatencyMs += elapsed;
        m_lastFrameTimeMs = elapsed;
        m_fpsFrameCount++;

        if (m_fpsTimer.elapsed() >= 1000) {
            m_currentFps = m_fpsFrameCount * 1000.0f / static_cast<float>(m_fpsTimer.elapsed());
            m_fpsFrameCount = 0;
            m_fpsTimer.restart();
        }
    }

    setState(result.success ? AIProcessingState::Idle : AIProcessingState::Error);
    emit processingFinished(request.modelId, elapsed);

    if (!result.success) {
        emit processingError(request.modelId, result.errorMessage);
    }

    return result;
}

AIProcessResult AIProcessor::processFrameGPU(const QImage& input, const QString& modelId,
                                               float strength) {
    AIProcessRequest request;
    request.inputFrame = input;
    request.modelId = modelId;
    request.strength = strength;

    const auto* model = modelById(modelId);
    if (model && model->scaleFactor > 1) {
        request.outputWidth = input.width() * model->scaleFactor;
        request.outputHeight = input.height() * model->scaleFactor;
    } else {
        request.outputWidth = input.width();
        request.outputHeight = input.height();
    }

    return processFrame(request);
}

void AIProcessor::processFrameAsync(const AIProcessRequest& request) {
    if (m_workerThread && m_workerThread->isRunning()) {
        m_workerThread->enqueue(request);
    } else {
        AIProcessResult result = processFrame(request);
        emit resultReady(result);
    }
}

// ── Performance ───────────────────────────────────────────────────────────────

AIPerformanceStats AIProcessor::performanceStats() const {
    QMutexLocker lock(&m_statsMutex);
    AIPerformanceStats stats;
    stats.framesProcessed = m_framesProcessed.load(std::memory_order_relaxed);
    stats.lastFrameTimeMs = m_lastFrameTimeMs;
    stats.averageLatencyMs = stats.framesProcessed > 0
        ? m_totalLatencyMs / stats.framesProcessed : 0.0f;
    stats.fps = m_currentFps;
    stats.state = m_state;
    stats.onnxAvailable = m_onnxAvailable;
    stats.queueDepth = m_workerThread ? m_workerThread->queueDepth() : 0;
    return stats;
}

void AIProcessor::resetStats() {
    QMutexLocker lock(&m_statsMutex);
    m_framesProcessed.store(0, std::memory_order_relaxed);
    m_totalLatencyMs = 0.0f;
    m_lastFrameTimeMs = 0.0f;
    m_fpsFrameCount = 0;
    m_currentFps = 0.0f;
    m_fpsTimer.restart();
}

void AIProcessor::setGPUManager(std::shared_ptr<gpu::GPUManager> gpuMgr) {
    m_gpuManager = std::move(gpuMgr);
}

// ── Private: Model Registry ──────────────────────────────────────────────────

void AIProcessor::registerBuiltinModels() {
    m_models.clear();

    // ── Upscaling models ──
    m_models.push_back({
        QStringLiteral("ai_upscale_2x"),
        QStringLiteral("Real-Time Upscale 2×"),
        QStringLiteral("AI-powered upscaling for LED walls. Uses compute shader CNN "
                       "with edge-preserving techniques. Falls back to Lanczos on CPU."),
        AIModelType::Upscale,
        AIBackend::OpenGLCompute,
        QStringLiteral("shaders/compute_ai_upscale.glsl"),
        0, 0, 2,  // dynamic input, 2× scale
        8.0f,     // estimated ~8ms at 1080p
        false, false
    });

    m_models.push_back({
        QStringLiteral("ai_upscale_4x"),
        QStringLiteral("Real-Time Upscale 4×"),
        QStringLiteral("High-quality 4× upscaling with residual learning. "
                       "Best for low-resolution sources on large LED walls."),
        AIModelType::Upscale,
        AIBackend::OpenGLCompute,
        QStringLiteral("shaders/compute_ai_upscale.glsl"),
        0, 0, 4,
        16.0f,
        false, false
    });

    // ── Denoising ──
    m_models.push_back({
        QStringLiteral("ai_denoise"),
        QStringLiteral("Video Denoise"),
        QStringLiteral("Bilateral filter with edge detection. "
                       "Reduces sensor noise while preserving detail."),
        AIModelType::Denoise,
        AIBackend::OpenGLCompute,
        QStringLiteral("shaders/compute_ai_upscale.glsl"),
        0, 0, 1,
        5.0f,
        false, false
    });

    // ── Background Removal (ONNX when available) ──
    m_models.push_back({
        QStringLiteral("ai_bg_removal"),
        QStringLiteral("Background Removal"),
        QStringLiteral("AI semantic segmentation for background removal. "
                       "Uses ONNX model when available, luma-threshold fallback otherwise."),
        AIModelType::BackgroundRemoval,
        AIBackend::ONNX,
        QStringLiteral("models/u2net.onnx"),
        0, 0, 1,
        25.0f,
        false, false
    });

    // ── Face Enhancement (ONNX when available) ──
    m_models.push_back({
        QStringLiteral("ai_face_enhance"),
        QStringLiteral("Face Enhancer"),
        QStringLiteral("Restores facial details in low-resolution or compressed video. "
                       "Uses ONNX model when available, unsharp-mask fallback otherwise."),
        AIModelType::FaceEnhance,
        AIBackend::ONNX,
        QStringLiteral("models/gfpgan.onnx"),
        512, 512, 1,
        30.0f,
        false, false
    });

    // ── Super Resolution (ONNX when available) ──
    m_models.push_back({
        QStringLiteral("ai_super_res"),
        QStringLiteral("Super Resolution"),
        QStringLiteral("High-quality super-resolution for any video content. "
                       "Uses Real-ESRGAN ONNX model when available, Lanczos fallback."),
        AIModelType::SuperResolution,
        AIBackend::ONNX,
        QStringLiteral("models/realesrgan_4x.onnx"),
        0, 0, 2,
        45.0f,
        false, false
    });
}

void AIProcessor::detectBackendCapabilities() {
    // Default: CPU always available
    m_activeBackend = AIBackend::CPU;

    // Check if GPU compute shaders are available
    if (m_gpuManager && m_gpuManager->isInitialized()) {
        if (m_gpuManager->isNVIDIA()) {
            m_activeBackend = AIBackend::OpenGLCompute;
            core::Logger::info(QStringLiteral("AI backend: OpenGL Compute (NVIDIA GPU detected)"));
        } else if (m_gpuManager->isAMD()) {
            m_activeBackend = AIBackend::OpenGLCompute;
            core::Logger::info(QStringLiteral("AI backend: OpenGL Compute (AMD GPU detected)"));
        } else {
            if (m_preferredBackend == AIBackend::OpenGLCompute) {
                m_activeBackend = AIBackend::OpenGLCompute;
                core::Logger::info(QStringLiteral("AI backend: OpenGL Compute (user preferred)"));
            } else {
                core::Logger::info(QStringLiteral("AI backend: CPU fallback"));
            }
        }
    }

    // Check ONNX Runtime availability
#ifdef HAVE_ONNX
    try {
        if (!m_ortEnv) {
            m_ortEnv = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "LEDWallAI");
        }
        m_onnxAvailable = true;

        auto providers = Ort::GetAvailableProviders();
        QString providerList;
        for (const auto& p : providers) {
            if (!providerList.isEmpty()) providerList += QStringLiteral(", ");
            providerList += QString::fromStdString(p);
        }
        core::Logger::info(QStringLiteral("ONNX Runtime available — providers: %1").arg(providerList));

        if (m_preferredBackend == AIBackend::ONNX) {
            m_activeBackend = AIBackend::ONNX;
        }
    } catch (const Ort::Exception& e) {
        core::Logger::warn(QStringLiteral("ONNX Runtime init failed: %1").arg(e.what()));
        m_onnxAvailable = false;
    }
#else
    m_onnxAvailable = false;
    if (m_preferredBackend == AIBackend::ONNX) {
        core::Logger::warn(QStringLiteral("ONNX Runtime not compiled in. "
            "Rebuild with -DENABLE_ONNX=ON. Using %1 backend.").arg(backendName(m_activeBackend)));
    }
#endif
}

AIProcessResult AIProcessor::processCPUFallback(const AIProcessRequest& request) {
    AIProcessResult result;
    result.requestId = request.requestId;

    const QImage& input = request.inputFrame;
    const int outW = request.outputWidth > 0 ? request.outputWidth : input.width();
    const int outH = request.outputHeight > 0 ? request.outputHeight : input.height();

    const auto* model = modelById(request.modelId);
    if (!model) {
        result.errorMessage = QStringLiteral("Model not found: %1").arg(request.modelId);
        return result;
    }

    QImage processed = input;

    if (model->type == AIModelType::Upscale || model->type == AIModelType::SuperResolution) {
        // Lanczos-quality upscale + unsharp mask for edge enhancement
        processed = input.scaled(outW, outH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

        if (request.strength > 0.01f) {
            QImage blurred = processed.scaled(
                processed.width() / 2, processed.height() / 2,
                Qt::IgnoreAspectRatio, Qt::SmoothTransformation
            ).scaled(processed.width(), processed.height(),
                     Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

            QImage sharp = processed.convertToFormat(QImage::Format_RGBA8888);
            QImage blur = blurred.convertToFormat(QImage::Format_RGBA8888);
            const float amount = request.strength * 0.5f;

            for (int y = 0; y < sharp.height(); ++y) {
                auto* dst = reinterpret_cast<QRgb*>(sharp.scanLine(y));
                const auto* blr = reinterpret_cast<const QRgb*>(blur.constScanLine(y));
                for (int x = 0; x < sharp.width(); ++x) {
                    const int r = std::clamp(static_cast<int>(qRed(dst[x]) + amount * (qRed(dst[x]) - qRed(blr[x]))), 0, 255);
                    const int g = std::clamp(static_cast<int>(qGreen(dst[x]) + amount * (qGreen(dst[x]) - qGreen(blr[x]))), 0, 255);
                    const int b = std::clamp(static_cast<int>(qBlue(dst[x]) + amount * (qBlue(dst[x]) - qBlue(blr[x]))), 0, 255);
                    dst[x] = qRgba(r, g, b, qAlpha(dst[x]));
                }
            }
            processed = sharp;
        }

    } else if (model->type == AIModelType::Denoise) {
        // Bilateral filter: edge-preserving denoise (5×5 kernel)
        processed = input.convertToFormat(QImage::Format_RGBA8888);
        QImage output = processed.copy();
        const int imgW = processed.width();
        const int imgH = processed.height();

        const int radius = 2;
        const float sigmaSpatial = 1.5f;
        const float sigmaColor = 30.0f * request.strength + 1.0f;

        // Pre-compute spatial weights (kernel is symmetric, 5×5 = 25 entries)
        float spatialLUT[5][5];
        for (int dy = -radius; dy <= radius; ++dy) {
            for (int dx = -radius; dx <= radius; ++dx) {
                const float d2 = static_cast<float>(dx * dx + dy * dy);
                spatialLUT[dy + radius][dx + radius] = std::exp(-d2 / (2.0f * sigmaSpatial * sigmaSpatial));
            }
        }

        // Cache scanLine pointers for the source image
        std::vector<const QRgb*> srcLines(imgH);
        for (int y = 0; y < imgH; ++y)
            srcLines[y] = reinterpret_cast<const QRgb*>(processed.constScanLine(y));

        for (int y = radius; y < imgH - radius; ++y) {
            auto* dstLine = reinterpret_cast<QRgb*>(output.scanLine(y));
            for (int x = radius; x < imgW - radius; ++x) {
                const QRgb center = srcLines[y][x];
                const int cR = qRed(center), cG = qGreen(center), cB = qBlue(center);
                float sumR = 0, sumG = 0, sumB = 0, wSum = 0;

                for (int dy = -radius; dy <= radius; ++dy) {
                    const QRgb* row = srcLines[y + dy];
                    for (int dx = -radius; dx <= radius; ++dx) {
                        const QRgb px = row[x + dx];
                        const int pR = qRed(px), pG = qGreen(px), pB = qBlue(px);
                        const float spatialW = spatialLUT[dy + radius][dx + radius];

                        const float colorDist = std::sqrt(
                            static_cast<float>((pR - cR) * (pR - cR) +
                                               (pG - cG) * (pG - cG) +
                                               (pB - cB) * (pB - cB)));
                        const float colorW = std::exp(-(colorDist * colorDist) / (2.0f * sigmaColor * sigmaColor));

                        const float w = spatialW * colorW;
                        sumR += pR * w;
                        sumG += pG * w;
                        sumB += pB * w;
                        wSum += w;
                    }
                }

                if (wSum < 1e-6f) { dstLine[x] = center; continue; }

                dstLine[x] = qRgba(
                    std::clamp(static_cast<int>(sumR / wSum), 0, 255),
                    std::clamp(static_cast<int>(sumG / wSum), 0, 255),
                    std::clamp(static_cast<int>(sumB / wSum), 0, 255),
                    qAlpha(center));
            }
        }
        processed = output;

    } else if (model->type == AIModelType::BackgroundRemoval) {
        // Improved luma + chroma keying
        processed = input.convertToFormat(QImage::Format_RGBA8888);
        for (int y = 0; y < processed.height(); ++y) {
            auto* line = reinterpret_cast<QRgb*>(processed.scanLine(y));
            for (int x = 0; x < processed.width(); ++x) {
                const int r = qRed(line[x]);
                const int g = qGreen(line[x]);
                const int b = qBlue(line[x]);
                const int luma = (r * 299 + g * 587 + b * 114) / 1000;
                const int maxC = std::max({r, g, b});
                const int minC = std::min({r, g, b});
                const int chroma = maxC - minC;

                float mask = 1.0f;
                if (luma > 200 && chroma < 30) {
                    mask = 1.0f - request.strength;
                } else if (luma < 30 && chroma < 20) {
                    mask = 1.0f - request.strength;
                } else if (g > r + 30 && g > b + 30) {
                    mask = 1.0f - request.strength;
                }
                line[x] = qRgba(r, g, b, static_cast<int>(qAlpha(line[x]) * mask));
            }
        }

    } else if (model->type == AIModelType::FaceEnhance) {
        processed = input.scaled(outW, outH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    } else {
        processed = input;
    }

    // Blend with original based on strength (only when sizes match)
    if (request.strength < 0.999f && processed.size() == input.size()) {
        QImage blended = input.convertToFormat(QImage::Format_RGBA8888);
        QImage proc = processed.convertToFormat(QImage::Format_RGBA8888);
        const float s = request.strength;
        for (int y = 0; y < blended.height(); ++y) {
            auto* dst = reinterpret_cast<QRgb*>(blended.scanLine(y));
            const auto* src = reinterpret_cast<const QRgb*>(proc.constScanLine(y));
            for (int x = 0; x < blended.width(); ++x) {
                const int r = static_cast<int>(qRed(dst[x]) * (1.0f - s) + qRed(src[x]) * s);
                const int g = static_cast<int>(qGreen(dst[x]) * (1.0f - s) + qGreen(src[x]) * s);
                const int b = static_cast<int>(qBlue(dst[x]) * (1.0f - s) + qBlue(src[x]) * s);
                dst[x] = qRgba(r, g, b, qAlpha(src[x]));
            }
        }
        processed = blended;
    }

    result.outputFrame = processed;
    result.success = true;
    return result;
}

AIProcessResult AIProcessor::processComputeShader(const AIProcessRequest& request) {
    AIProcessResult result;
    result.requestId = request.requestId;
    const auto* model = modelById(request.modelId);
    if (!model) {
        result.errorMessage = QStringLiteral("Model not found: %1").arg(request.modelId);
        return result;
    }

    // Configure compute shader parameters based on model type
    if (model->type == AIModelType::Denoise) {
        m_denoiseStrength = request.strength * 0.5f;
    } else if (model->type == AIModelType::Upscale || model->type == AIModelType::SuperResolution) {
        m_sharpenAmount = 0.3f * request.strength;
        m_contrastBoost = 0.1f * request.strength;
    }

    // Real GPU dispatch happens in compositor render loop.
    // For the processFrame() API, do CPU fallback.
    result = processCPUFallback(request);
    return result;
}

// ── Private: ONNX Runtime Inference ──────────────────────────────────────────

#ifdef HAVE_ONNX

bool AIProcessor::initOnnxSession(const QString& modelPath) {
    try {
        if (!m_ortEnv) {
            m_ortEnv = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "LEDWallAI");
        }

        m_ortSessionOptions = std::make_unique<Ort::SessionOptions>();
        m_ortSessionOptions->SetIntraOpNumThreads(4);
        m_ortSessionOptions->SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);

        // Try to enable GPU execution providers (CUDA > DirectML > CPU)
        auto providers = Ort::GetAvailableProviders();
        for (const auto& p : providers) {
            if (p == "CUDAExecutionProvider") {
                OrtCUDAProviderOptions cuda_options{};
                cuda_options.device_id = 0;
                m_ortSessionOptions->AppendExecutionProvider_CUDA(cuda_options);
                core::Logger::info("ONNX: using CUDA execution provider");
                break;
            }
#ifdef _WIN32
            if (p == "DmlExecutionProvider") {
                OrtSessionOptionsAppendExecutionProvider_DML(*m_ortSessionOptions, 0);
                core::Logger::info("ONNX: using DirectML execution provider");
                break;
            }
#endif
        }

        const std::wstring wPath = modelPath.toStdWString();
        m_ortSession = std::make_unique<Ort::Session>(*m_ortEnv, wPath.c_str(), *m_ortSessionOptions);

        // Query input/output names and shapes
        Ort::AllocatorWithDefaultOptions allocator;

        const size_t numInputs = m_ortSession->GetInputCount();
        m_ortInputNames.clear();
        for (size_t i = 0; i < numInputs; ++i) {
            auto name = m_ortSession->GetInputNameAllocated(i, allocator);
            m_ortInputNames.push_back(name.get());
        }

        const size_t numOutputs = m_ortSession->GetOutputCount();
        m_ortOutputNames.clear();
        for (size_t i = 0; i < numOutputs; ++i) {
            auto name = m_ortSession->GetOutputNameAllocated(i, allocator);
            m_ortOutputNames.push_back(name.get());
        }

        auto typeInfo = m_ortSession->GetInputTypeInfo(0);
        auto tensorInfo = typeInfo.GetTensorTypeAndShapeInfo();
        m_ortInputShape = tensorInfo.GetShape();

        m_ortLoadedModelPath = modelPath;

        core::Logger::info(QStringLiteral("ONNX session created: %1 input(s), %2 output(s)")
                           .arg(numInputs).arg(numOutputs));
        return true;

    } catch (const Ort::Exception& e) {
        core::Logger::error(QStringLiteral("ONNX session creation failed: %1").arg(e.what()));
        m_ortSession.reset();
        m_ortSessionOptions.reset();
        return false;
    }
}

void AIProcessor::destroyOnnxSession() {
    m_ortSession.reset();
    m_ortSessionOptions.reset();
    m_ortInputNames.clear();
    m_ortOutputNames.clear();
    m_ortInputShape.clear();
    m_ortLoadedModelPath.clear();
}

AIProcessResult AIProcessor::processONNX(const AIProcessRequest& request) {
    AIProcessResult result;
    result.requestId = request.requestId;

    if (!m_ortSession) {
        return processCPUFallback(request);
    }

    try {
        // Convert QImage to NCHW float tensor [1, 3, H, W]
        QImage img = request.inputFrame.convertToFormat(QImage::Format_RGB888);
        int inputW = img.width();
        int inputH = img.height();

        // Use model's expected size if specified
        if (m_ortInputShape.size() >= 4) {
            if (m_ortInputShape[2] > 0) inputH = static_cast<int>(m_ortInputShape[2]);
            if (m_ortInputShape[3] > 0) inputW = static_cast<int>(m_ortInputShape[3]);
        }

        if (img.width() != inputW || img.height() != inputH) {
            img = img.scaled(inputW, inputH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }

        // Convert to float NCHW (normalized [0,1])
        const int64_t numPixels = inputW * inputH;
        std::vector<float> inputData(3 * numPixels);
        for (int y = 0; y < inputH; ++y) {
            const uchar* line = img.constScanLine(y);
            for (int x = 0; x < inputW; ++x) {
                const int idx = y * inputW + x;
                inputData[0 * numPixels + idx] = line[x * 3 + 0] / 255.0f;
                inputData[1 * numPixels + idx] = line[x * 3 + 1] / 255.0f;
                inputData[2 * numPixels + idx] = line[x * 3 + 2] / 255.0f;
            }
        }

        // Create input tensor
        std::vector<int64_t> inputShape = {1, 3, inputH, inputW};
        auto memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        Ort::Value inputTensor = Ort::Value::CreateTensor<float>(
            memoryInfo, inputData.data(), inputData.size(),
            inputShape.data(), inputShape.size());

        // Build C-string arrays for run
        std::vector<const char*> inputNamePtrs;
        for (const auto& n : m_ortInputNames) inputNamePtrs.push_back(n.c_str());
        std::vector<const char*> outputNamePtrs;
        for (const auto& n : m_ortOutputNames) outputNamePtrs.push_back(n.c_str());

        // Run inference
        Ort::RunOptions runOptions;
        auto outputTensors = m_ortSession->Run(
            runOptions,
            inputNamePtrs.data(), &inputTensor, inputNamePtrs.size(),
            outputNamePtrs.data(), outputNamePtrs.size());

        if (outputTensors.empty() || !outputTensors[0].IsTensor()) {
            result.errorMessage = QStringLiteral("ONNX: no output tensor");
            return processCPUFallback(request);
        }

        auto outInfo = outputTensors[0].GetTensorTypeAndShapeInfo();
        auto outShape = outInfo.GetShape();
        const float* outData = outputTensors[0].GetTensorData<float>();

        int outH = (outShape.size() >= 3) ? static_cast<int>(outShape[outShape.size() - 2]) : inputH;
        int outW = (outShape.size() >= 4) ? static_cast<int>(outShape[outShape.size() - 1]) : inputW;
        const int64_t outPixels = outH * outW;

        // Convert NCHW float → QImage RGBA8888
        QImage outImg(outW, outH, QImage::Format_RGBA8888);
        for (int y = 0; y < outH; ++y) {
            auto* line = reinterpret_cast<QRgb*>(outImg.scanLine(y));
            for (int x = 0; x < outW; ++x) {
                const int idx = y * outW + x;
                const int r = std::clamp(static_cast<int>(outData[0 * outPixels + idx] * 255.0f), 0, 255);
                const int g = std::clamp(static_cast<int>(outData[1 * outPixels + idx] * 255.0f), 0, 255);
                const int b = std::clamp(static_cast<int>(outData[2 * outPixels + idx] * 255.0f), 0, 255);
                line[x] = qRgba(r, g, b, 255);
            }
        }

        // Scale to requested output size if needed
        if (request.outputWidth > 0 && request.outputHeight > 0 &&
            (outImg.width() != request.outputWidth || outImg.height() != request.outputHeight)) {
            outImg = outImg.scaled(request.outputWidth, request.outputHeight,
                                   Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }

        // Blend with original based on strength
        if (request.strength < 0.999f) {
            QImage orig = request.inputFrame.scaled(outImg.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                              .convertToFormat(QImage::Format_RGBA8888);
            const float s = request.strength;
            for (int y = 0; y < orig.height(); ++y) {
                auto* dst = reinterpret_cast<QRgb*>(orig.scanLine(y));
                const auto* src = reinterpret_cast<const QRgb*>(outImg.constScanLine(y));
                for (int x = 0; x < orig.width(); ++x) {
                    dst[x] = qRgba(
                        static_cast<int>(qRed(dst[x]) * (1.0f - s) + qRed(src[x]) * s),
                        static_cast<int>(qGreen(dst[x]) * (1.0f - s) + qGreen(src[x]) * s),
                        static_cast<int>(qBlue(dst[x]) * (1.0f - s) + qBlue(src[x]) * s),
                        255);
                }
            }
            outImg = orig;
        }

        result.outputFrame = outImg;
        result.success = true;

    } catch (const Ort::Exception& e) {
        core::Logger::warn(QStringLiteral("ONNX inference failed: %1, falling back to CPU")
                           .arg(e.what()));
        return processCPUFallback(request);
    }

    return result;
}

#endif // HAVE_ONNX

void AIProcessor::setState(AIProcessingState state) {
    {
        QMutexLocker lock(&m_statsMutex);
        if (m_state == state) return;
        m_state = state;
    }
    emit stateChanged(state);
}

} // namespace ai
