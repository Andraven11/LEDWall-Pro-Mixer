#include "display/led_wall_mapper.h"
#include "display/led_controller_profiles.h"
#include "core/logger.h"

#include <QMutexLocker>
#include <QJsonDocument>
#include <QFile>

#include <algorithm>
#include <numeric>

namespace display {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / destruction
// ═══════════════════════════════════════════════════════════════════════════════

LEDWallMapper::LEDWallMapper(QObject* parent)
    : QObject(parent) {
}

LEDWallMapper::~LEDWallMapper() = default;

// ═══════════════════════════════════════════════════════════════════════════════
//  Wall canvas
// ═══════════════════════════════════════════════════════════════════════════════

void LEDWallMapper::setWallResolution(int width, int height) {
    width  = std::max(1, width);
    height = std::max(1, height);

    {
        QMutexLocker lock(&m_mutex);
        if (m_wallWidth == width && m_wallHeight == height) return;
        m_wallWidth  = width;
        m_wallHeight = height;
    }

    core::Logger::info(QStringLiteral("LEDWallMapper: wall resolution set to %1×%2")
                           .arg(width).arg(height));
    emit wallResolutionChanged(width, height);
    emit layoutChanged();
}

void LEDWallMapper::autoCalculateWallResolution() {
    int newW = 0;
    int newH = 0;
    bool changed = false;

    {
        QMutexLocker lock(&m_mutex);
        if (m_panels.empty()) return;

        int maxX = 0;
        int maxY = 0;
        for (const auto& p : m_panels) {
            maxX = std::max(maxX, p.x + p.width);
            maxY = std::max(maxY, p.y + p.height);
        }

        if (maxX > 0 && maxY > 0 && (maxX != m_wallWidth || maxY != m_wallHeight)) {
            m_wallWidth  = maxX;
            m_wallHeight = maxY;
            newW = maxX;
            newH = maxY;
            changed = true;
        }
    } // mutex released before signals

    if (changed) {
        core::Logger::info(QStringLiteral("LEDWallMapper: auto-calculated wall resolution %1×%2")
                               .arg(newW).arg(newH));
        emit wallResolutionChanged(newW, newH);
        emit layoutChanged();
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Panel management
// ═══════════════════════════════════════════════════════════════════════════════

int LEDWallMapper::addPanel(const PanelConfig& config) {
    int assignedId;
    {
        QMutexLocker lock(&m_mutex);
        PanelConfig panel = config;
        panel.id = m_nextPanelId++;
        if (panel.name.isEmpty()) {
            panel.name = QStringLiteral("Panel %1").arg(panel.id);
        }
        assignedId = panel.id;
        m_panels.push_back(panel);
    }

    core::Logger::info(QStringLiteral("LEDWallMapper: added panel %1 (%2×%3 at %4,%5)")
                           .arg(assignedId).arg(config.width).arg(config.height)
                           .arg(config.x).arg(config.y));
    emit panelAdded(assignedId);
    emit layoutChanged();
    return assignedId;
}

bool LEDWallMapper::removePanel(int panelId) {
    {
        QMutexLocker lock(&m_mutex);
        const int idx = findPanelIndex(panelId);
        if (idx < 0) return false;
        m_panels.erase(m_panels.begin() + idx);
    }

    core::Logger::info(QStringLiteral("LEDWallMapper: removed panel %1").arg(panelId));
    emit panelRemoved(panelId);
    emit layoutChanged();
    return true;
}

bool LEDWallMapper::updatePanel(int panelId, const PanelConfig& config) {
    {
        QMutexLocker lock(&m_mutex);
        const int idx = findPanelIndex(panelId);
        if (idx < 0) return false;

        PanelConfig& existing = m_panels[static_cast<size_t>(idx)];
        existing.name         = config.name.isEmpty() ? existing.name : config.name;
        existing.x            = config.x;
        existing.y            = config.y;
        existing.width        = config.width;
        existing.height       = config.height;
        existing.nativeWidth  = config.nativeWidth;
        existing.nativeHeight = config.nativeHeight;
        existing.rotation     = config.rotation;
        existing.bezel        = config.bezel;
        existing.color        = config.color;
        existing.outputIndex  = config.outputIndex;
    }

    emit panelUpdated(panelId);
    emit layoutChanged();
    return true;
}

std::optional<PanelConfig> LEDWallMapper::panel(int panelId) const {
    QMutexLocker lock(&m_mutex);
    const int idx = findPanelIndex(panelId);
    if (idx < 0) return std::nullopt;
    return m_panels[static_cast<size_t>(idx)];
}

std::vector<PanelConfig> LEDWallMapper::panels() const {
    QMutexLocker lock(&m_mutex);
    return m_panels;
}

int LEDWallMapper::panelCount() const {
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_panels.size());
}

void LEDWallMapper::clearPanels() {
    {
        QMutexLocker lock(&m_mutex);
        m_panels.clear();
    }
    emit layoutChanged();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Bezel compensation
// ═══════════════════════════════════════════════════════════════════════════════

bool LEDWallMapper::setBezelCompensation(int panelId, const BezelConfig& bezel) {
    {
        QMutexLocker lock(&m_mutex);
        const int idx = findPanelIndex(panelId);
        if (idx < 0) return false;
        m_panels[static_cast<size_t>(idx)].bezel = bezel;
    }

    core::Logger::info(QStringLiteral("LEDWallMapper: bezel set for panel %1 (T=%2 R=%3 B=%4 L=%5)")
                           .arg(panelId).arg(bezel.top).arg(bezel.right)
                           .arg(bezel.bottom).arg(bezel.left));
    emit panelUpdated(panelId);
    emit layoutChanged();
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Color calibration
// ═══════════════════════════════════════════════════════════════════════════════

bool LEDWallMapper::setPanelColorCalibration(int panelId, const PanelColorCalibration& cal) {
    {
        QMutexLocker lock(&m_mutex);
        const int idx = findPanelIndex(panelId);
        if (idx < 0) return false;
        m_panels[static_cast<size_t>(idx)].color = cal;
    }

    emit panelUpdated(panelId);
    return true;
}

void LEDWallMapper::resetAllCalibration() {
    {
        QMutexLocker lock(&m_mutex);
        for (auto& p : m_panels) {
            p.color = PanelColorCalibration{};
        }
    }

    core::Logger::info(QStringLiteral("LEDWallMapper: all panel calibrations reset to neutral"));
    emit layoutChanged();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Controller
// ═══════════════════════════════════════════════════════════════════════════════

void LEDWallMapper::setControllerType(LEDControllerType type) {
    QMutexLocker lock(&m_mutex);
    m_controllerType = type;

    const int idx = static_cast<int>(type);
    static constexpr const char* names[] = {
        "None", "Novastar", "Linsn", "Colorlight", "Brompton", "Custom"
    };
    static constexpr int nameCount = static_cast<int>(sizeof(names) / sizeof(names[0]));
    const char* label = (idx >= 0 && idx < nameCount) ? names[idx] : "Unknown";

    core::Logger::info(QStringLiteral("LEDWallMapper: controller type set to %1")
                           .arg(label));
}

QString LEDWallMapper::controllerAddress() const {
    QMutexLocker lock(&m_mutex);
    return m_controllerAddress;
}

void LEDWallMapper::setControllerAddress(const QString& address) {
    QMutexLocker lock(&m_mutex);
    m_controllerAddress = address;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Controller profile integration
// ═══════════════════════════════════════════════════════════════════════════════

void LEDWallMapper::setControllerModel(const QString& model) {
    QString oldModel;
    bool profileFound = false;

    {
        QMutexLocker lock(&m_mutex);
        oldModel = m_controllerModel;
        m_controllerModel = model;
        m_controllerProfile = LEDControllerDatabase::findController(model);
        profileFound = m_controllerProfile.has_value();

        if (profileFound) {
            // Auto-sync controller type from profile manufacturer
            const auto& mfr = m_controllerProfile->manufacturer;
            if (mfr.contains(QStringLiteral("Novastar"), Qt::CaseInsensitive))
                m_controllerType = LEDControllerType::Novastar;
            else if (mfr.contains(QStringLiteral("Linsn"), Qt::CaseInsensitive))
                m_controllerType = LEDControllerType::Linsn;
            else if (mfr.contains(QStringLiteral("Colorlight"), Qt::CaseInsensitive))
                m_controllerType = LEDControllerType::Colorlight;
            else if (mfr.contains(QStringLiteral("Brompton"), Qt::CaseInsensitive))
                m_controllerType = LEDControllerType::Brompton;
            else
                m_controllerType = LEDControllerType::Custom;
        }
    }

    if (profileFound) {
        core::Logger::info(QStringLiteral("LEDWallMapper: controller model set to %1 (%2, %3 pixels max)")
                               .arg(m_controllerProfile->displayName())
                               .arg(m_controllerProfile->description)
                               .arg(m_controllerProfile->maxTotalPixels));
    } else if (!model.isEmpty()) {
        core::Logger::warn(QStringLiteral("LEDWallMapper: unknown controller model '%1' — using custom")
                               .arg(model));
    }

    emit controllerModelChanged(model);

    // Re-validate layout after controller change
    const auto warnings = validateLayout();
    for (const auto& w : warnings) {
        emit validationWarning(w);
    }
    emit capacityChanged(capacityUsage());
}

QString LEDWallMapper::controllerModel() const {
    QMutexLocker lock(&m_mutex);
    return m_controllerModel;
}

std::optional<LEDControllerProfile> LEDWallMapper::controllerProfile() const {
    QMutexLocker lock(&m_mutex);
    return m_controllerProfile;
}

QStringList LEDWallMapper::validateLayout() const {
    QMutexLocker lock(&m_mutex);

    QStringList warnings;

    if (!m_controllerProfile.has_value()) {
        return warnings; // No controller selected — nothing to validate
    }

    const auto& prof = *m_controllerProfile;

    // 1. Total pixel capacity check
    const int wallPixels = m_wallWidth * m_wallHeight;
    if (wallPixels > prof.maxTotalPixels) {
        warnings.append(QStringLiteral("CAPACITY: Wall resolution %1×%2 (%3 px) exceeds %4 max capacity of %5 px")
                            .arg(m_wallWidth).arg(m_wallHeight).arg(wallPixels)
                            .arg(prof.displayName()).arg(prof.maxTotalPixels));
    }

    // 2. Per-output-port pixel load check
    const int portsNeeded = prof.estimatePortsNeeded(wallPixels);
    if (portsNeeded > prof.outputPortCount) {
        warnings.append(QStringLiteral("PORTS: Need %1 output ports but %2 only has %3 ports")
                            .arg(portsNeeded).arg(prof.displayName()).arg(prof.outputPortCount));
    }

    // 3. Input resolution limits
    if (!prof.inputs.empty()) {
        const auto& primaryInput = prof.inputs[0];
        if (m_wallWidth > primaryInput.maxWidth || m_wallHeight > primaryInput.maxHeight) {
            warnings.append(QStringLiteral("INPUT: Wall %1×%2 exceeds %3 primary input max %4×%5")
                                .arg(m_wallWidth).arg(m_wallHeight)
                                .arg(prof.displayName())
                                .arg(primaryInput.maxWidth).arg(primaryInput.maxHeight));
        }
    }

    // 4. Single output span check (width/height per port)
    for (const auto& panel : m_panels) {
        if (panel.width > prof.maxWidthSingleOutput) {
            warnings.append(QStringLiteral("SPAN: Panel '%1' width %2 exceeds %3 max per-port width %4")
                                .arg(panel.name).arg(panel.width)
                                .arg(prof.displayName()).arg(prof.maxWidthSingleOutput));
        }
        if (panel.height > prof.maxHeightSingleOutput) {
            warnings.append(QStringLiteral("SPAN: Panel '%1' height %2 exceeds %3 max per-port height %4")
                                .arg(panel.name).arg(panel.height)
                                .arg(prof.displayName()).arg(prof.maxHeightSingleOutput));
        }
    }

    // 5. Receiver card compatibility check
    if (!prof.compatibleReceiverCards.isEmpty()) {
        for (const auto& panel : m_panels) {
            if (!panel.receiverCardModel.isEmpty() &&
                !prof.compatibleReceiverCards.contains(panel.receiverCardModel, Qt::CaseInsensitive)) {
                warnings.append(QStringLiteral("RECEIVER: Panel '%1' uses '%2' which is not in %3 compatible list")
                                    .arg(panel.name, panel.receiverCardModel, prof.displayName()));
            }
        }
    }

    // 6. Cascade depth check (approximate: total panels / output ports)
    if (prof.maxCascadeDepth > 0 && prof.outputPortCount > 0) {
        const int panelsPerPort = static_cast<int>(m_panels.size()) / prof.outputPortCount + 1;
        if (panelsPerPort > prof.maxCascadeDepth) {
            warnings.append(QStringLiteral("CASCADE: ~%1 panels per port exceeds %2 max cascade depth of %3")
                                .arg(panelsPerPort).arg(prof.displayName()).arg(prof.maxCascadeDepth));
        }
    }

    return warnings;
}

double LEDWallMapper::capacityUsage() const {
    QMutexLocker lock(&m_mutex);
    if (!m_controllerProfile.has_value() || m_controllerProfile->maxTotalPixels <= 0) {
        return -1.0;
    }
    const int wallPixels = m_wallWidth * m_wallHeight;
    return static_cast<double>(wallPixels) / static_cast<double>(m_controllerProfile->maxTotalPixels);
}

int LEDWallMapper::totalPixelCount() const {
    QMutexLocker lock(&m_mutex);
    return m_wallWidth * m_wallHeight;
}

int LEDWallMapper::estimatedPortsNeeded() const {
    QMutexLocker lock(&m_mutex);
    if (!m_controllerProfile.has_value()) return 1;
    return m_controllerProfile->estimatePortsNeeded(m_wallWidth * m_wallHeight);
}

std::vector<ReceiverCardProfile> LEDWallMapper::compatibleReceiverCards() const {
    QMutexLocker lock(&m_mutex);
    if (!m_controllerProfile.has_value()) return {};
    // Release lock before querying database (no shared state)
    const QString model = m_controllerProfile->model;
    lock.unlock();
    return LEDControllerDatabase::receiverCardsForController(model);
}

std::vector<LEDControllerProfile::EDIDPreset> LEDWallMapper::recommendedEDIDPresets() const {
    QMutexLocker lock(&m_mutex);
    if (!m_controllerProfile.has_value()) return {};
    return m_controllerProfile->recommendedEDID;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Presets
// ═══════════════════════════════════════════════════════════════════════════════

void LEDWallMapper::createPreset_3x1(int panelW, int panelH) {
    createPreset_Custom(3, 1, panelW, panelH);
}

void LEDWallMapper::createPreset_2x2(int panelW, int panelH) {
    createPreset_Custom(2, 2, panelW, panelH);
}

void LEDWallMapper::createPreset_4x1(int panelW, int panelH) {
    createPreset_Custom(4, 1, panelW, panelH);
}

void LEDWallMapper::createPreset_Custom(int cols, int rows, int panelW, int panelH) {
    clearPanels();

    cols   = std::clamp(cols, 1, 16);
    rows   = std::clamp(rows, 1, 16);
    panelW = std::max(1, panelW);
    panelH = std::max(1, panelH);

    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            PanelConfig panel;
            panel.x            = c * panelW;
            panel.y            = r * panelH;
            panel.width        = panelW;
            panel.height       = panelH;
            panel.nativeWidth  = panelW;
            panel.nativeHeight = panelH;
            panel.name         = QStringLiteral("Panel %1%2")
                                     .arg(QChar('A' + r))
                                     .arg(c + 1);
            addPanel(panel);
        }
    }

    setWallResolution(cols * panelW, rows * panelH);

    core::Logger::info(QStringLiteral("LEDWallMapper: created %1×%2 preset (%3 panels, %4×%5 each)")
                           .arg(cols).arg(rows).arg(cols * rows).arg(panelW).arg(panelH));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Serialization
// ═══════════════════════════════════════════════════════════════════════════════

QJsonObject LEDWallMapper::toJson() const {
    QMutexLocker lock(&m_mutex);

    QJsonObject json;
    json[QStringLiteral("wallWidth")]  = m_wallWidth;
    json[QStringLiteral("wallHeight")] = m_wallHeight;
    json[QStringLiteral("controller")] = static_cast<int>(m_controllerType);
    json[QStringLiteral("controllerAddress")] = m_controllerAddress;
    json[QStringLiteral("controllerModel")]   = m_controllerModel;

    QJsonArray panelsArray;
    for (const auto& panel : m_panels) {
        panelsArray.append(panel.toJson());
    }
    json[QStringLiteral("panels")] = panelsArray;

    return json;
}

bool LEDWallMapper::fromJson(const QJsonObject& json) {
    {
        QMutexLocker lock(&m_mutex);

        m_wallWidth  = json[QStringLiteral("wallWidth")].toInt(1920);
        m_wallHeight = json[QStringLiteral("wallHeight")].toInt(1080);
        m_controllerType = static_cast<LEDControllerType>(
            json[QStringLiteral("controller")].toInt(0));
        m_controllerAddress = json[QStringLiteral("controllerAddress")].toString();
        m_controllerModel   = json[QStringLiteral("controllerModel")].toString();

        // Restore controller profile from model name
        if (!m_controllerModel.isEmpty()) {
            m_controllerProfile = LEDControllerDatabase::findController(m_controllerModel);
        } else {
            m_controllerProfile.reset();
        }

        m_panels.clear();
        m_nextPanelId = 1;

        const QJsonArray panelsArray = json[QStringLiteral("panels")].toArray();
        for (const QJsonValue& val : panelsArray) {
            PanelConfig panel = PanelConfig::fromJson(val.toObject());
            m_nextPanelId = std::max(m_nextPanelId, panel.id + 1);
            m_panels.push_back(panel);
        }

        core::Logger::info(QStringLiteral("LEDWallMapper: loaded %1 panels, wall %2×%3")
                               .arg(m_panels.size()).arg(m_wallWidth).arg(m_wallHeight));
    }
    // Emit OUTSIDE the lock to prevent deadlock if slots call panels()/panelCount()
    emit layoutChanged();
    return true;
}

bool LEDWallMapper::saveToFile(const QString& filePath) const {
    QJsonDocument doc(toJson());
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        core::Logger::error(QStringLiteral("LEDWallMapper: failed to save %1").arg(filePath));
        return false;
    }
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();

    core::Logger::info(QStringLiteral("LEDWallMapper: layout saved to %1").arg(filePath));
    return true;
}

bool LEDWallMapper::loadFromFile(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        core::Logger::warn(QStringLiteral("LEDWallMapper: file not found %1").arg(filePath));
        return false;
    }

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    file.close();

    if (err.error != QJsonParseError::NoError) {
        core::Logger::error(QStringLiteral("LEDWallMapper: JSON parse error: %1").arg(err.errorString()));
        return false;
    }

    return fromJson(doc.object());
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Internal helpers
// ═══════════════════════════════════════════════════════════════════════════════

int LEDWallMapper::findPanelIndex(int panelId) const {
    for (size_t i = 0; i < m_panels.size(); ++i) {
        if (m_panels[i].id == panelId)
            return static_cast<int>(i);
    }
    return -1;
}

} // namespace display
