#pragma once

#include "effect.h"

#include <vector>

namespace effects {

// ══════════════════════════════════════════════════════════════════════════════
//  LUTData — Parsed 3D LUT data from .cube or .3dl files
// ══════════════════════════════════════════════════════════════════════════════

struct LUTData {
    int         size = 0;          // LUT dimension (e.g., 33 for 33x33x33)
    QString     title;
    float       domainMin[3] = {0.0f, 0.0f, 0.0f};
    float       domainMax[3] = {1.0f, 1.0f, 1.0f};
    std::vector<float> data;       // R,G,B triplets, size^3 * 3 floats
    bool        valid = false;
};

// ══════════════════════════════════════════════════════════════════════════════
//  LUTLoader — Parse .cube and .3dl LUT files
// ══════════════════════════════════════════════════════════════════════════════

class LUTLoader {
public:
    /// Load a .cube file (Adobe/Resolve standard)
    static LUTData loadCube(const QString& filePath);

    /// Load a .3dl file (Autodesk/Lustre format)
    static LUTData load3DL(const QString& filePath);

    /// Auto-detect format by extension and load
    static LUTData load(const QString& filePath);

    /// Supported file extensions
    static QStringList supportedExtensions();
};

// ══════════════════════════════════════════════════════════════════════════════
//  LUTEffect — Apply a 3D LUT to the image
// ══════════════════════════════════════════════════════════════════════════════

class LUTEffect : public Effect {
    Q_OBJECT

public:
    explicit LUTEffect(QObject* parent = nullptr);

    /// Load LUT from file. Returns true on success.
    bool loadLUT(const QString& filePath);

    /// Get the loaded LUT data (for 3D texture upload by Compositor)
    [[nodiscard]] const LUTData& lutData() const noexcept { return m_lutData; }
    [[nodiscard]] bool hasLUT() const noexcept { return m_lutData.valid; }
    [[nodiscard]] QString lutFilePath() const noexcept { return m_lutFilePath; }

    /// The 3D texture ID assigned by the compositor after upload
    void setLUTTextureId(uint32_t texId) { m_lutTextureId = texId; }
    [[nodiscard]] uint32_t lutTextureId() const noexcept { return m_lutTextureId; }

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;

    [[nodiscard]] QJsonObject toJson() const override;
    bool fromJson(const QJsonObject& obj) override;

private:
    LUTData     m_lutData;
    QString     m_lutFilePath;
    uint32_t    m_lutTextureId = 0;
};

} // namespace effects
