#include "display/led_controller_profiles.h"

#include <algorithm>

namespace display {

// ═══════════════════════════════════════════════════════════════════════════════
//  Helper: build standard Novastar inputs
// ═══════════════════════════════════════════════════════════════════════════════

static ControllerInput makeDVI(int idx, int maxW, int maxH, int hz = 60) {
    return {idx, ControllerInputType::DVI_D, maxW, maxH, hz, true, false};
}

static ControllerInput makeHDMI14(int idx, int maxW, int maxH, int hz = 60) {
    return {idx, ControllerInputType::HDMI_1_4, maxW, maxH, hz, true, false};
}

static ControllerInput makeHDMI20(int idx, int maxW, int maxH, int hz = 60) {
    return {idx, ControllerInputType::HDMI_2_0, maxW, maxH, hz, true, false};
}

static ControllerInput makeDP(int idx, int maxW, int maxH, int hz = 60) {
    return {idx, ControllerInputType::DisplayPort, maxW, maxH, hz, true, false};
}

static ControllerInput makeSDI(int idx, int maxW, int maxH, int hz = 60) {
    return {idx, ControllerInputType::SDI_3G, maxW, maxH, hz, false, true};
}

static ControllerOutputPort makeEthPort(int idx, int maxPx, int maxW = 4096, int maxH = 2160) {
    return {idx, ControllerOutputType::Ethernet_1G, maxPx, maxW, maxH, false};
}

static ControllerOutputPort make10GPort(int idx, int maxPx, int maxW = 7680, int maxH = 4320) {
    return {idx, ControllerOutputType::Ethernet_10G, maxPx, maxW, maxH, false};
}

// Helper: build EDID presets
using EP = LEDControllerProfile::EDIDPreset;

// ═══════════════════════════════════════════════════════════════════════════════
//  NOVASTAR CONTROLLERS
// ═══════════════════════════════════════════════════════════════════════════════

LEDControllerProfile LEDControllerDatabase::novastar_MCTRL300() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("MCTRL300");
    p.manufacturer    = QStringLiteral("Novastar");
    p.series          = QStringLiteral("MCTRL");
    p.description     = QStringLiteral("Entry-level sending box — 1× DVI-D, 1 Ethernet output, 1.3M pixels");
    p.maxTotalPixels  = 1310720;   // 1280×1024 = 1,310,720
    p.maxWidthSingleOutput  = 1920;
    p.maxHeightSingleOutput = 1200;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeDVI(0, 1920, 1200) };
    p.outputs         = { makeEthPort(0, 1310720, 1920, 1200) };
    p.outputPortCount = 1;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = false;
    p.supportsHDR10   = false;
    p.supportsHLG     = false;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = false;
    p.supportsPresetSwitch = false;
    p.supportsBrightnessLock = true;
    p.supportsDaisyChain = false;
    p.compatibleReceiverCards = {
        QStringLiteral("MRV300"), QStringLiteral("MRV328"),
        QStringLiteral("MRV330"), QStringLiteral("MRV336"),
        QStringLiteral("A5s"),    QStringLiteral("A8"),
        QStringLiteral("A10s+")
    };
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {1280, 1024, 60, QStringLiteral("1280×1024@60 (Max capacity)")},
        {1920, 640,  60, QStringLiteral("1920×640@60 (Wide banner)")},
        {1024, 768,  60, QStringLiteral("1024×768@60 (Standard)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::novastar_MCTRL600() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("MCTRL600");
    p.manufacturer    = QStringLiteral("Novastar");
    p.series          = QStringLiteral("MCTRL");
    p.description     = QStringLiteral("Mid-range sending box — 1× DVI-D, 2 Ethernet outputs, 2.3M pixels");
    p.maxTotalPixels  = 2359296;   // 2048×1152
    p.maxWidthSingleOutput  = 2048;
    p.maxHeightSingleOutput = 1152;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeDVI(0, 2048, 1152) };
    p.outputs         = { makeEthPort(0, 1300000, 2048, 1152),
                          makeEthPort(1, 1300000, 2048, 1152) };
    p.outputPortCount = 2;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = false;
    p.supportsHDR10   = false;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = false;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("MRV300"), QStringLiteral("MRV328"),
        QStringLiteral("MRV330"), QStringLiteral("MRV336"),
        QStringLiteral("A5s"),    QStringLiteral("A8"),
        QStringLiteral("A10s+")
    };
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {2048, 1152, 60, QStringLiteral("2048×1152@60 (Max capacity)")},
        {1920, 1200, 60, QStringLiteral("1920×1200@60 (16:10)")},
        {2560, 720,  60, QStringLiteral("2560×720@60 (Ultra-wide banner)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::novastar_MCTRL660() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("MCTRL660");
    p.manufacturer    = QStringLiteral("Novastar");
    p.series          = QStringLiteral("MCTRL");
    p.description     = QStringLiteral("Advanced sending box — HDMI+DVI inputs, 2 Ethernet, 2.6M pixels, 16-bit");
    p.maxTotalPixels  = 2621440;   // ~2560×1024
    p.maxWidthSingleOutput  = 4096;
    p.maxHeightSingleOutput = 1320;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeHDMI14(0, 4096, 2160), makeDVI(1, 2048, 1200) };
    p.outputs         = { makeEthPort(0, 1310720, 4096, 1320),
                          makeEthPort(1, 1310720, 4096, 1320) };
    p.outputPortCount = 2;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = false;
    p.supportsHDR10   = false;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("MRV300"), QStringLiteral("MRV328"),
        QStringLiteral("MRV330"), QStringLiteral("MRV336"),
        QStringLiteral("A5s"),    QStringLiteral("A8"),
        QStringLiteral("A10s+")
    };
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {2048, 1320, 60, QStringLiteral("2048×1320@60 (Max output 1)")},
        {2560, 1024, 60, QStringLiteral("2560×1024@60 (Wide)")},
        {3840, 640,  60, QStringLiteral("3840×640@60 (Ultra-wide banner)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::novastar_MCTRL4K() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("MCTRL4K");
    p.manufacturer    = QStringLiteral("Novastar");
    p.series          = QStringLiteral("MCTRL");
    p.description     = QStringLiteral("4K sending box — HDMI 2.0 4K@60, 4 Ethernet, 8.3M pixels");
    p.maxTotalPixels  = 8294400;   // 3840×2160
    p.maxWidthSingleOutput  = 3840;
    p.maxHeightSingleOutput = 2160;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeHDMI20(0, 3840, 2160, 60),
                          makeDVI(1, 2048, 1200) };
    p.outputs         = { makeEthPort(0, 2100000, 3840, 2160),
                          makeEthPort(1, 2100000, 3840, 2160),
                          makeEthPort(2, 2100000, 3840, 2160),
                          makeEthPort(3, 2100000, 3840, 2160) };
    p.outputPortCount = 4;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = true;
    p.supportsHLG     = true;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("MRV300"), QStringLiteral("MRV328"),
        QStringLiteral("MRV330"), QStringLiteral("MRV336"),
        QStringLiteral("A5s"),    QStringLiteral("A8"),
        QStringLiteral("A10s+")
    };
    p.recommendedEDID = {
        {3840, 2160, 60, QStringLiteral("3840×2160@60 (4K UHD)")},
        {3840, 2160, 30, QStringLiteral("3840×2160@30 (4K 30Hz)")},
        {3840, 1080, 60, QStringLiteral("3840×1080@60 (Dual-wide)")},
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::novastar_NovaProHD() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("NovaPro HD");
    p.manufacturer    = QStringLiteral("Novastar");
    p.series          = QStringLiteral("NovaPro");
    p.description     = QStringLiteral("All-in-one processor — HDMI/DVI/DP/SDI inputs, scaler, 4 Ethernet, 2.6M pixels");
    p.maxTotalPixels  = 2621440;
    p.maxWidthSingleOutput  = 4096;
    p.maxHeightSingleOutput = 2160;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeHDMI14(0, 4096, 2160),
                          makeDVI(1, 2048, 1200),
                          makeDP(2, 4096, 2160),
                          makeSDI(3, 1920, 1080) };
    p.outputs         = { makeEthPort(0, 660000, 4096, 2160),
                          makeEthPort(1, 660000, 4096, 2160),
                          makeEthPort(2, 660000, 4096, 2160),
                          makeEthPort(3, 660000, 4096, 2160) };
    p.outputPortCount = 4;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = false;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("MRV300"), QStringLiteral("MRV328"),
        QStringLiteral("MRV330"), QStringLiteral("MRV336"),
        QStringLiteral("A5s"),    QStringLiteral("A8"),
        QStringLiteral("A10s+")
    };
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {2560, 1024, 60, QStringLiteral("2560×1024@60 (Wide)")},
        {2048, 1200, 60, QStringLiteral("2048×1200@60 (WUXGA)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::novastar_NovaProUHD_Jr() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("NovaPro UHD Jr");
    p.manufacturer    = QStringLiteral("Novastar");
    p.series          = QStringLiteral("NovaPro");
    p.description     = QStringLiteral("Junior 4K processor — HDMI 2.0 4K@60, 4 Ethernet, 3.9M pixels");
    p.maxTotalPixels  = 3932160;
    p.maxWidthSingleOutput  = 3840;
    p.maxHeightSingleOutput = 2160;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeHDMI20(0, 3840, 2160, 60),
                          makeDVI(1, 2048, 1200) };
    p.outputs         = { makeEthPort(0, 1000000, 3840, 2160),
                          makeEthPort(1, 1000000, 3840, 2160),
                          makeEthPort(2, 1000000, 3840, 2160),
                          makeEthPort(3, 1000000, 3840, 2160) };
    p.outputPortCount = 4;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = true;
    p.supportsHLG     = true;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("MRV300"), QStringLiteral("MRV328"),
        QStringLiteral("MRV330"), QStringLiteral("MRV336"),
        QStringLiteral("A5s"),    QStringLiteral("A8"),
        QStringLiteral("A10s+")
    };
    p.recommendedEDID = {
        {3840, 2160, 60, QStringLiteral("3840×2160@60 (4K UHD)")},
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {3840, 1080, 60, QStringLiteral("3840×1080@60 (Dual-wide)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::novastar_NovaProUHD() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("NovaPro UHD");
    p.manufacturer    = QStringLiteral("Novastar");
    p.series          = QStringLiteral("NovaPro");
    p.description     = QStringLiteral("Flagship 4K processor — 4K@60p, 16 Ethernet, 10.4M pixels, HDR, 3D LUT");
    p.maxTotalPixels  = 10400000;
    p.maxWidthSingleOutput  = 7680;
    p.maxHeightSingleOutput = 4320;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeHDMI20(0, 3840, 2160, 60),
                          makeDP(1, 7680, 4320, 60),
                          makeDVI(2, 2048, 1200),
                          makeSDI(3, 1920, 1080) };
    for (int i = 0; i < 16; ++i)
        p.outputs.push_back(makeEthPort(i, 660000, 7680, 4320));
    p.outputPortCount = 16;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = true;
    p.supportsHLG     = true;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.supportsDaisyChain = true;
    p.compatibleReceiverCards = {
        QStringLiteral("MRV300"), QStringLiteral("MRV328"),
        QStringLiteral("MRV330"), QStringLiteral("MRV336"),
        QStringLiteral("A5s"),    QStringLiteral("A8"),
        QStringLiteral("A10s+")
    };
    p.recommendedEDID = {
        {3840, 2160, 60, QStringLiteral("3840×2160@60 (4K UHD)")},
        {7680, 1080, 30, QStringLiteral("7680×1080@30 (8K wide)")},
        {5760, 1080, 60, QStringLiteral("5760×1080@60 (3×Full HD)")},
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::novastar_VX4S() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("VX4S");
    p.manufacturer    = QStringLiteral("Novastar");
    p.series          = QStringLiteral("VX");
    p.description     = QStringLiteral("Video processor — HDMI+DVI, scaler/switcher, 4 Ethernet, 2.3M pixels");
    p.maxTotalPixels  = 2300000;
    p.maxWidthSingleOutput  = 3840;
    p.maxHeightSingleOutput = 1080;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeHDMI14(0, 3840, 2160),
                          makeDVI(1, 2048, 1200),
                          makeDP(2, 3840, 2160) };
    p.outputs         = { makeEthPort(0, 650000, 3840, 1080),
                          makeEthPort(1, 650000, 3840, 1080),
                          makeEthPort(2, 650000, 3840, 1080),
                          makeEthPort(3, 650000, 3840, 1080) };
    p.outputPortCount = 4;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = false;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("MRV300"), QStringLiteral("MRV328"),
        QStringLiteral("MRV330"), QStringLiteral("MRV336"),
        QStringLiteral("A5s"),    QStringLiteral("A8"),
        QStringLiteral("A10s+")
    };
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {2560, 720,  60, QStringLiteral("2560×720@60 (Wide)")},
        {3840, 600,  60, QStringLiteral("3840×600@60 (Ultra-wide)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::novastar_VX6S() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("VX6S");
    p.manufacturer    = QStringLiteral("Novastar");
    p.series          = QStringLiteral("VX");
    p.description     = QStringLiteral("Advanced video processor — 6 Ethernet, HDMI/DVI/DP/SDI, 3.9M pixels");
    p.maxTotalPixels  = 3900000;
    p.maxWidthSingleOutput  = 3840;
    p.maxHeightSingleOutput = 2160;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeHDMI20(0, 3840, 2160, 60),
                          makeDVI(1, 2048, 1200),
                          makeDP(2, 3840, 2160),
                          makeSDI(3, 1920, 1080) };
    for (int i = 0; i < 6; ++i)
        p.outputs.push_back(makeEthPort(i, 660000, 3840, 2160));
    p.outputPortCount = 6;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = true;
    p.supportsHLG     = true;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.supportsDaisyChain = true;
    p.compatibleReceiverCards = {
        QStringLiteral("MRV300"), QStringLiteral("MRV328"),
        QStringLiteral("MRV330"), QStringLiteral("MRV336"),
        QStringLiteral("A5s"),    QStringLiteral("A8"),
        QStringLiteral("A10s+")
    };
    p.recommendedEDID = {
        {3840, 2160, 60, QStringLiteral("3840×2160@60 (4K UHD)")},
        {3840, 1080, 60, QStringLiteral("3840×1080@60 (Dual-wide)")},
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::novastar_VX1000() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("VX1000");
    p.manufacturer    = QStringLiteral("Novastar");
    p.series          = QStringLiteral("VX");
    p.description     = QStringLiteral("Flagship video processor — 10 Ethernet, 10.4M pixels, 4K@60 HDR");
    p.maxTotalPixels  = 10400000;
    p.maxWidthSingleOutput  = 7680;
    p.maxHeightSingleOutput = 4320;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeHDMI20(0, 3840, 2160, 60),
                          makeDP(1, 7680, 4320, 60),
                          makeDVI(2, 2048, 1200),
                          makeSDI(3, 1920, 1080) };
    for (int i = 0; i < 10; ++i)
        p.outputs.push_back(makeEthPort(i, 1040000, 7680, 4320));
    p.outputPortCount = 10;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = true;
    p.supportsHLG     = true;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.supportsDaisyChain = true;
    p.compatibleReceiverCards = {
        QStringLiteral("MRV300"), QStringLiteral("MRV328"),
        QStringLiteral("MRV330"), QStringLiteral("MRV336"),
        QStringLiteral("A5s"),    QStringLiteral("A8"),
        QStringLiteral("A10s+")
    };
    p.recommendedEDID = {
        {3840, 2160, 60, QStringLiteral("3840×2160@60 (4K UHD)")},
        {7680, 1080, 30, QStringLiteral("7680×1080@30 (8K wide)")},
        {5760, 1080, 60, QStringLiteral("5760×1080@60 (3×FHD)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::novastar_VX16S() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("VX16S");
    p.manufacturer    = QStringLiteral("Novastar");
    p.series          = QStringLiteral("VX");
    p.description     = QStringLiteral("Ultra-high capacity processor — 16 Ethernet, 10.4M pixels");
    p.maxTotalPixels  = 10400000;
    p.maxWidthSingleOutput  = 7680;
    p.maxHeightSingleOutput = 4320;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeHDMI20(0, 3840, 2160, 60),
                          makeDP(1, 7680, 4320, 60) };
    for (int i = 0; i < 16; ++i)
        p.outputs.push_back(makeEthPort(i, 660000, 7680, 4320));
    p.outputPortCount = 16;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = true;
    p.supportsHLG     = true;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.supportsDaisyChain = true;
    p.compatibleReceiverCards = {
        QStringLiteral("MRV300"), QStringLiteral("MRV328"),
        QStringLiteral("MRV330"), QStringLiteral("MRV336"),
        QStringLiteral("A5s"),    QStringLiteral("A8"),
        QStringLiteral("A10s+")
    };
    p.recommendedEDID = {
        {3840, 2160, 60, QStringLiteral("3840×2160@60 (4K UHD)")},
        {7680, 4320, 30, QStringLiteral("7680×4320@30 (8K)")},
    };
    return p;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  NOVASTAR RECEIVER CARDS
// ═══════════════════════════════════════════════════════════════════════════════

ReceiverCardProfile LEDControllerDatabase::novastar_MRV300() {
    return { QStringLiteral("MRV300"), QStringLiteral("Novastar"),
             256, 256, 65536, ReceiverHubType::HUB75, 16,
             ColorBitDepth::Bit14, 3840, true, false, false };
}

ReceiverCardProfile LEDControllerDatabase::novastar_MRV328() {
    return { QStringLiteral("MRV328"), QStringLiteral("Novastar"),
             256, 256, 65536, ReceiverHubType::HUB75, 16,
             ColorBitDepth::Bit14, 3840, true, false, false };
}

ReceiverCardProfile LEDControllerDatabase::novastar_MRV330() {
    return { QStringLiteral("MRV330"), QStringLiteral("Novastar"),
             256, 256, 65536, ReceiverHubType::HUB75, 20,
             ColorBitDepth::Bit16, 3840, true, true, false };
}

ReceiverCardProfile LEDControllerDatabase::novastar_MRV336() {
    return { QStringLiteral("MRV336"), QStringLiteral("Novastar"),
             512, 256, 131072, ReceiverHubType::HUB75E, 20,
             ColorBitDepth::Bit16, 3840, true, true, false };
}

ReceiverCardProfile LEDControllerDatabase::novastar_A5s() {
    return { QStringLiteral("A5s"), QStringLiteral("Novastar"),
             256, 512, 131072, ReceiverHubType::HUB75, 20,
             ColorBitDepth::Bit16, 3840, true, true, false };
}

ReceiverCardProfile LEDControllerDatabase::novastar_A8() {
    return { QStringLiteral("A8"), QStringLiteral("Novastar"),
             512, 512, 262144, ReceiverHubType::HUB75E, 32,
             ColorBitDepth::Bit16, 3840, true, true, false };
}

ReceiverCardProfile LEDControllerDatabase::novastar_A10sPlus() {
    return { QStringLiteral("A10s+"), QStringLiteral("Novastar"),
             512, 512, 262144, ReceiverHubType::HUB75E, 40,
             ColorBitDepth::Bit16, 3840, true, true, true };
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LINSN CONTROLLERS
// ═══════════════════════════════════════════════════════════════════════════════

LEDControllerProfile LEDControllerDatabase::linsn_TS802D() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("TS802D");
    p.manufacturer    = QStringLiteral("Linsn");
    p.series          = QStringLiteral("TS");
    p.description     = QStringLiteral("Classic DVI sending card — 1× DVI-D, 2 Ethernet, 1.3M pixels");
    p.maxTotalPixels  = 1310720;
    p.maxWidthSingleOutput  = 2048;
    p.maxHeightSingleOutput = 640;
    p.maxCascadeDepth = 16;
    p.inputs          = { makeDVI(0, 2048, 1152) };
    p.outputs         = { makeEthPort(0, 660000, 2048, 640),
                          makeEthPort(1, 660000, 2048, 640) };
    p.outputPortCount = 2;
    p.colorDepth      = ColorBitDepth::Bit14;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = false;
    p.supportsHDR10   = false;
    p.supportsCustomEDID  = false;   // Fixed EDID modes
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = false;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("RV908"), QStringLiteral("RV908T"),
        QStringLiteral("RV916")
    };
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {1280, 1024, 60, QStringLiteral("1280×1024@60 (SXGA)")},
        {2048, 640,  60, QStringLiteral("2048×640@60 (Wide)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::linsn_TS921() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("TS921");
    p.manufacturer    = QStringLiteral("Linsn");
    p.series          = QStringLiteral("TS");
    p.description     = QStringLiteral("Advanced sending card — HDMI+DVI, 4 Ethernet, 2.6M pixels");
    p.maxTotalPixels  = 2621440;
    p.maxWidthSingleOutput  = 3840;
    p.maxHeightSingleOutput = 1080;
    p.maxCascadeDepth = 16;
    p.inputs          = { makeHDMI14(0, 3840, 2160),
                          makeDVI(1, 2048, 1200) };
    p.outputs         = { makeEthPort(0, 660000, 3840, 1080),
                          makeEthPort(1, 660000, 3840, 1080),
                          makeEthPort(2, 660000, 3840, 1080),
                          makeEthPort(3, 660000, 3840, 1080) };
    p.outputPortCount = 4;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = false;
    p.supportsHDR10   = false;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = false;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("RV908"), QStringLiteral("RV908T"),
        QStringLiteral("RV916")
    };
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {2560, 1024, 60, QStringLiteral("2560×1024@60 (Wide)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::linsn_TS952Plus() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("TS952+");
    p.manufacturer    = QStringLiteral("Linsn");
    p.series          = QStringLiteral("TS");
    p.description     = QStringLiteral("High-capacity sending card — HDMI/DVI/DP, 8 Ethernet, 5.2M pixels");
    p.maxTotalPixels  = 5242880;
    p.maxWidthSingleOutput  = 5200;
    p.maxHeightSingleOutput = 1024;
    p.maxCascadeDepth = 16;
    p.inputs          = { makeHDMI20(0, 3840, 2160),
                          makeDVI(1, 2048, 1200),
                          makeDP(2, 3840, 2160) };
    for (int i = 0; i < 8; ++i)
        p.outputs.push_back(makeEthPort(i, 660000, 5200, 1024));
    p.outputPortCount = 8;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = false;
    p.supportsHDR10   = false;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("RV908"), QStringLiteral("RV908T"),
        QStringLiteral("RV916")
    };
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {3840, 1080, 60, QStringLiteral("3840×1080@60 (4K wide)")},
        {5200, 1024, 60, QStringLiteral("5200×1024@60 (Max)")},
    };
    return p;
}

// ── Linsn Receiver Cards ─────────────────────────────────────────────────────

ReceiverCardProfile LEDControllerDatabase::linsn_RV908() {
    return { QStringLiteral("RV908"), QStringLiteral("Linsn"),
             256, 256, 65536, ReceiverHubType::HUB75, 12,
             ColorBitDepth::Bit12, 1920, true, false, false };
}

ReceiverCardProfile LEDControllerDatabase::linsn_RV908T() {
    return { QStringLiteral("RV908T"), QStringLiteral("Linsn"),
             256, 256, 65536, ReceiverHubType::HUB75, 12,
             ColorBitDepth::Bit14, 3840, true, false, false };
}

ReceiverCardProfile LEDControllerDatabase::linsn_RV916() {
    return { QStringLiteral("RV916"), QStringLiteral("Linsn"),
             512, 256, 131072, ReceiverHubType::HUB75, 16,
             ColorBitDepth::Bit16, 3840, true, true, false };
}

// ═══════════════════════════════════════════════════════════════════════════════
//  COLORLIGHT CONTROLLERS
// ═══════════════════════════════════════════════════════════════════════════════

LEDControllerProfile LEDControllerDatabase::colorlight_A35() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("A35");
    p.manufacturer    = QStringLiteral("Colorlight");
    p.series          = QStringLiteral("A");
    p.description     = QStringLiteral("Entry-level sending box — HDMI, 1 Ethernet, 1.3M pixels");
    p.maxTotalPixels  = 1310720;
    p.maxWidthSingleOutput  = 2048;
    p.maxHeightSingleOutput = 640;
    p.maxCascadeDepth = 16;
    p.inputs          = { makeHDMI14(0, 1920, 1080) };
    p.outputs         = { makeEthPort(0, 1310720, 2048, 640) };
    p.outputPortCount = 1;
    p.colorDepth      = ColorBitDepth::Bit14;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = false;
    p.supportsHDR10   = false;
    p.supportsCustomEDID  = false;
    p.supportsHotBackup   = false;
    p.supportsPresetSwitch = false;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("i5A-F"), QStringLiteral("5A-75B")
    };
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {1280, 1024, 60, QStringLiteral("1280×1024@60 (Max)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::colorlight_Z6() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("Z6");
    p.manufacturer    = QStringLiteral("Colorlight");
    p.series          = QStringLiteral("Z");
    p.description     = QStringLiteral("Mid-range sending box — HDMI, 4 Ethernet, 2.6M pixels");
    p.maxTotalPixels  = 2621440;
    p.maxWidthSingleOutput  = 4096;
    p.maxHeightSingleOutput = 1320;
    p.maxCascadeDepth = 16;
    p.inputs          = { makeHDMI14(0, 4096, 2160) };
    p.outputs         = { makeEthPort(0, 660000, 4096, 1320),
                          makeEthPort(1, 660000, 4096, 1320),
                          makeEthPort(2, 660000, 4096, 1320),
                          makeEthPort(3, 660000, 4096, 1320) };
    p.outputPortCount = 4;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = false;
    p.supportsHDR10   = false;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = false;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("i5A-F"), QStringLiteral("5A-75B")
    };
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {2560, 1024, 60, QStringLiteral("2560×1024@60 (Wide)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::colorlight_X16() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("X16");
    p.manufacturer    = QStringLiteral("Colorlight");
    p.series          = QStringLiteral("X");
    p.description     = QStringLiteral("High-capacity controller — 16 Ethernet, 10.4M pixels, HDR");
    p.maxTotalPixels  = 10400000;
    p.maxWidthSingleOutput  = 7680;
    p.maxHeightSingleOutput = 4320;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeHDMI20(0, 3840, 2160, 60),
                          makeDP(1, 7680, 4320) };
    for (int i = 0; i < 16; ++i)
        p.outputs.push_back(makeEthPort(i, 660000, 7680, 4320));
    p.outputPortCount = 16;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = true;
    p.supportsHLG     = true;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.supportsDaisyChain = true;
    p.compatibleReceiverCards = {
        QStringLiteral("i5A-F"), QStringLiteral("5A-75B")
    };
    p.recommendedEDID = {
        {3840, 2160, 60, QStringLiteral("3840×2160@60 (4K UHD)")},
        {7680, 1080, 30, QStringLiteral("7680×1080@30 (Wide)")},
    };
    return p;
}

// ── Colorlight Receiver Cards ────────────────────────────────────────────────

ReceiverCardProfile LEDControllerDatabase::colorlight_i5AF() {
    return { QStringLiteral("i5A-F"), QStringLiteral("Colorlight"),
             256, 512, 131072, ReceiverHubType::HUB75, 16,
             ColorBitDepth::Bit16, 3840, true, true, false };
}

ReceiverCardProfile LEDControllerDatabase::colorlight_5A75B() {
    return { QStringLiteral("5A-75B"), QStringLiteral("Colorlight"),
             256, 256, 65536, ReceiverHubType::HUB75, 8,
             ColorBitDepth::Bit12, 1920, true, false, false };
}

// ═══════════════════════════════════════════════════════════════════════════════
//  BROMPTON TESSERA CONTROLLERS
// ═══════════════════════════════════════════════════════════════════════════════

LEDControllerProfile LEDControllerDatabase::brompton_TesseraM2() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("Tessera M2");
    p.manufacturer    = QStringLiteral("Brompton");
    p.series          = QStringLiteral("Tessera");
    p.description     = QStringLiteral("Compact processor — HDMI, 2 Ethernet, 2.3M pixels, per-LED calibration");
    p.maxTotalPixels  = 2300000;
    p.maxWidthSingleOutput  = 3840;
    p.maxHeightSingleOutput = 2160;
    p.maxCascadeDepth = 16;
    p.inputs          = { makeHDMI14(0, 1920, 1200) };
    p.outputs         = { makeEthPort(0, 1150000, 3840, 2160),
                          makeEthPort(1, 1150000, 3840, 2160) };
    p.outputPortCount = 2;
    p.colorDepth      = ColorBitDepth::Bit12;
    p.defaultGamma    = GammaCurveType::Perceptual;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;   // Tessera famous for this
    p.supports3DLUT   = true;
    p.supportsHDR10   = false;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {
        QStringLiteral("Tessera R2"), QStringLiteral("Tessera R2+")
    };
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
        {1920, 1200, 60, QStringLiteral("1920×1200@60 (WUXGA)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::brompton_TesseraS4() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("Tessera S4");
    p.manufacturer    = QStringLiteral("Brompton");
    p.series          = QStringLiteral("Tessera");
    p.description     = QStringLiteral("Mid-range processor — HDMI+DP, 4 Ethernet, 4.6M pixels");
    p.maxTotalPixels  = 4600000;
    p.maxWidthSingleOutput  = 3840;
    p.maxHeightSingleOutput = 2160;
    p.maxCascadeDepth = 16;
    p.inputs          = { makeHDMI20(0, 3840, 2160),
                          makeDP(1, 3840, 2160) };
    for (int i = 0; i < 4; ++i)
        p.outputs.push_back(makeEthPort(i, 1150000, 3840, 2160));
    p.outputPortCount = 4;
    p.colorDepth      = ColorBitDepth::Bit12;
    p.defaultGamma    = GammaCurveType::Perceptual;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = true;
    p.supportsHLG     = true;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.supportsDaisyChain = true;
    p.compatibleReceiverCards = {
        QStringLiteral("Tessera R2"), QStringLiteral("Tessera R2+")
    };
    p.recommendedEDID = {
        {3840, 2160, 60, QStringLiteral("3840×2160@60 (4K UHD)")},
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::brompton_TesseraS8() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("Tessera S8");
    p.manufacturer    = QStringLiteral("Brompton");
    p.series          = QStringLiteral("Tessera");
    p.description     = QStringLiteral("High-end processor — 8 Ethernet, 9.2M pixels, HDR, 3D LUT");
    p.maxTotalPixels  = 9200000;
    p.maxWidthSingleOutput  = 7680;
    p.maxHeightSingleOutput = 4320;
    p.maxCascadeDepth = 16;
    p.inputs          = { makeHDMI20(0, 3840, 2160, 60),
                          makeDP(1, 7680, 4320) };
    for (int i = 0; i < 8; ++i)
        p.outputs.push_back(makeEthPort(i, 1150000, 7680, 4320));
    p.outputPortCount = 8;
    p.colorDepth      = ColorBitDepth::Bit12;
    p.defaultGamma    = GammaCurveType::Perceptual;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = true;
    p.supportsHLG     = true;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.supportsDaisyChain = true;
    p.compatibleReceiverCards = {
        QStringLiteral("Tessera R2"), QStringLiteral("Tessera R2+")
    };
    p.recommendedEDID = {
        {3840, 2160, 60, QStringLiteral("3840×2160@60 (4K UHD)")},
        {7680, 1080, 30, QStringLiteral("7680×1080@30 (Wide)")},
    };
    return p;
}

LEDControllerProfile LEDControllerDatabase::brompton_TesseraSX40() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("Tessera SX40");
    p.manufacturer    = QStringLiteral("Brompton");
    p.series          = QStringLiteral("Tessera");
    p.description     = QStringLiteral("Flagship — 4× 10G + HDMI + DP, massive capacity, HDR10/HLG, per-LED cal");
    p.maxTotalPixels  = 16000000;  // Practical: up to 16M pixels
    p.maxWidthSingleOutput  = 7680;
    p.maxHeightSingleOutput = 4320;
    p.maxCascadeDepth = 32;
    p.inputs          = { makeHDMI20(0, 3840, 2160, 60),
                          makeDP(1, 7680, 4320, 60),
                          makeSDI(2, 1920, 1080) };
    for (int i = 0; i < 4; ++i)
        p.outputs.push_back(make10GPort(i, 4000000));
    p.outputPortCount = 4;
    p.colorDepth      = ColorBitDepth::Bit16;
    p.defaultGamma    = GammaCurveType::Perceptual;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = true;
    p.supports3DLUT   = true;
    p.supportsHDR10   = true;
    p.supportsHLG     = true;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = true;
    p.supportsPresetSwitch = true;
    p.supportsBrightnessLock = true;
    p.supportsDaisyChain = true;
    p.compatibleReceiverCards = {
        QStringLiteral("Tessera R2"), QStringLiteral("Tessera R2+")
    };
    p.recommendedEDID = {
        {3840, 2160, 60, QStringLiteral("3840×2160@60 (4K UHD)")},
        {7680, 4320, 30, QStringLiteral("7680×4320@30 (8K)")},
        {7680, 2160, 60, QStringLiteral("7680×2160@60 (Dual 4K)")},
    };
    return p;
}

// ── Brompton Receiver Cards ──────────────────────────────────────────────────

ReceiverCardProfile LEDControllerDatabase::brompton_TesseraR2() {
    return { QStringLiteral("Tessera R2"), QStringLiteral("Brompton"),
             512, 512, 262144, ReceiverHubType::Custom, 16,
             ColorBitDepth::Bit12, 11520, true, true, true };
}

ReceiverCardProfile LEDControllerDatabase::brompton_TesseraR2Plus() {
    return { QStringLiteral("Tessera R2+"), QStringLiteral("Brompton"),
             512, 512, 262144, ReceiverHubType::Custom, 16,
             ColorBitDepth::Bit16, 11520, true, true, true };
}

// ═══════════════════════════════════════════════════════════════════════════════
//  DBSTAR
// ═══════════════════════════════════════════════════════════════════════════════

LEDControllerProfile LEDControllerDatabase::dbstar_HVT13IN() {
    LEDControllerProfile p;
    p.model           = QStringLiteral("HVT13IN");
    p.manufacturer    = QStringLiteral("dbstar");
    p.series          = QStringLiteral("HVT");
    p.description     = QStringLiteral("Video processor — HDMI/DVI/VGA, 8 Ethernet, 3.9M pixels");
    p.maxTotalPixels  = 3900000;
    p.maxWidthSingleOutput  = 3840;
    p.maxHeightSingleOutput = 1080;
    p.maxCascadeDepth = 16;
    p.inputs          = { makeHDMI14(0, 1920, 1200),
                          makeDVI(1, 2048, 1200) };
    for (int i = 0; i < 8; ++i)
        p.outputs.push_back(makeEthPort(i, 490000, 3840, 1080));
    p.outputPortCount = 8;
    p.colorDepth      = ColorBitDepth::Bit14;
    p.defaultGamma    = GammaCurveType::Gamma2_2;
    p.supportsCustomGamma = true;
    p.supportsPointByPointCalibration = false;
    p.supports3DLUT   = false;
    p.supportsHDR10   = false;
    p.supportsCustomEDID  = true;
    p.supportsHotBackup   = false;
    p.supportsPresetSwitch = false;
    p.supportsBrightnessLock = true;
    p.compatibleReceiverCards = {};  // Uses own receiver cards
    p.recommendedEDID = {
        {1920, 1080, 60, QStringLiteral("1920×1080@60 (Full HD)")},
    };
    return p;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Aggregate Helpers — cached via Meyer's singleton (constructed once, never freed)
// ═══════════════════════════════════════════════════════════════════════════════

const std::vector<LEDControllerProfile>& LEDControllerDatabase::allControllers() {
    static const std::vector<LEDControllerProfile> profiles = {
        // Novastar
        novastar_MCTRL300(), novastar_MCTRL600(), novastar_MCTRL660(),
        novastar_MCTRL4K(),
        novastar_NovaProHD(), novastar_NovaProUHD_Jr(), novastar_NovaProUHD(),
        novastar_VX4S(), novastar_VX6S(), novastar_VX1000(), novastar_VX16S(),
        // Linsn
        linsn_TS802D(), linsn_TS921(), linsn_TS952Plus(),
        // Colorlight
        colorlight_A35(), colorlight_Z6(), colorlight_X16(),
        // Brompton
        brompton_TesseraM2(), brompton_TesseraS4(),
        brompton_TesseraS8(), brompton_TesseraSX40(),
        // dbstar
        dbstar_HVT13IN(),
    };
    return profiles;
}

const std::vector<ReceiverCardProfile>& LEDControllerDatabase::allReceiverCards() {
    static const std::vector<ReceiverCardProfile> cards = {
        novastar_MRV300(), novastar_MRV328(), novastar_MRV330(),
        novastar_MRV336(), novastar_A5s(), novastar_A8(), novastar_A10sPlus(),
        linsn_RV908(), linsn_RV908T(), linsn_RV916(),
        colorlight_i5AF(), colorlight_5A75B(),
        brompton_TesseraR2(), brompton_TesseraR2Plus(),
    };
    return cards;
}

std::optional<LEDControllerProfile> LEDControllerDatabase::findController(const QString& model) {
    const auto& all = allControllers();
    for (const auto& c : all) {
        if (c.model.compare(model, Qt::CaseInsensitive) == 0) return c;
    }
    return std::nullopt;
}

std::optional<ReceiverCardProfile> LEDControllerDatabase::findReceiverCard(const QString& model) {
    const auto& all = allReceiverCards();
    for (const auto& r : all) {
        if (r.model.compare(model, Qt::CaseInsensitive) == 0) return r;
    }
    return std::nullopt;
}

std::vector<LEDControllerProfile> LEDControllerDatabase::controllersByManufacturer(const QString& manufacturer) {
    std::vector<LEDControllerProfile> result;
    const auto& all = allControllers();
    for (const auto& c : all) {
        if (c.manufacturer.compare(manufacturer, Qt::CaseInsensitive) == 0)
            result.push_back(c);
    }
    return result;
}

std::vector<ReceiverCardProfile> LEDControllerDatabase::receiverCardsForController(const QString& controllerModel) {
    const auto ctrl = findController(controllerModel);
    if (!ctrl) return {};

    std::vector<ReceiverCardProfile> result;
    const auto& allRx = allReceiverCards();
    for (const auto& rx : allRx) {
        if (ctrl->compatibleReceiverCards.contains(rx.model))
            result.push_back(rx);
    }
    return result;
}

} // namespace display
