#include "effects/effect.h"
#include "effects/color_grading.h"
#include "effects/keying.h"
#include "effects/blur_sharpen.h"
#include "effects/lut_effect.h"
#include "effects/utility_effects.h"
#include "ai/ai_effect.h"

namespace effects {

std::unique_ptr<Effect> EffectFactory::create(EffectType type) {
    switch (type) {
    case EffectType::ChromaKey:       return std::make_unique<ChromaKeyEffect>();
    case EffectType::LumaKey:         return std::make_unique<LumaKeyEffect>();
    case EffectType::GaussianBlur:    return std::make_unique<GaussianBlurEffect>();
    case EffectType::BoxBlur:         return std::make_unique<BoxBlurEffect>();
    case EffectType::MotionBlur:      return std::make_unique<MotionBlurEffect>();
    case EffectType::Sharpen:         return std::make_unique<SharpenEffect>();
    case EffectType::ColorGrading:    return std::make_unique<ColorGradingEffect>();
    case EffectType::LUT:             return std::make_unique<LUTEffect>();
    case EffectType::ColorCorrection: return std::make_unique<ColorCorrectionEffect>();
    case EffectType::Crop:            return std::make_unique<CropEffect>();
    case EffectType::Border:          return std::make_unique<BorderEffect>();
    case EffectType::Shadow:          return std::make_unique<ShadowEffect>();
    case EffectType::Deinterlace:     return std::make_unique<DeinterlaceEffect>();
    case EffectType::AIUpscale:        return std::make_unique<ai::AIUpscaleEffect>();
    case EffectType::AIDenoise:        return std::make_unique<ai::AIDenoiseEffect>();
    case EffectType::AIBackgroundRemoval: return std::make_unique<ai::AIBackgroundRemovalEffect>();
    default:
        return nullptr;
    }
}

std::vector<EffectType> EffectFactory::availableEffects() {
    return {
        EffectType::ChromaKey,
        EffectType::LumaKey,
        EffectType::GaussianBlur,
        EffectType::BoxBlur,
        EffectType::MotionBlur,
        EffectType::Sharpen,
        EffectType::ColorGrading,
        EffectType::ColorCorrection,
        EffectType::LUT,
        EffectType::Crop,
        EffectType::Border,
        EffectType::Shadow,
        EffectType::Deinterlace,
        EffectType::AIUpscale,
        EffectType::AIDenoise,
        EffectType::AIBackgroundRemoval,
    };
}

QString EffectFactory::effectDisplayName(EffectType type) {
    switch (type) {
    case EffectType::ChromaKey:       return QStringLiteral("Chroma Key");
    case EffectType::LumaKey:         return QStringLiteral("Luma Key");
    case EffectType::GaussianBlur:    return QStringLiteral("Gaussian Blur");
    case EffectType::BoxBlur:         return QStringLiteral("Box Blur");
    case EffectType::MotionBlur:      return QStringLiteral("Motion Blur");
    case EffectType::Sharpen:         return QStringLiteral("Sharpen");
    case EffectType::ColorGrading:    return QStringLiteral("Color Grading");
    case EffectType::LUT:             return QStringLiteral("LUT");
    case EffectType::ColorCorrection: return QStringLiteral("Color Correction");
    case EffectType::Crop:            return QStringLiteral("Crop");
    case EffectType::Border:          return QStringLiteral("Border");
    case EffectType::Shadow:          return QStringLiteral("Shadow");
    case EffectType::Deinterlace:     return QStringLiteral("Deinterlace");
    case EffectType::AIUpscale:       return QStringLiteral("AI Upscale");
    case EffectType::AIDenoise:       return QStringLiteral("AI Denoise");
    case EffectType::AIBackgroundRemoval: return QStringLiteral("AI Background Removal");
    case EffectType::Custom:          return QStringLiteral("Custom");
    }
    return QStringLiteral("Unknown");
}

QString EffectFactory::effectCategory(EffectType type) {
    switch (type) {
    case EffectType::ChromaKey:
    case EffectType::LumaKey:
        return QStringLiteral("Keying");
    case EffectType::GaussianBlur:
    case EffectType::BoxBlur:
    case EffectType::MotionBlur:
    case EffectType::Sharpen:
        return QStringLiteral("Blur & Sharpen");
    case EffectType::ColorGrading:
    case EffectType::LUT:
    case EffectType::ColorCorrection:
        return QStringLiteral("Color");
    case EffectType::Crop:
    case EffectType::Border:
    case EffectType::Shadow:
    case EffectType::Deinterlace:
        return QStringLiteral("Utility");
    case EffectType::AIUpscale:
    case EffectType::AIDenoise:
    case EffectType::AIBackgroundRemoval:
        return QStringLiteral("AI");
    case EffectType::Custom:
        return QStringLiteral("Custom");
    }
    return QStringLiteral("Other");
}

} // namespace effects
