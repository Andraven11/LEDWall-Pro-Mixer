#include "effects/lut_effect.h"
#include "core/logger.h"

#include <QFile>
#include <QTextStream>
#include <QFileInfo>
#include <QRegularExpression>
#include <cmath>

namespace effects {

// ══════════════════════════════════════════════════════════════════════════════
//  LUTLoader
// ══════════════════════════════════════════════════════════════════════════════

LUTData LUTLoader::loadCube(const QString& filePath) {
    LUTData lut;

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        core::Logger::error(QStringLiteral("LUTLoader: cannot open '%1'").arg(filePath));
        return lut;
    }

    QTextStream stream(&file);
    int lutSize = 0;
    std::vector<float> rawData;
    rawData.reserve(33 * 33 * 33 * 3);

    while (!stream.atEnd()) {
        const QString line = stream.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;

        // Parse keywords
        if (line.startsWith("TITLE")) {
            lut.title = line.mid(6).trimmed().remove('"');
            continue;
        }
        if (line.startsWith("LUT_3D_SIZE")) {
            lutSize = line.mid(12).trimmed().toInt();
            if (lutSize < 2 || lutSize > 256) {
                core::Logger::error(QStringLiteral("LUTLoader: invalid LUT size %1").arg(lutSize));
                return lut;
            }
            rawData.reserve(lutSize * lutSize * lutSize * 3);
            continue;
        }
        if (line.startsWith("DOMAIN_MIN")) {
            const auto parts = line.mid(11).trimmed().split(' ', Qt::SkipEmptyParts);
            if (parts.size() >= 3) {
                lut.domainMin[0] = parts[0].toFloat();
                lut.domainMin[1] = parts[1].toFloat();
                lut.domainMin[2] = parts[2].toFloat();
            }
            continue;
        }
        if (line.startsWith("DOMAIN_MAX")) {
            const auto parts = line.mid(11).trimmed().split(' ', Qt::SkipEmptyParts);
            if (parts.size() >= 3) {
                lut.domainMax[0] = parts[0].toFloat();
                lut.domainMax[1] = parts[1].toFloat();
                lut.domainMax[2] = parts[2].toFloat();
            }
            continue;
        }

        // Skip 1D LUT lines
        if (line.startsWith("LUT_1D_SIZE"))
            continue;

        // Data line: R G B
        const auto parts = line.split(' ', Qt::SkipEmptyParts);
        if (parts.size() >= 3) {
            rawData.push_back(parts[0].toFloat());
            rawData.push_back(parts[1].toFloat());
            rawData.push_back(parts[2].toFloat());
        }
    }

    if (lutSize == 0) {
        // Try to infer size from data count
        const int totalTriples = static_cast<int>(rawData.size()) / 3;
        const int inferredSize = static_cast<int>(std::round(std::cbrt(totalTriples)));
        if (inferredSize * inferredSize * inferredSize == totalTriples)
            lutSize = inferredSize;
    }

    const int expected = lutSize * lutSize * lutSize * 3;
    if (lutSize == 0 || static_cast<int>(rawData.size()) < expected) {
        core::Logger::error(QStringLiteral("LUTLoader: .cube data mismatch: size=%1, expected=%2, got=%3")
                            .arg(lutSize).arg(expected).arg(static_cast<int>(rawData.size())));
        return lut;
    }

    lut.size = lutSize;
    lut.data = std::move(rawData);
    lut.valid = true;

    core::Logger::info(QStringLiteral("LUTLoader: loaded .cube '%1' (%2x%2x%2)")
                       .arg(filePath).arg(lutSize));
    return lut;
}

