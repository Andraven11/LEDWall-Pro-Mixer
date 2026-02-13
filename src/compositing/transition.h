#pragma once

#include <QObject>
#include <QString>
#include <QElapsedTimer>

#include <memory>
#include <functional>

namespace compositing {

struct CompositeFrame;

// ── Transition types ─────────────────────────────────────────────

enum class TransitionType {
    Cut,           ///< Instant switch (0 ms)
    Dissolve,      ///< Cross-fade / mix
    WipeLeft,      ///< Horizontal wipe left-to-right
    WipeRight,     ///< Horizontal wipe right-to-left
    WipeUp,        ///< Vertical wipe bottom-to-top
    WipeDown,      ///< Vertical wipe top-to-bottom
    WipeDiagonal,  ///< Diagonal wipe
    SlideLeft,     ///< Slide incoming from right
    SlideRight,    ///< Slide incoming from left
    SlideUp,       ///< Slide incoming from bottom
    SlideDown,     ///< Slide incoming from top
    PushLeft,      ///< Push outgoing left, incoming from right
    PushRight,     ///< Push outgoing right, incoming from left
    ZoomIn,        ///< Zoom into incoming
    ZoomOut,       ///< Zoom out of outgoing
    Stinger,       ///< Video overlay transition with alpha (custom media file)
};

/// Number of built-in transition types
inline constexpr int kTransitionTypeCount = 16;

/// Human-readable name for UI
[[nodiscard]] const char* transitionTypeName(TransitionType type) noexcept;

// ── Easing functions ─────────────────────────────────────────────

enum class EasingCurve {
    Linear,
    EaseIn,       ///< Quadratic ease-in
    EaseOut,      ///< Quadratic ease-out
    EaseInOut,    ///< Quadratic ease-in-out
    Smooth,       ///< smoothstep (Hermite)
};

/// Apply easing to a linear progress [0,1]
[[nodiscard]] float applyEasing(float t, EasingCurve curve) noexcept;

// ── Transition configuration ─────────────────────────────────────

struct TransitionConfig {
    TransitionType type     = TransitionType::Dissolve;
    int            durationMs = 1000;         ///< Duration in milliseconds
    EasingCurve    easing   = EasingCurve::Smooth;
    bool           reverse  = false;          ///< Play transition in reverse

    // Stinger-specific fields
    QString        stingerFilePath;            ///< Path to stinger video file (with alpha)
    float          stingerCutPoint = 0.5f;     ///< Normalized [0,1] where PVW→PGM swap occurs
};

// ── Transition Engine ────────────────────────────────────────────

/**
 * @brief Manages transitions between two scenes (Preview → Program).
 *
 * The TransitionEngine doesn't own Scenes or the Compositor — it only
 * tracks the state of an active transition and provides the blended
 * progress value. The MixBus drives the actual compositing.
 *
 * Workflow:
 * 1. User triggers transition (auto or T-bar)
 * 2. TransitionEngine starts with config (type, duration, easing)
 * 3. Each render tick, MixBus calls progress() to get the blend factor
 * 4. MixBus composites both scenes and blends them via Compositor::blend()
 * 5. On completion, MixBus swaps Preview ↔ Program
 *
 * T-Bar:
 *   Instead of auto-transition, the user manually controls progress [0,1]
 *   via a slider (T-bar). Call setManualProgress() each tick.
 */
class TransitionEngine : public QObject {
    Q_OBJECT

public:
    explicit TransitionEngine(QObject* parent = nullptr);
    ~TransitionEngine() override;

    // ── Configuration ────────────────────────────────────────────
    /// Set the default transition config (type + duration + easing).
    void setDefaultConfig(const TransitionConfig& config);
    [[nodiscard]] TransitionConfig defaultConfig() const noexcept { return m_defaultConfig; }

    /// Set the active transition type (for next transition).
    void setTransitionType(TransitionType type);
    [[nodiscard]] TransitionType transitionType() const noexcept { return m_defaultConfig.type; }

    /// Set transition duration in milliseconds.
    void setDurationMs(int ms);
    [[nodiscard]] int durationMs() const noexcept { return m_defaultConfig.durationMs; }

    /// Set easing curve.
    void setEasingCurve(EasingCurve curve);

    // ── Auto-transition ──────────────────────────────────────────
    /// Start an auto-transition with current config. Emits started().
    void startAutoTransition();

    /// Start with custom config (overrides default for this transition).
    void startAutoTransition(const TransitionConfig& config);

    /// Cut: instant transition (duration = 0, emits started+completed immediately).
    void cut();

    // ── T-Bar (manual) ───────────────────────────────────────────
    /// Begin a manual T-bar transition. Emits started().
    void startManualTransition();

    /// Set the T-bar position manually [0,1]. Only valid during an active manual transition.
    void setManualProgress(float progress);

    /// Complete the T-bar transition (snap to 1.0). Emits completed().
    void completeManualTransition();

    /// Cancel the T-bar transition (snap back to 0.0). Emits cancelled().
    void cancelManualTransition();

    // ── State queries ────────────────────────────────────────────
    /// Whether a transition is currently active (auto or manual).
    [[nodiscard]] bool isActive() const noexcept { return m_active; }

    /// Whether the active transition is manual (T-bar).
    [[nodiscard]] bool isManual() const noexcept { return m_manual; }

    /**
     * @brief Get the current transition progress [0,1] with easing applied.
     *
     * For auto-transition: computed from elapsed time.
     * For manual: the value set via setManualProgress().
     *
     * Returns 0.0 if no transition is active.
     */
    [[nodiscard]] float progress() const noexcept;

    /// Get the raw (linear, un-eased) progress.
    [[nodiscard]] float rawProgress() const noexcept;

    /// Get the active transition type.
    [[nodiscard]] TransitionType activeType() const noexcept { return m_activeConfig.type; }

    /// Get the active transition config.
    [[nodiscard]] TransitionConfig activeConfig() const noexcept { return m_activeConfig; }

    /**
     * @brief Tick the transition engine. Call once per render frame.
     *
     * For auto-transitions, advances the progress based on elapsed time.
     * Emits progressChanged(). When progress reaches 1.0, emits completed().
     *
     * @return current eased progress [0,1]
     */
    float tick();

signals:
    void started();                     ///< Transition has begun
    void progressChanged(float p);      ///< Progress updated (per-frame)
    void completed();                   ///< Transition finished (progress == 1.0)
    void cancelled();                   ///< Manual transition was cancelled
    void configChanged();               ///< Default config changed

private:
    void finish();   ///< Internal: finalize transition

    // Config
    TransitionConfig   m_defaultConfig;
    TransitionConfig   m_activeConfig;

    // State
    bool               m_active   = false;
    bool               m_manual   = false;
    float              m_manualProgress = 0.0f;

    // Timing (auto-transition)
    QElapsedTimer      m_timer;
    int64_t            m_startTimeNs = 0;
};

} // namespace compositing
