#include "display/display_manager.h"
#include "core/logger.h"

#include <QGuiApplication>
#include <QScreen>
#include <QMutexLocker>
#include <QCryptographicHash>

#include <algorithm>

namespace {

/// Build a short, filesystem-safe hash from a screen name for a stable ID.
QString hashScreenName(const QString& name) {
    const QByteArray hash =
        QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Md5);
    return QString::fromLatin1(hash.toHex().left(8));
}

} // anonymous namespace

namespace display {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / destruction
// ═══════════════════════════════════════════════════════════════════════════════

DisplayManager::DisplayManager(QObject* parent)
    : QObject(parent) {
    // Debounce timer: coalesce rapid screenAdded/Removed events into one scan
    m_hotplugTimer.setSingleShot(true);
    m_hotplugTimer.setInterval(250);   // 250 ms — enough to absorb bursts
    connect(&m_hotplugTimer, &QTimer::timeout, this, &DisplayManager::processHotPlug);
}

DisplayManager::~DisplayManager() {
    shutdown();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Lifecycle
// ═══════════════════════════════════════════════════════════════════════════════

bool DisplayManager::initialize() {
    if (m_initialized) return true;

    // Detect physical monitors
    scanPhysicalScreens();

    // Always provide one virtual output for testing
    addVirtualOutput(QStringLiteral("Virtual 1"));

    // Pre-allocate one NDI output slot
    addNDIOutput(QStringLiteral("NDI Output 1"));

    // Hot-plug detection
    if (auto* app = qApp) {
        connect(app, &QGuiApplication::screenAdded,
                this, &DisplayManager::onScreenAdded);
        connect(app, &QGuiApplication::screenRemoved,
                this, &DisplayManager::onScreenRemoved);
    }

    m_initialized = true;

    {
        QMutexLocker lock(&m_mutex);
        core::Logger::info(QStringLiteral("DisplayManager initialized — %1 outputs (%2 physical, virtual+ndi)")
                               .arg(m_outputs.size())
                               .arg(std::count_if(m_outputs.cbegin(), m_outputs.cend(),
                                                  [](const OutputDevice& d) { return d.isPhysical(); })));
    }
    return true;
}

void DisplayManager::shutdown() {
    if (!m_initialized) return;

    m_hotplugTimer.stop();

    if (auto* app = qApp) {
        disconnect(app, &QGuiApplication::screenAdded,
                   this, &DisplayManager::onScreenAdded);
        disconnect(app, &QGuiApplication::screenRemoved,
                   this, &DisplayManager::onScreenRemoved);
    }

    {
        QMutexLocker lock(&m_mutex);
        m_outputs.clear();
        m_configCache.clear();
    }
    m_initialized = false;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Read access (thread-safe copies)
// ═══════════════════════════════════════════════════════════════════════════════

std::vector<OutputDevice> DisplayManager::outputs() const {
    QMutexLocker lock(&m_mutex);
    return m_outputs;
}

std::vector<OutputDevice> DisplayManager::connectedOutputs() const {
    QMutexLocker lock(&m_mutex);
    std::vector<OutputDevice> result;
    result.reserve(m_outputs.size());
    for (const auto& d : m_outputs) {
        if (d.connected)
            result.push_back(d);
    }
    return result;
}

int DisplayManager::connectedCount() const {
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(std::count_if(m_outputs.cbegin(), m_outputs.cend(),
                                          [](const OutputDevice& d) { return d.connected; }));
}

int DisplayManager::totalCount() const {
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_outputs.size());
}

std::optional<OutputDevice> DisplayManager::outputById(const QString& id) const {
    QMutexLocker lock(&m_mutex);
    auto it = std::find_if(m_outputs.cbegin(), m_outputs.cend(),
                           [&](const OutputDevice& d) { return d.id == id; });
    return (it != m_outputs.cend()) ? std::optional{*it} : std::nullopt;
}

std::optional<OutputDevice> DisplayManager::outputAt(int index) const {
    QMutexLocker lock(&m_mutex);
    if (index < 0 || index >= static_cast<int>(m_outputs.size()))
        return std::nullopt;
    return m_outputs[static_cast<size_t>(index)];
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Mutators
// ═══════════════════════════════════════════════════════════════════════════════

bool DisplayManager::applyResolution(const QString& id, int width, int height, int hz) {
    if (width <= 0 || height <= 0 || hz <= 0) {
        core::Logger::warn(QStringLiteral("applyResolution: invalid parameters %1×%2 %3Hz")
                               .arg(width).arg(height).arg(hz));
        return false;
    }

    {
        QMutexLocker lock(&m_mutex);
        auto it = std::find_if(m_outputs.begin(), m_outputs.end(),
                               [&](const OutputDevice& d) { return d.id == id; });
        if (it == m_outputs.end()) {
            core::Logger::warn(QStringLiteral("applyResolution: output '%1' not found").arg(id));
            return false;
        }
        it->width     = width;
        it->height    = height;
        it->refreshHz = hz;

        // Cache the config so it survives unplug/replug for physical screens
        if (it->isPhysical() && !it->nativeName.isEmpty()) {
            ScreenConfig cfg;
            cfg.width      = width;
            cfg.height     = height;
            cfg.refreshHz  = hz;
            cfg.customName = it->name;
            m_configCache[it->nativeName] = cfg;
        }
    }

    core::Logger::info(QStringLiteral("Resolution applied: %1 → %2×%3 %4Hz")
                           .arg(id).arg(width).arg(height).arg(hz));
    emit outputsChanged();
    return true;
}

bool DisplayManager::renameOutput(const QString& id, const QString& newName) {
    {
        QMutexLocker lock(&m_mutex);
        auto it = std::find_if(m_outputs.begin(), m_outputs.end(),
                               [&](const OutputDevice& d) { return d.id == id; });
        if (it == m_outputs.end()) return false;

        // Cache the custom name for physical screens (keyed by nativeName)
        if (it->isPhysical() && !it->nativeName.isEmpty()) {
            auto cacheIt = m_configCache.find(it->nativeName);
            if (cacheIt != m_configCache.end()) {
                cacheIt->second.customName = newName;
            } else {
                ScreenConfig cfg;
                cfg.width      = it->width;
                cfg.height     = it->height;
                cfg.refreshHz  = it->refreshHz;
                cfg.customName = newName;
                m_configCache[it->nativeName] = cfg;
            }
        }
        it->name = newName;
    }
    emit outputsChanged();
    return true;
}

QString DisplayManager::addVirtualOutput(const QString& name, int width, int height, int hz) {
    OutputDevice dev;
    dev.type       = OutputType::Virtual;
    dev.connection = ConnectionKind::Virtual;
    dev.name       = name.isEmpty() ? QStringLiteral("Virtual %1").arg(m_nextVirtualId + 1) : name;
    dev.width      = (width  > 0) ? width  : 1920;
    dev.height     = (height > 0) ? height : 1080;
    dev.refreshHz  = (hz     > 0) ? hz     : 60;
    dev.connected  = true;

    {
        QMutexLocker lock(&m_mutex);
        dev.id = QStringLiteral("virtual-%1").arg(m_nextVirtualId++);
        m_outputs.push_back(dev);
    }

    core::Logger::info(QStringLiteral("Added virtual output: %1 (%2)")
                           .arg(dev.name, dev.id));
    emit outputsChanged();
    return dev.id;
}

bool DisplayManager::removeVirtualOutput(const QString& id) {
    {
        QMutexLocker lock(&m_mutex);
        auto it = std::find_if(m_outputs.begin(), m_outputs.end(),
                               [&](const OutputDevice& d) { return d.id == id && d.isVirtual(); });
        if (it == m_outputs.end()) return false;
        m_outputs.erase(it);
    }
    core::Logger::info(QStringLiteral("Removed virtual output: %1").arg(id));
    emit outputsChanged();
    return true;
}

QString DisplayManager::addNDIOutput(const QString& name, int width, int height, int hz) {
    OutputDevice dev;
    dev.type       = OutputType::NDI;
    dev.connection = ConnectionKind::NDI;
    dev.name       = name.isEmpty() ? QStringLiteral("NDI %1").arg(m_nextNdiId + 1) : name;
    dev.width      = (width  > 0) ? width  : 1920;
    dev.height     = (height > 0) ? height : 1080;
    dev.refreshHz  = (hz     > 0) ? hz     : 60;
    dev.connected  = true;

    {
        QMutexLocker lock(&m_mutex);
        dev.id = QStringLiteral("ndi-%1").arg(m_nextNdiId++);
        m_outputs.push_back(dev);
    }

    core::Logger::info(QStringLiteral("Added NDI output: %1 (%2)")
                           .arg(dev.name, dev.id));
    emit outputsChanged();
    return dev.id;
}

bool DisplayManager::removeNDIOutput(const QString& id) {
    {
        QMutexLocker lock(&m_mutex);
        auto it = std::find_if(m_outputs.begin(), m_outputs.end(),
                               [&](const OutputDevice& d) { return d.id == id && d.isNDI(); });
        if (it == m_outputs.end()) return false;
        m_outputs.erase(it);
    }
    core::Logger::info(QStringLiteral("Removed NDI output: %1").arg(id));
    emit outputsChanged();
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Hot-plug handling (debounced)
// ═══════════════════════════════════════════════════════════════════════════════

void DisplayManager::onScreenAdded(QScreen* screen) {
    if (!screen) return;
    core::Logger::info(QStringLiteral("Hot-plug: cable connected — %1").arg(screen->name()));
    // Don't scan immediately; coalesce with a debounce timer.
    // This prevents UI flicker when multiple screens change at once.
    m_hotplugTimer.start();
}

void DisplayManager::onScreenRemoved(QScreen* screen) {
    if (!screen) return;
    core::Logger::info(QStringLiteral("Hot-plug: cable removed — %1").arg(screen->name()));
    m_hotplugTimer.start();
}

void DisplayManager::processHotPlug() {
    // Debounce timer expired — now perform a full scan.
    scanPhysicalScreens();
    emit outputsChanged();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Stable ID generation
// ═══════════════════════════════════════════════════════════════════════════════

QString DisplayManager::stablePhysicalId(const QString& screenName) {
    // Generate a deterministic ID from the screen name so that the same
    // physical port always gets the same id across unplug/replug cycles.
    // Examples: "\\.\DISPLAY1" → "phys-3a7b2c91", "HDMI-1" → "phys-f4e2a1b3"
    return QStringLiteral("phys-%1").arg(hashScreenName(screenName));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Config cache (survives unplug/replug)
// ═══════════════════════════════════════════════════════════════════════════════

void DisplayManager::cacheConfig(const QString& screenName, const ScreenConfig& cfg) {
    m_configCache[screenName] = cfg;
}

std::optional<ScreenConfig> DisplayManager::cachedConfig(const QString& screenName) const {
    auto it = m_configCache.find(screenName);
    if (it != m_configCache.end())
        return it->second;
    return std::nullopt;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Physical screen detection (smart merge — preserves user configs)
// ═══════════════════════════════════════════════════════════════════════════════

void DisplayManager::scanPhysicalScreens() {
    QMutexLocker lock(&m_mutex);

    const auto screens = QGuiApplication::screens();

    // Build a set of screen names currently connected
    QSet<QString> currentNames;
    for (auto* screen : screens) {
        if (screen)
            currentNames.insert(screen->name());
    }

    // ── Step 1: Mark disconnected screens ────────────────────────
    // Physical screens that are no longer in the QScreen list get
    // set to connected=false (NOT removed), preserving their config.
    for (auto& dev : m_outputs) {
        if (!dev.isPhysical()) continue;

        // Find which screen name this device corresponds to.
        // We stored the original screen name in dev.name (or customName
        // in the cache). But we use the stable ID to match.
        bool stillPresent = false;
        for (auto* screen : screens) {
            if (screen && stablePhysicalId(screen->name()) == dev.id) {
                stillPresent = true;
                break;
            }
        }
        if (!stillPresent && dev.connected) {
            dev.connected = false;
            // Save current config to cache before marking disconnected
            if (!dev.nativeName.isEmpty()) {
                ScreenConfig cfg;
                cfg.width      = dev.width;
                cfg.height     = dev.height;
                cfg.refreshHz  = dev.refreshHz;
                cfg.customName = dev.name;
                m_configCache[dev.nativeName] = cfg;
            }
            core::Logger::info(QStringLiteral("Screen disconnected (config preserved): %1 [%2]")
                                   .arg(dev.name, dev.id));
        }
    }

    // ── Step 2: Add new or re-connect existing screens ───────────
    for (auto* screen : screens) {
        if (!screen) continue;

        const QString sid = stablePhysicalId(screen->name());

        // Check if we already have this device
        auto it = std::find_if(m_outputs.begin(), m_outputs.end(),
                               [&](const OutputDevice& d) { return d.id == sid; });

        if (it != m_outputs.end()) {
            // Re-connecting a known screen — restore config
            if (!it->connected) {
                core::Logger::info(QStringLiteral("Screen reconnected (config restored): %1 [%2]")
                                       .arg(it->name, it->id));
            }
            it->connected  = true;
            it->nativeName = screen->name();   // always refresh nativeName
            it->position   = screen->geometry().topLeft();
            it->isPrimary  = (screen == QGuiApplication::primaryScreen());

            // If we have cached user config, restore it over the native values
            auto cached = cachedConfig(screen->name());
            if (cached) {
                it->width     = cached->width;
                it->height    = cached->height;
                it->refreshHz = cached->refreshHz;
                if (!cached->customName.isEmpty())
                    it->name = cached->customName;
            } else {
                // No user config — use native screen values
                it->width     = screen->size().width();
                it->height    = screen->size().height();
                it->refreshHz = qMax(1, static_cast<int>(screen->refreshRate() + 0.5));
            }
        } else {
            // Brand new screen — never seen before
            OutputDevice dev;
            dev.id         = sid;
            dev.name       = screen->name();
            dev.nativeName = screen->name();
            dev.type       = OutputType::Physical;
            dev.connection = guessConnectionKind(screen->name());
            dev.width      = screen->size().width();
            dev.height     = screen->size().height();
            dev.refreshHz  = qMax(1, static_cast<int>(screen->refreshRate() + 0.5));
            dev.position   = screen->geometry().topLeft();
            dev.isPrimary  = (screen == QGuiApplication::primaryScreen());
            dev.connected  = true;

            // Check if there's a cached config (from a previous session, etc.)
            auto cached = cachedConfig(screen->name());
            if (cached) {
                dev.width     = cached->width;
                dev.height    = cached->height;
                dev.refreshHz = cached->refreshHz;
                if (!cached->customName.isEmpty())
                    dev.name = cached->customName;
            }

            // Cache the native config for future replug
            ScreenConfig nativeCfg;
            nativeCfg.width      = dev.width;
            nativeCfg.height     = dev.height;
            nativeCfg.refreshHz  = dev.refreshHz;
            nativeCfg.customName = dev.name;
            m_configCache[screen->name()] = nativeCfg;

            // Insert physical outputs at the beginning, before virtual/NDI
            auto insertPos = std::find_if(m_outputs.begin(), m_outputs.end(),
                                          [](const OutputDevice& d) { return !d.isPhysical(); });
            m_outputs.insert(insertPos, dev);

            core::Logger::info(QStringLiteral("New screen detected: %1 [%2] — %3×%4 %5Hz")
                                   .arg(dev.name, dev.id)
                                   .arg(dev.width).arg(dev.height).arg(dev.refreshHz));
        }
    }

    // ── Step 3: Remove long-disconnected physical entries ────────
    // We keep disconnected entries around (they hold config), but we
    // remove them from the dropdown list since connectedOutputs() already
    // filters by connected==true.  So no removal needed here — the UI
    // only shows connected devices.

    // If no screens at all, don't add a fake one — virtual output covers that
    if (screens.isEmpty()) {
        core::Logger::warn(QStringLiteral("No physical monitors detected"));
    }
}

ConnectionKind DisplayManager::guessConnectionKind(const QString& screenName) const {
    const QString lower = screenName.toLower();

    // Standard connection keywords
    if (lower.contains(QStringLiteral("hdmi")))    return ConnectionKind::HDMI;
    if (lower.contains(QStringLiteral("displayport")) ||
        lower.contains(QStringLiteral(" dp")))     return ConnectionKind::DisplayPort;
    if (lower.contains(QStringLiteral("sdi")))     return ConnectionKind::SDI;
    if (lower.contains(QStringLiteral("usb")) ||
        lower.contains(QStringLiteral("usb-c")))   return ConnectionKind::USBC;
    if (lower.contains(QStringLiteral("dvi")))     return ConnectionKind::DVI;
    if (lower.contains(QStringLiteral("vga")))     return ConnectionKind::VGA;
    if (lower.contains(QStringLiteral("edp")) ||
        lower.contains(QStringLiteral("lvds")) ||
        lower.contains(QStringLiteral("internal"))) return ConnectionKind::Internal;

#ifdef Q_OS_WIN
    if (lower.contains(QStringLiteral("display")))
        return ConnectionKind::Unknown;
#endif

    return ConnectionKind::Unknown;
}

} // namespace display
