#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  GL Utilities — Debug macros and helpers for OpenGL error checking.
//
//  GL_CHECK(stmt):
//    In Debug builds: executes the GL call, then calls glGetError() and logs
//    any error with file/line info via Logger::error().
//    In Release builds: just executes the statement with zero overhead.
//
//  GL_CHECK_ERRORS():
//    Clears any pending GL errors and logs them. Use after sequences of
//    calls where per-call checking would be too expensive.
//
//  Usage:
//    GL_CHECK(glBindTexture(GL_TEXTURE_2D, tex));
//    GL_CHECK(glDrawArrays(GL_TRIANGLES, 0, 3));
//    GL_CHECK_ERRORS();
//
//  These macros are safe to use in any file that includes OpenGL headers.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QOpenGLFunctions>

#ifdef QT_DEBUG

#include "core/logger.h"

namespace gpu {
namespace detail {

/// Convert GLenum error to string
inline const char* glErrorString(GLenum err) {
    switch (err) {
    case GL_NO_ERROR:                      return "GL_NO_ERROR";
    case GL_INVALID_ENUM:                  return "GL_INVALID_ENUM";
    case GL_INVALID_VALUE:                 return "GL_INVALID_VALUE";
    case GL_INVALID_OPERATION:             return "GL_INVALID_OPERATION";
    case GL_INVALID_FRAMEBUFFER_OPERATION: return "GL_INVALID_FRAMEBUFFER_OPERATION";
    case GL_OUT_OF_MEMORY:                 return "GL_OUT_OF_MEMORY";
    case GL_STACK_UNDERFLOW:               return "GL_STACK_UNDERFLOW";
    case GL_STACK_OVERFLOW:                return "GL_STACK_OVERFLOW";
    default:                               return "GL_UNKNOWN_ERROR";
    }
}

/// Check and log all pending GL errors. Returns true if any error was found.
inline bool checkGLErrors(const char* file, int line, const char* stmt) {
    bool hadError = false;
    auto* f = QOpenGLContext::currentContext()
                  ? QOpenGLContext::currentContext()->functions()
                  : nullptr;
    if (!f) return false;

    GLenum err;
    while ((err = f->glGetError()) != GL_NO_ERROR) {
        core::Logger::error(QStringLiteral("GL ERROR %1 (%2) at %3:%4 — %5")
            .arg(err, 0, 16)
            .arg(QString::fromLatin1(glErrorString(err)))
            .arg(QString::fromLatin1(file))
            .arg(line)
            .arg(QString::fromLatin1(stmt)));
        hadError = true;
    }
    return hadError;
}

} // namespace detail
} // namespace gpu

/// Execute a GL statement and check for errors in Debug builds.
#define GL_CHECK(stmt) \
    do { \
        stmt; \
        gpu::detail::checkGLErrors(__FILE__, __LINE__, #stmt); \
    } while (0)

/// Clear and log any pending GL errors.
#define GL_CHECK_ERRORS() \
    gpu::detail::checkGLErrors(__FILE__, __LINE__, "(pending)")

#else // Release builds — zero overhead

#define GL_CHECK(stmt)     do { stmt; } while (0)
#define GL_CHECK_ERRORS()  ((void)0)

#endif // QT_DEBUG
