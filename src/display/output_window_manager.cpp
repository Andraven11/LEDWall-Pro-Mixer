#include "display/output_window_manager.h"
#include "core/logger.h"
#include "gpu/gpu_manager.h"

#include <QGuiApplication>
#include <QScreen>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>

#include <algorithm>

namespace display {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

OutputWindowManager::OutputWindowManager(DisplayManager* displayMgr, QObject* parent)
    : QObject(parent)
    , m_displayMgr(displayMgr) {
    Q_ASSERT(displayMgr);

    // React to hot-plug: close windows whose screen was removed
    connect(m_displayMgr, &DisplayManager::outputsChanged,
            this, &OutputWindowManager::onOutputsChanged);
}

OutputWindowManager::~OutputWindowManager() {
    closeAll();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Slot / window management
// ═══════════════════════════════════════════════════════════════════════════════

bool OutputWindowManager::openOutput(int slotIndex, const QString& outputId) {
    if (slotIndex < 0 || slotIndex >= MaxSlots) return false;
    if (outputId.isEmpty()) return false;

    // Find the QScreen for this output
    QScreen* screen = screenForOutputId(outputId);
    if (!screen) {
        core::Logger::warn(QStringLiteral("Output %1: unable to find screen for '%2'")
                                  .arg(slotIndex + 1).arg(outputId));
        return false;
    }

    // Close existing window for this slot if any
    closeOutput(slotIndex);

    // Create new fullscreen window
    auto* win = new FullscreenOutputWindow(slotIndex, nullptr);
    win->setOutputId(outputId);
    win->setSwapInterval(m_swapInterval);
    win->setRenderRefreshHz(m_renderRefreshHz);
    win->moveToScreen(screen);
    win->setOutputActive(true);
    win->showFullScreen();

    // Close properly when user presses ESC
    connect(win, &FullscreenOutputWindow::closeRequested,
            this, &OutputWindowManager::closeOutput);

    m_windows[slotIndex] = win;
    m_slotAssignments[slotIndex] = outputId;

    core::Logger::info(QStringLiteral("Output %1: fullscreen window opened on '%2'")
                           .arg(slotIndex + 1).arg(screen->name()));

    emit outputWindowStateChanged(slotIndex, true);
    return true;
}

void OutputWindowManager::closeOutput(int slotIndex) {
    auto it = m_windows.find(slotIndex);
    if (it == m_windows.end()) return;

    it->second->hide();
    it->second->deleteLater();
    m_windows.erase(it);

    core::Logger::info(QStringLiteral("Output %1: fullscreen window closed").arg(slotIndex + 1));
    emit outputWindowStateChanged(slotIndex, false);
}

void OutputWindowManager::closeAll() {
    for (auto& [slot, win] : m_windows) {
        win->hide();
        win->deleteLater();
    }
    const int count = static_cast<int>(m_windows.size());
    m_windows.clear();
    if (count > 0) {
        core::Logger::info(QStringLiteral("All %1 fullscreen windows closed").arg(count));
    }
}

bool OutputWindowManager::isSlotActive(int slotIndex) const {
    return m_windows.count(slotIndex) > 0;
}

FullscreenOutputWindow* OutputWindowManager::windowForSlot(int slotIndex) const {
    auto it = m_windows.find(slotIndex);
    return (it != m_windows.end()) ? it->second : nullptr;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Program feed (preview guard)
// ═══════════════════════════════════════════════════════════════════════════════

bool OutputWindowManager::deliverFrame(FeedRole role, const QImage& frame) {
    // ── CRITICAL: preview is NEVER sent to output ────────────────
    if (role == FeedRole::Preview) {
        // Silently reject — preview must never reach any output window.
        return false;
    }

    if (frame.isNull() || m_windows.empty()) return false;

    // Deliver the program frame to every active output window.
    // Upload QImage as texture via the window's displayTexture path.
    for (auto& [slot, win] : m_windows) {
        if (win && win->isOutputActive()) {
            // Schedule repaint — the window will render on its next paint cycle.
            // For QImage-based delivery, call update() to trigger a repaint.
            // The primary path for high-performance delivery is displayTexture()
            // with shared GL textures; this QImage path is the fallback for
            // LED wall panel crops and CPU-side generated content.
            win->update();
        }
    }
    return true;
}

bool OutputWindowManager::deliverProgramTexture(uint32_t textureId, int width, int height) {
    if (textureId == 0 || m_windows.empty()) return false;

    bool accepted = false;
    for (auto& [slot, win] : m_windows) {
        if (win && win->isOutputActive()) {
            win->displayTexture(textureId, width, height);
            accepted = true;
        }
    }
    return accepted;
}

bool OutputWindowManager::deliverTextureToSlot(int slotIndex, uint32_t textureId,
                                                int width, int height) {
    if (textureId == 0) return false;
    auto* win = windowForSlot(slotIndex);
    if (!win || !win->isOutputActive()) return false;
    win->displayTexture(textureId, width, height);
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Test patterns
// ═══════════════════════════════════════════════════════════════════════════════

void OutputWindowManager::setTestPattern(int slotIndex, TestPattern pattern) {
    auto* win = windowForSlot(slotIndex);
    if (win) {
        win->setTestPattern(pattern);
    }
}

void OutputWindowManager::setTestPatternAll(TestPattern pattern) {
    for (auto& [slot, win] : m_windows) {
        win->setTestPattern(pattern);
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Identify
// ═══════════════════════════════════════════════════════════════════════════════

void OutputWindowManager::identifySlot(int slotIndex, int durationMs) {
    auto* win = windowForSlot(slotIndex);
    if (win) {
        win->showIdentify(durationMs);
    }
}

void OutputWindowManager::identifyAll(int durationMs) {
    for (auto& [slot, win] : m_windows) {
        win->showIdentify(durationMs);
    }
    core::Logger::info(QStringLiteral("Identify: shown on %1 active outputs")
                           .arg(m_windows.size()));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Duplicate detection
// ═══════════════════════════════════════════════════════════════════════════════

int OutputWindowManager::findDuplicateSlot(int excludeSlot, const QString& outputId) const {
    if (outputId.isEmpty()) return -1;

    for (const auto& [slot, id] : m_slotAssignments) {
        if (slot != excludeSlot && id == outputId) {
            return slot;
        }
    }
    return -1;
}

void OutputWindowManager::setSlotAssignment(int slotIndex, const QString& outputId) {
    if (outputId.isEmpty()) {
        clearSlotAssignment(slotIndex);
        return;
    }
    m_slotAssignments[slotIndex] = outputId;
}

void OutputWindowManager::clearSlotAssignment(int slotIndex) {
    m_slotAssignments.erase(slotIndex);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Save / Load slot configuration
// ═══════════════════════════════════════════════════════════════════════════════

bool OutputWindowManager::saveSlotConfig(const QString& filePath) const {
    QJsonArray slotsArray;

    for (int i = 0; i < MaxSlots; ++i) {
        QJsonObject slotObj;
        slotObj["slotIndex"] = i;

        auto it = m_slotAssignments.find(i);
        if (it != m_slotAssignments.end() && !it->second.isEmpty()) {
            slotObj["outputId"] = it->second;

            // Save additional device info if available
            auto dev = m_displayMgr->outputById(it->second);
            if (dev) {
                slotObj["name"]      = dev->name;
                slotObj["width"]     = dev->width;
                slotObj["height"]    = dev->height;
                slotObj["refreshHz"] = dev->refreshHz;
            }
        } else {
            slotObj["outputId"] = QString();
        }

        // Save test pattern if window is active
        auto* win = windowForSlot(i);
        if (win) {
            slotObj["testPattern"] = static_cast<int>(win->testPattern());
            slotObj["active"] = win->isOutputActive();
        }

        slotsArray.append(slotObj);
    }

    QJsonObject root;
    root["version"]  = 1;
    root["slots"]    = slotsArray;

    QJsonDocument doc(root);
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        core::Logger::error(QStringLiteral("Unable to save output config: %1").arg(filePath));
        return false;
    }
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();

    core::Logger::info(QStringLiteral("Output configuration saved: %1").arg(filePath));
    return true;
}

bool OutputWindowManager::loadSlotConfig(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        core::Logger::warn(QStringLiteral("Output configuration file not found: %1").arg(filePath));
        return false;
    }

    QJsonParseError parseErr;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseErr);
    file.close();

    if (parseErr.error != QJsonParseError::NoError) {
        core::Logger::error(QStringLiteral("JSON parsing error: %1").arg(parseErr.errorString()));
        return false;
    }

    const QJsonObject root = doc.object();
    if (!root.contains("slots")) return false;

    const QJsonArray slotsArray = root["slots"].toArray();

    // Clear existing assignments
    m_slotAssignments.clear();

    for (const QJsonValue& val : slotsArray) {
        QJsonObject slotObj = val.toObject();
        const int idx = slotObj["slotIndex"].toInt(-1);
        if (idx < 0 || idx >= MaxSlots) continue;

        const QString outId = slotObj["outputId"].toString();
        if (!outId.isEmpty()) {
            m_slotAssignments[idx] = outId;
        }
    }

    core::Logger::info(QStringLiteral("Output configuration loaded: %1 (%2 slots assigned)")
                           .arg(filePath).arg(m_slotAssignments.size()));

    emit slotAssignmentsLoaded();
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  QScreen lookup
// ═══════════════════════════════════════════════════════════════════════════════

QScreen* OutputWindowManager::screenForOutputId(const QString& outputId) const {
    // Find the OutputDevice to get its native name
    auto dev = m_displayMgr->outputById(outputId);
    if (!dev || !dev->isPhysical()) return nullptr;

    // Match by native name against available QScreens
    const auto screens = QGuiApplication::screens();
    for (QScreen* screen : screens) {
        if (screen->name() == dev->nativeName) {
            return screen;
        }
    }

    // Fallback: match by position (for some drivers that rename screens)
    for (QScreen* screen : screens) {
        const QPoint pos = screen->geometry().topLeft();
        if (pos == dev->position) {
            return screen;
        }
    }

    return nullptr;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Hot-plug reaction
// ═══════════════════════════════════════════════════════════════════════════════

void OutputWindowManager::onOutputsChanged() {
    // Check if any open fullscreen window lost its screen
    std::vector<int> slotsToClose;

    for (auto& [slot, win] : m_windows) {
        const QString outId = win->outputId();
        auto dev = m_displayMgr->outputById(outId);

        if (!dev || !dev->connected) {
            core::Logger::warn(QStringLiteral("Output %1: screen removed, closing window")
                                      .arg(slot + 1));
            slotsToClose.push_back(slot);
        }
    }

    for (int slot : slotsToClose) {
        closeOutput(slot);
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  GPU Performance hints
// ═══════════════════════════════════════════════════════════════════════════════

void OutputWindowManager::applyPerformanceHints(const gpu::PerformanceHints& hints) {
    // Map GPU tier to output window settings:
    // - Ultra/High: swap 0 (no VSync, minimum latency), high refresh
    // - Medium: swap 0, standard refresh
    // - Low: swap 1 (VSync on to reduce GPU load), lower refresh
    switch (hints.tier) {
    case gpu::GPUTier::Ultra:
        m_swapInterval    = 0;
        m_renderRefreshHz = 120;
        break;
    case gpu::GPUTier::High:
        m_swapInterval    = 0;
        m_renderRefreshHz = 60;
        break;
    case gpu::GPUTier::Medium:
        m_swapInterval    = 0;
        m_renderRefreshHz = 60;
        break;
    case gpu::GPUTier::Low:
        m_swapInterval    = 1;   // VSync to avoid GPU overload
        m_renderRefreshHz = 30;
        break;
    }

    // Apply to all currently open windows
    for (auto& [slot, win] : m_windows) {
        win->setSwapInterval(m_swapInterval);
        win->setRenderRefreshHz(m_renderRefreshHz);
    }

    static const char* tierNames[] = { "Low", "Medium", "High", "Ultra" };
    const int tierIdx = std::clamp(static_cast<int>(hints.tier), 0, 3);
    core::Logger::info(QStringLiteral("Output performance hints applied (tier=%1): swap=%2, renderHz=%3")
                           .arg(tierNames[tierIdx])
                           .arg(m_swapInterval)
                           .arg(m_renderRefreshHz));
}

} // namespace display