LUTData LUTLoader::load3DL(const QString& filePath) {
    LUTData lut;

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        core::Logger::error(QStringLiteral("LUTLoader: cannot open '%1'").arg(filePath));
        return lut;
    }

    QTextStream stream(&file);
    std::vector<float> rawData;
    int lutSize = 0;
    bool headerDone = false;

    while (!stream.atEnd()) {
        const QString line = stream.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;

        // First non-comment line in .3dl is typically the shaper LUT definition
        // e.g., "0 255" or mesh size info. Skip until we see data triplets.
        const auto parts = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);

        if (!headerDone) {
            // Try to detect header vs data
            bool isData = (parts.size() == 3);
            if (isData) {
                // Check if values look like integers (0-4095 typical for .3dl)
                bool ok1, ok2, ok3;
                parts[0].toInt(&ok1);
                parts[1].toInt(&ok2);
                parts[2].toInt(&ok3);
                if (ok1 && ok2 && ok3) headerDone = true;
                else continue;
            } else {
                continue;
            }
        }

        if (parts.size() >= 3) {
            // .3dl uses integer values, typically 0-4095 (12-bit) or 0-1023 (10-bit)
            float r = parts[0].toFloat();
            float g = parts[1].toFloat();
            float b = parts[2].toFloat();

            // Normalize: detect bit depth from max value
            rawData.push_back(r);
            rawData.push_back(g);
            rawData.push_back(b);
        }
    }

    // Infer LUT size
    const int totalTriples = static_cast<int>(rawData.size()) / 3;
    lutSize = static_cast<int>(std::round(std::cbrt(totalTriples)));
    if (lutSize * lutSize * lutSize != totalTriples || lutSize < 2) {
        core::Logger::error(QStringLiteral("LUTLoader: .3dl data count %1 doesn't form a cube").arg(totalTriples));
        return lut;
    }

    // Normalize values — find max value to determine bit depth
    float maxVal = 0.0f;
    for (float v : rawData) {
        if (v > maxVal) maxVal = v;
    }

    if (maxVal > 1.5f) {
        // Needs normalization
        float divisor = 1.0f;
        if (maxVal > 4000.0f)      divisor = 4095.0f;  // 12-bit
        else if (maxVal > 1000.0f) divisor = 1023.0f;   // 10-bit
        else if (maxVal > 250.0f)  divisor = 255.0f;    // 8-bit
        else                       divisor = maxVal;

        for (float& v : rawData) {
            v /= divisor;
        }
    }

    lut.size = lutSize;
    lut.data = std::move(rawData);
    lut.valid = true;

    core::Logger::info(QStringLiteral("LUTLoader: loaded .3dl '%1' (%2x%2x%2)")
                       .arg(filePath).arg(lutSize));
    return lut;
}

LUTData LUTLoader::load(const QString& filePath) {
    const QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == "cube")
        return loadCube(filePath);
    if (ext == "3dl")
        return load3DL(filePath);

    core::Logger::error(QStringLiteral("LUTLoader: unsupported format '.%1'").arg(ext));
    return {};
}

QStringList LUTLoader::supportedExtensions() {
    return { "cube", "3dl" };
}

// ══════════════════════════════════════════════════════════════════════════════
//  LUTEffect
// ══════════════════════════════════════════════════════════════════════════════

LUTEffect::LUTEffect(QObject* parent)
    : Effect(EffectType::LUT, QStringLiteral("LUT"), parent)
{
    addFloatParam("intensity", "Intensity", 1.0f, 0.0f, 1.0f, 0.01f, "LUT");
}

bool LUTEffect::loadLUT(const QString& filePath) {
    m_lutData = LUTLoader::load(filePath);
    if (m_lutData.valid) {
        m_lutFilePath = filePath;
        m_lutTextureId = 0; // needs re-upload
        emit effectChanged(id());
        return true;
    }
    return false;
}

QString LUTEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;
uniform sampler3D uLUTTexture;
uniform float     uIntensity;
uniform float     uLUTSize;

void main() {
    vec4 color = texture(uInputTexture, vTexCoord);

    if (uIntensity < 0.001 || uLUTSize < 1.5) {
        fragColor = color;
        return;
    }

    // Scale coordinates to account for texel centers in 3D texture
    // Avoid sampling edge texels by clamping to [0.5/N, 1.0 - 0.5/N]
    float scale = (uLUTSize - 1.0) / uLUTSize;
    float offset = 0.5 / uLUTSize;
    vec3 lutCoord = clamp(color.rgb, 0.0, 1.0) * scale + offset;

    vec3 graded = texture(uLUTTexture, lutCoord).rgb;

    fragColor = vec4(mix(color.rgb, graded, uIntensity), color.a);
}
)GLSL");
}

void LUTEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform("uIntensity", getParam("intensity"));
    setUniform("uLUTSize",   static_cast<double>(m_lutData.size));
    // Note: uLUTTexture (3D texture binding) handled by compositor
}

QJsonObject LUTEffect::toJson() const {
    auto obj = Effect::toJson();
    obj["lutFilePath"] = m_lutFilePath;
    return obj;
}

bool LUTEffect::fromJson(const QJsonObject& obj) {
    Effect::fromJson(obj);
    const QString path = obj.value("lutFilePath").toString();
    if (!path.isEmpty()) {
        loadLUT(path);
    }
    return true;
}

} // namespace effects
