#include "gpu/shader_manager.h"
#include "core/logger.h"

#include <QFile>
#include <QTextStream>

namespace gpu {

ShaderManager::ShaderManager() = default;
ShaderManager::~ShaderManager() { clear(); }

bool ShaderManager::loadFromSource(const QString& name,
                                   const QString& vertexSource,
                                   const QString& fragmentSource) {
    auto program = std::make_shared<QOpenGLShaderProgram>();

    if (!program->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexSource)) {
        m_lastError = QStringLiteral("Vertex shader '%1': %2").arg(name, program->log());
        core::Logger::error(m_lastError);
        return false;
    }

    if (!program->addShaderFromSourceCode(QOpenGLShader::Fragment, fragmentSource)) {
        m_lastError = QStringLiteral("Fragment shader '%1': %2").arg(name, program->log());
        core::Logger::error(m_lastError);
        return false;
    }

    if (!program->link()) {
        m_lastError = QStringLiteral("Shader link '%1': %2").arg(name, program->log());
        core::Logger::error(m_lastError);
        return false;
    }

    m_programs[name] = std::move(program);
    core::Logger::info(QStringLiteral("Shader program '%1' compiled & linked").arg(name));
    return true;
}

bool ShaderManager::loadFromFiles(const QString& name,
                                  const QString& vertexPath,
                                  const QString& fragmentPath) {
    auto readFile = [](const QString& path) -> QString {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return {};
        }
        QTextStream in(&file);
        return in.readAll();
    };

    const QString vertSrc = readFile(vertexPath);
    if (vertSrc.isEmpty()) {
        m_lastError = QStringLiteral("Cannot read vertex shader file: %1").arg(vertexPath);
        core::Logger::error(m_lastError);
        return false;
    }

    const QString fragSrc = readFile(fragmentPath);
    if (fragSrc.isEmpty()) {
        m_lastError = QStringLiteral("Cannot read fragment shader file: %1").arg(fragmentPath);
        core::Logger::error(m_lastError);
        return false;
    }

    return loadFromSource(name, vertSrc, fragSrc);
}

QOpenGLShaderProgram* ShaderManager::program(const QString& name) const {
    auto it = m_programs.find(name);
    return (it != m_programs.end()) ? it->get() : nullptr;
}

bool ShaderManager::bind(const QString& name) {
    auto* prog = program(name);
    if (!prog) return false;
    m_boundProgramName = name;
    return prog->bind();
}

void ShaderManager::release() {
    // Release the specifically tracked bound program
    if (!m_boundProgramName.isEmpty()) {
        auto* prog = program(m_boundProgramName);
        if (prog) prog->release();
        m_boundProgramName.clear();
    }
}

void ShaderManager::remove(const QString& name) {
    m_programs.remove(name);
}

void ShaderManager::clear() {
    m_programs.clear();
}

bool ShaderManager::contains(const QString& name) const {
    return m_programs.contains(name);
}

int ShaderManager::count() const {
    return m_programs.size();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Built-in shader sources
// ═══════════════════════════════════════════════════════════════════════════════

QString ShaderManager::passthroughVertexSource() {
    return QStringLiteral(R"glsl(
        #version 330 core
        layout (location = 0) in vec2 aPos;
        layout (location = 1) in vec2 aTexCoord;
        out vec2 vTexCoord;
        void main() {
            gl_Position = vec4(aPos, 0.0, 1.0);
            vTexCoord = aTexCoord;
        }
    )glsl");
}

QString ShaderManager::yuv420FragmentSource() {
    return QStringLiteral(R"glsl(
        #version 330 core
        in vec2 vTexCoord;
        out vec4 FragColor;

        uniform sampler2D texY;
        uniform sampler2D texU;
        uniform sampler2D texV;

        void main() {
            float y = texture(texY, vTexCoord).r;
            float u = texture(texU, vTexCoord).r - 0.5;
            float v = texture(texV, vTexCoord).r - 0.5;

            // BT.709 YUV → RGB conversion
            float r = y + 1.5748 * v;
            float g = y - 0.1873 * u - 0.4681 * v;
            float b = y + 1.8556 * u;

            FragColor = vec4(clamp(r, 0.0, 1.0),
                             clamp(g, 0.0, 1.0),
                             clamp(b, 0.0, 1.0),
                             1.0);
        }
    )glsl");
}

QString ShaderManager::nv12FragmentSource() {
    return QStringLiteral(R"glsl(
        #version 330 core
        in vec2 vTexCoord;
        out vec4 FragColor;

        uniform sampler2D texY;
        uniform sampler2D texUV;

        void main() {
            float y  = texture(texY,  vTexCoord).r;
            vec2  uv = texture(texUV, vTexCoord).rg - vec2(0.5);

            // BT.709 YUV → RGB conversion
            float r = y + 1.5748 * uv.y;
            float g = y - 0.1873 * uv.x - 0.4681 * uv.y;
            float b = y + 1.8556 * uv.x;

            FragColor = vec4(clamp(r, 0.0, 1.0),
                             clamp(g, 0.0, 1.0),
                             clamp(b, 0.0, 1.0),
                             1.0);
        }
    )glsl");
}

} // namespace gpu
