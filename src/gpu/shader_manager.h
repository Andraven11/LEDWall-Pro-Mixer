#pragma once

#include <QOpenGLShaderProgram>
#include <QString>
#include <QHash>

#include <memory>

class QOpenGLContext;

namespace gpu {

/**
 * @brief Manages OpenGL shader programs: compile, link, cache, and lookup.
 *
 * Designed to be owned by the GPU manager and shared across viewports.
 * All OpenGL calls must happen on the thread that owns the context.
 */
class ShaderManager {
public:
    ShaderManager();
    ~ShaderManager();

    ShaderManager(const ShaderManager&)            = delete;
    ShaderManager& operator=(const ShaderManager&) = delete;

    /// Load vertex + fragment shader from source strings and register under `name`.
    bool loadFromSource(const QString& name,
                        const QString& vertexSource,
                        const QString& fragmentSource);

    /// Load vertex + fragment shader from files and register under `name`.
    bool loadFromFiles(const QString& name,
                       const QString& vertexPath,
                       const QString& fragmentPath);

    /// Get a compiled & linked program by name. Returns nullptr if not found.
    [[nodiscard]] QOpenGLShaderProgram* program(const QString& name) const;

    /// Convenience: bind program by name. Returns false if not found.
    bool bind(const QString& name);

    /// Release the currently bound program.
    void release();

    /// Remove a specific program.
    void remove(const QString& name);

public:
    /// Remove all programs.
    void clear();

    /// Check if a program exists by name.
    [[nodiscard]] bool contains(const QString& name) const;

    /// Number of loaded programs.
    [[nodiscard]] int count() const;

    /// Return the most recent compilation/link error message.
    [[nodiscard]] const QString& lastError() const noexcept { return m_lastError; }

    // ── Built-in shader sources (for YUV→RGB, passthrough, etc.) ───────
    static QString passthroughVertexSource();
    static QString yuv420FragmentSource();
    static QString nv12FragmentSource();

private:
    QString m_boundProgramName;  ///< Name of the currently bound program
    QHash<QString, std::shared_ptr<QOpenGLShaderProgram>> m_programs;
    QString m_lastError;
};

} // namespace gpu
