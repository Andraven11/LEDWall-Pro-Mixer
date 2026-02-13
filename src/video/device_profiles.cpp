#include "video/device_profiles.h"
#include "core/logger.h"

namespace video {

// ═══════════════════════════════════════════════════════════════════════════════
//  Singleton
// ═══════════════════════════════════════════════════════════════════════════════

DeviceProfileDatabase& DeviceProfileDatabase::instance() {
    static DeviceProfileDatabase db;
    return db;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Brand detection — matches against DirectShow device names
// ═══════════════════════════════════════════════════════════════════════════════

DeviceBrand DeviceProfileDatabase::detectBrand(const QString& deviceName) const {
    const QString lower = deviceName.toLower();

    // Blackmagic Design patterns
    if (lower.contains(QStringLiteral("decklink"))
        || lower.contains(QStringLiteral("blackmagic"))
        || lower.contains(QStringLiteral("ultrastudio"))
        || lower.contains(QStringLiteral("intensity"))
        || lower.contains(QStringLiteral("atem"))
        || lower.contains(QStringLiteral("hyperdeck")))
        return DeviceBrand::Blackmagic;

    // Elgato patterns
    if (lower.contains(QStringLiteral("elgato"))
        || lower.contains(QStringLiteral("game capture"))
        || lower.contains(QStringLiteral("cam link"))
        || lower.contains(QStringLiteral("hd60"))
        || lower.contains(QStringLiteral("4k60"))
        || lower.contains(QStringLiteral("hd pro")))
        return DeviceBrand::Elgato;

    // Roland patterns
    if (lower.contains(QStringLiteral("roland"))
        || lower.contains(QStringLiteral("v-8hd"))
        || lower.contains(QStringLiteral("vr-1hd"))
        || lower.contains(QStringLiteral("vr-4hd"))
        || lower.contains(QStringLiteral("vr-6hd"))
        || lower.contains(QStringLiteral("vr-50hd"))
        || lower.contains(QStringLiteral("uvc-01"))
        || lower.contains(QStringLiteral("v-02hd"))
        || lower.contains(QStringLiteral("v-1hd"))
        || lower.contains(QStringLiteral("v-60hd")))
        return DeviceBrand::Roland;

    // Focusrite patterns
    if (lower.contains(QStringLiteral("focusrite"))
        || lower.contains(QStringLiteral("scarlett"))
        || lower.contains(QStringLiteral("clarett"))
        || lower.contains(QStringLiteral("red "))
        || lower.contains(QStringLiteral("saffire")))
        return DeviceBrand::Focusrite;

    // Behringer patterns
    if (lower.contains(QStringLiteral("behringer"))
        || lower.contains(QStringLiteral("u-phoria"))
        || lower.contains(QStringLiteral("umc"))
        || lower.contains(QStringLiteral("xenyx"))
        || lower.contains(QStringLiteral("x-air"))
        || lower.contains(QStringLiteral("x32")))
        return DeviceBrand::Behringer;

    // AJA patterns
    if (lower.contains(QStringLiteral("aja"))
        || lower.contains(QStringLiteral("kona"))
        || lower.contains(QStringLiteral("corvid"))
        || lower.contains(QStringLiteral("t-tap")))
        return DeviceBrand::AJA;

    // Magewell patterns
    if (lower.contains(QStringLiteral("magewell"))
        || lower.contains(QStringLiteral("pro capture"))
        || lower.contains(QStringLiteral("usb capture")))
        return DeviceBrand::Magewell;

    return DeviceBrand::Unknown;
}

DeviceCategory DeviceProfileDatabase::detectCategory(const QString& deviceName,
                                                      DeviceBrand brand) const {
    const QString lower = deviceName.toLower();

    // Audio interfaces
    if (brand == DeviceBrand::Focusrite || brand == DeviceBrand::Behringer) {
        // These brands are primarily audio interfaces
        if (lower.contains(QStringLiteral("audio"))
            || lower.contains(QStringLiteral("scarlett"))
            || lower.contains(QStringLiteral("clarett"))
            || lower.contains(QStringLiteral("umc"))
            || lower.contains(QStringLiteral("u-phoria")))
            return DeviceCategory::AudioInterface;
    }

    // Video capture cards
    if (brand == DeviceBrand::Blackmagic || brand == DeviceBrand::AJA
        || brand == DeviceBrand::Magewell || brand == DeviceBrand::Datapath)
        return DeviceCategory::VideoCapture;

    if (brand == DeviceBrand::Elgato)
        return DeviceCategory::VideoCapture;

    // Roland — could be switcher or capture
    if (brand == DeviceBrand::Roland) {
        if (lower.contains(QStringLiteral("uvc")))
            return DeviceCategory::VideoCapture;
        return DeviceCategory::Switcher;
    }

    // Generic webcam detection
    if (lower.contains(QStringLiteral("webcam"))
        || lower.contains(QStringLiteral("camera"))
        || lower.contains(QStringLiteral("facecam")))
        return DeviceCategory::Webcam;

    return DeviceCategory::VideoCapture; // Default assumption
}

DeviceInterface DeviceProfileDatabase::detectInterface(const QString& devicePath) const {
    const QString lower = devicePath.toLower();

    if (lower.contains(QStringLiteral("usb")) || lower.contains(QStringLiteral("vid_")))
        return DeviceInterface::USB;

    if (lower.contains(QStringLiteral("pci")) || lower.contains(QStringLiteral("\\pci#")))
        return DeviceInterface::PCIe;

    if (lower.contains(QStringLiteral("thunderbolt")) || lower.contains(QStringLiteral("tbolt")))
        return DeviceInterface::Thunderbolt;

    return DeviceInterface::Unknown;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Profile construction
// ═══════════════════════════════════════════════════════════════════════════════

CaptureDeviceProfile DeviceProfileDatabase::profileForDevice(const QString& deviceName,
                                                              const QString& devicePath) const {
    DeviceBrand brand = detectBrand(deviceName);
    DeviceInterface iface = detectInterface(devicePath);

    CaptureDeviceProfile profile;

    switch (brand) {
        case DeviceBrand::Blackmagic:
            profile = buildBlackmagicProfile(deviceName, iface);
            break;
        case DeviceBrand::Elgato:
            profile = buildElgatoProfile(deviceName, iface);
            break;
        case DeviceBrand::Roland:
            profile = buildRolandProfile(deviceName, iface);
            break;
        case DeviceBrand::Focusrite:
            profile = buildFocusriteProfile(deviceName);
            break;
        case DeviceBrand::Behringer:
            profile = buildBehringerProfile(deviceName);
            break;
        default:
            profile = defaultProfile();
            break;
    }

    profile.brand           = brand;
    profile.category        = detectCategory(deviceName, brand);
    profile.deviceInterface = iface;

    if (brand != DeviceBrand::Unknown) {
        core::Logger::info(QStringLiteral("DeviceProfile: matched '%1' → %2 (%3)")
            .arg(deviceName, profile.profileName, profile.notes));
    }

    return profile;
}

CaptureDeviceProfile DeviceProfileDatabase::defaultProfile() {
    CaptureDeviceProfile p;
    p.profileName = QStringLiteral("Generic");
    p.notes       = QStringLiteral("Default capture settings");
    p.rtbufsize   = QStringLiteral("100M");
    p.probesize   = 32;
    p.analyzeDuration = 0;
    p.nobuffer    = true;
    p.lowDelay    = true;
    p.maxConsecutiveErrors = 30;
    p.captureQueueDepth    = 4;
    return p;
}

QStringList DeviceProfileDatabase::knownBrands() {
    return {
        QStringLiteral("Blackmagic Design"),
        QStringLiteral("Elgato"),
        QStringLiteral("Roland"),
        QStringLiteral("Focusrite"),
        QStringLiteral("Behringer"),
        QStringLiteral("AJA"),
        QStringLiteral("Magewell"),
    };
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Brand-specific profiles
// ═══════════════════════════════════════════════════════════════════════════════

// ── Blackmagic DeckLink ─────────────────────────────────────────────────────
// PCIe cards with dedicated DMA — extremely low latency, supports 10-bit,
// raw capture formats. Handles SDI, HDMI, component/composite.
CaptureDeviceProfile DeviceProfileDatabase::buildBlackmagicProfile(
    const QString& deviceName, DeviceInterface iface) const
{
    Q_UNUSED(iface);
    CaptureDeviceProfile p;
    p.profileName = QStringLiteral("Blackmagic DeckLink");

    const QString lower = deviceName.toLower();

    // DeckLink cards use PCIe DMA — give them large buffers
    p.rtbufsize    = QStringLiteral("256M");
    p.probesize    = 32;
    p.analyzeDuration = 0;
    p.nobuffer     = true;
    p.lowDelay     = true;

    // Blackmagic cards can deliver raw UYVY422 or v210 (10-bit)
    p.preferredPixelFormat = QStringLiteral("uyvy422");

    // PCIe cards have much higher bandwidth — can handle 4K uncompressed
    if (lower.contains(QStringLiteral("4k")) || lower.contains(QStringLiteral("extreme"))
        || lower.contains(QStringLiteral("8k"))) {
        p.preferredWidth  = 3840;
        p.preferredHeight = 2160;
        p.preferredFps    = 60.0;
        p.rtbufsize       = QStringLiteral("512M");
        p.notes = QStringLiteral("DeckLink 4K/8K — PCIe DMA, 10-bit UYVY, 512M buffer");
    } else if (lower.contains(QStringLiteral("duo")) || lower.contains(QStringLiteral("quad"))) {
        p.preferredWidth  = 1920;
        p.preferredHeight = 1080;
        p.preferredFps    = 60.0;
        p.notes = QStringLiteral("DeckLink Multi-I/O — PCIe DMA, multi-channel, 256M buffer");
    } else if (lower.contains(QStringLiteral("mini"))) {
        p.preferredWidth  = 1920;
        p.preferredHeight = 1080;
        p.preferredFps    = 60.0;
        p.rtbufsize       = QStringLiteral("192M");
        p.notes = QStringLiteral("DeckLink Mini — PCIe, compact form factor, 192M buffer");
    } else {
        p.preferredWidth  = 1920;
        p.preferredHeight = 1080;
        p.preferredFps    = 60.0;
        p.notes = QStringLiteral("DeckLink — PCIe DMA, UYVY422, 256M buffer");
    }

    // Blackmagic cards are extremely reliable — fewer error tolerance needed
    p.maxConsecutiveErrors = 15;
    p.captureQueueDepth    = 6;  // Larger queue for PCIe bandwidth
    p.threadPriority       = 2;  // High priority — professional card
    p.decoderThreads       = 0;  // Raw format — no decode needed
    p.forceFlush           = true;

    return p;
}

// ── Elgato ──────────────────────────────────────────────────────────────────
// USB capture cards — consumer/prosumer grade. NV12 or YUYV422 output.
// Some models (4K60 Pro) are PCIe.
CaptureDeviceProfile DeviceProfileDatabase::buildElgatoProfile(
    const QString& deviceName, DeviceInterface iface) const
{
    CaptureDeviceProfile p;
    p.profileName = QStringLiteral("Elgato");

    const QString lower = deviceName.toLower();

    // Elgato cards typically output NV12 or YUYV422
    p.preferredPixelFormat = QStringLiteral("nv12");
    p.nobuffer     = true;
    p.lowDelay     = true;
    p.probesize    = 32;
    p.analyzeDuration = 0;

    if (lower.contains(QStringLiteral("4k60 pro")) || iface == DeviceInterface::PCIe) {
        // PCIe card — higher bandwidth
        p.rtbufsize        = QStringLiteral("256M");
        p.preferredWidth   = 3840;
        p.preferredHeight  = 2160;
        p.preferredFps     = 60.0;
        p.captureQueueDepth = 5;
        p.threadPriority   = 1; // Above normal
        p.notes = QStringLiteral("Elgato 4K60 Pro — PCIe, NV12, 256M buffer, 4K60");
    } else if (lower.contains(QStringLiteral("4k"))) {
        // 4K USB (Cam Link 4K, etc.)
        p.rtbufsize        = QStringLiteral("192M");
        p.preferredWidth   = 3840;
        p.preferredHeight  = 2160;
        p.preferredFps     = 30.0; // USB 3.0 limitation for 4K
        p.captureQueueDepth = 4;
        p.notes = QStringLiteral("Elgato 4K — USB 3.0, NV12, 192M buffer, 4K30");
    } else if (lower.contains(QStringLiteral("cam link"))) {
        // Cam Link — compact USB
        p.rtbufsize        = QStringLiteral("128M");
        p.preferredWidth   = 1920;
        p.preferredHeight  = 1080;
        p.preferredFps     = 60.0;
        p.captureQueueDepth = 4;
        p.notes = QStringLiteral("Elgato Cam Link — USB 3.0, NV12, 128M buffer, 1080p60");
    } else {
        // HD60 S, HD60 S+, HD60 X, etc.
        p.rtbufsize        = QStringLiteral("150M");
        p.preferredWidth   = 1920;
        p.preferredHeight  = 1080;
        p.preferredFps     = 60.0;
        p.captureQueueDepth = 4;

        if (lower.contains(QStringLiteral("hd60 x")) || lower.contains(QStringLiteral("hd60x"))) {
            p.notes = QStringLiteral("Elgato HD60 X — USB 3.0, NV12/YUYV, HDR passthrough");
        } else if (lower.contains(QStringLiteral("hd60 s+"))) {
            p.notes = QStringLiteral("Elgato HD60 S+ — USB 3.0, NV12, 150M buffer");
        } else {
            p.notes = QStringLiteral("Elgato HD60 — USB 3.0, NV12, 150M buffer");
        }
    }

    p.maxConsecutiveErrors = 30;
    p.threadPriority       = 1;

    return p;
}

// ── Roland ──────────────────────────────────────────────────────────────────
// Video switchers with USB capture output (UVC compliant). Also dedicated
// USB capture devices (UVC-01). Output is typically YUYV422 or NV12.
CaptureDeviceProfile DeviceProfileDatabase::buildRolandProfile(
    const QString& deviceName, DeviceInterface iface) const
{
    Q_UNUSED(iface);
    CaptureDeviceProfile p;
    p.profileName = QStringLiteral("Roland");

    const QString lower = deviceName.toLower();

    p.preferredPixelFormat = QStringLiteral("yuyv422");
    p.nobuffer     = true;
    p.lowDelay     = true;
    p.probesize    = 32;
    p.analyzeDuration = 0;

    if (lower.contains(QStringLiteral("v-8hd")) || lower.contains(QStringLiteral("v8hd"))) {
        p.rtbufsize        = QStringLiteral("128M");
        p.preferredWidth   = 1920;
        p.preferredHeight  = 1080;
        p.preferredFps     = 60.0;
        p.notes = QStringLiteral("Roland V-8HD — USB 3.0, YUYV, switcher output, 128M buffer");
    } else if (lower.contains(QStringLiteral("vr-")) || lower.contains(QStringLiteral("v-1hd"))) {
        p.rtbufsize        = QStringLiteral("128M");
        p.preferredWidth   = 1920;
        p.preferredHeight  = 1080;
        p.preferredFps     = 30.0;
        p.notes = QStringLiteral("Roland VR Series — USB, YUYV, switcher/AV mixer, 128M buffer");
    } else if (lower.contains(QStringLiteral("uvc-01"))) {
        p.rtbufsize        = QStringLiteral("100M");
        p.preferredWidth   = 1920;
        p.preferredHeight  = 1080;
        p.preferredFps     = 60.0;
        p.notes = QStringLiteral("Roland UVC-01 — USB 3.0, HDMI→UVC converter, 100M buffer");
    } else {
        p.rtbufsize        = QStringLiteral("128M");
        p.preferredWidth   = 1920;
        p.preferredHeight  = 1080;
        p.preferredFps     = 30.0;
        p.notes = QStringLiteral("Roland — USB, YUYV, default settings, 128M buffer");
    }

    p.maxConsecutiveErrors = 30;
    p.captureQueueDepth    = 4;
    p.threadPriority       = 1;

    return p;
}

// ── Focusrite ───────────────────────────────────────────────────────────────
// USB audio interfaces — Scarlett, Clarett, Red series.
// Low-latency audio with ASIO driver support.
CaptureDeviceProfile DeviceProfileDatabase::buildFocusriteProfile(
    const QString& deviceName) const
{
    CaptureDeviceProfile p;
    p.profileName = QStringLiteral("Focusrite");
    p.category    = DeviceCategory::AudioInterface;

    const QString lower = deviceName.toLower();

    // Audio interface defaults
    p.audioSampleRate   = 48000;
    p.audioChannels     = 2;
    p.useASIO           = true;  // Focusrite ASIO drivers are excellent

    if (lower.contains(QStringLiteral("18i20")) || lower.contains(QStringLiteral("18i8"))) {
        p.audioChannels    = 18;
        p.audioBufferSizeMs = 5;
        p.notes = QStringLiteral("Focusrite Scarlett 18i20/18i8 — ASIO, 18ch, 48kHz, 5ms buffer");
    } else if (lower.contains(QStringLiteral("4i4")) || lower.contains(QStringLiteral("8i6"))) {
        p.audioChannels    = 4;
        p.audioBufferSizeMs = 5;
        p.notes = QStringLiteral("Focusrite Scarlett 4i4/8i6 — ASIO, 4ch, 48kHz, 5ms buffer");
    } else if (lower.contains(QStringLiteral("2i2"))) {
        p.audioChannels    = 2;
        p.audioBufferSizeMs = 5;
        p.notes = QStringLiteral("Focusrite Scarlett 2i2 — ASIO, stereo, 48kHz, 5ms buffer");
    } else if (lower.contains(QStringLiteral("solo"))) {
        p.audioChannels    = 1;
        p.audioBufferSizeMs = 5;
        p.notes = QStringLiteral("Focusrite Scarlett Solo — ASIO, mono, 48kHz, 5ms buffer");
    } else if (lower.contains(QStringLiteral("clarett"))) {
        p.audioChannels    = 8;
        p.audioSampleRate  = 96000;
        p.audioBufferSizeMs = 3;
        p.notes = QStringLiteral("Focusrite Clarett — ASIO, 8ch, 96kHz, 3ms buffer");
    } else {
        p.audioBufferSizeMs = 10;
        p.notes = QStringLiteral("Focusrite — ASIO, stereo, 48kHz, 10ms buffer");
    }

    return p;
}

// ── Behringer ───────────────────────────────────────────────────────────────
// USB audio interfaces — UMC, U-PHORIA, X-Air series.
// Budget-friendly with decent ASIO support via Behringer drivers.
CaptureDeviceProfile DeviceProfileDatabase::buildBehringerProfile(
    const QString& deviceName) const
{
    CaptureDeviceProfile p;
    p.profileName = QStringLiteral("Behringer");
    p.category    = DeviceCategory::AudioInterface;

    const QString lower = deviceName.toLower();

    // Audio interface defaults
    p.audioSampleRate   = 48000;
    p.audioChannels     = 2;
    p.useASIO           = true;  // Behringer provides ASIO4ALL compatible drivers

    if (lower.contains(QStringLiteral("umc404")) || lower.contains(QStringLiteral("umc-404"))) {
        p.audioChannels    = 4;
        p.audioBufferSizeMs = 10;
        p.notes = QStringLiteral("Behringer UMC404HD — ASIO, 4ch, 48kHz, 10ms buffer");
    } else if (lower.contains(QStringLiteral("umc204")) || lower.contains(QStringLiteral("umc-204"))
               || lower.contains(QStringLiteral("umc202")) || lower.contains(QStringLiteral("umc-202"))) {
        p.audioChannels    = 2;
        p.audioBufferSizeMs = 10;
        p.notes = QStringLiteral("Behringer UMC202/204HD — ASIO, stereo, 48kHz, 10ms buffer");
    } else if (lower.contains(QStringLiteral("umc22")) || lower.contains(QStringLiteral("umc-22"))) {
        p.audioChannels    = 2;
        p.audioBufferSizeMs = 10;
        p.notes = QStringLiteral("Behringer UMC22 — ASIO, stereo, 48kHz, 10ms buffer");
    } else if (lower.contains(QStringLiteral("x32")) || lower.contains(QStringLiteral("x-32"))) {
        p.audioChannels    = 32;
        p.audioSampleRate  = 48000;
        p.audioBufferSizeMs = 5;
        p.notes = QStringLiteral("Behringer X32 — USB/ASIO, 32ch, 48kHz, 5ms buffer");
    } else if (lower.contains(QStringLiteral("xenyx"))) {
        p.audioChannels    = 2;
        p.audioBufferSizeMs = 15;
        p.useASIO = false; // Xenyx doesn't always have ASIO
        p.notes = QStringLiteral("Behringer Xenyx — USB audio, stereo, 48kHz, 15ms buffer");
    } else {
        p.audioBufferSizeMs = 10;
        p.notes = QStringLiteral("Behringer — ASIO, stereo, 48kHz, 10ms buffer");
    }

    return p;
}

} // namespace video
