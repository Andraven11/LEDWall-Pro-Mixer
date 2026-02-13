#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  MacroEngine — Unified action dispatcher + scriptable macro automation.
//
//  ARCHITECTURE
//  ────────────
//  All control surfaces (MIDI, HID, keyboard shortcuts) and scripted macros
//  dispatch through a single ActionDispatcher that routes string-based
//  action IDs to the appropriate backend manager.
//
//  Action ID convention (matches existing MIDIMapping / HID strings):
//     "cut"                          — instant cut PVW→PGM
//     "auto_transition"              — auto transition PVW→PGM
//     "select_pgm:<sceneId>"         — set PGM scene
//     "select_pvw:<sceneId>"         — set PVW scene
//     "transition_type:<int>"        — set transition type
//     "transition_duration:<ms>"     — set transition duration
//     "recording_stop"               — stop recording
//     "recording_pause"              — pause recording
//     "recording_resume"             — resume recording
//     "stream_stop"                  — stop streaming
//     "master_volume:<0-100>"        — set master volume percent
//     "master_mute:<0|1>"            — mute/unmute master
//     "channel_volume:<id>:<0-100>"  — set channel volume percent
//     "channel_mute:<id>:<0|1>"      — mute/unmute channel
//     "output_open:<slot>:<id>"      — open output slot
//     "output_close:<slot>"          — close output slot
//     "multiview_enable:<0|1>"       — enable/disable multi-view
//     "wait:<ms>"                    — delay (macro-only)
//
//  MACROS
//  ──────
//  A Macro is a named sequence of MacroStep objects.  Each step is either:
//    • An action  (action string executed immediately)
//    • A wait     (delay in milliseconds)
//    • A comment  (documentation, not executed)
//
//  Macros can be triggered by name, hotkey, MIDI, HID, or other macros.
//
//  Thread safety: dispatch runs on the GUI thread via queued signals.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonArray>
#include <QTimer>
#include <QMap>
#include <QVector>

#include <functional>
#include <memory>
#include <vector>

namespace compositing {
class MixBus;
}
namespace audio {
class AudioMixer;
}
namespace recording {
class RecordingEngine;
class StreamOutput;
}
namespace display {
class OutputWindowManager;
class MultiViewRenderer;
}
namespace video {
class InputManager;
}

namespace core {

// ── Macro step types ─────────────────────────────────────────────────────────

enum class MacroStepType {
    Action,   ///< Execute an action string
    Wait,     ///< Delay N milliseconds
    Comment   ///< Documentation only — not executed
};

struct MacroStep {
    MacroStepType type    = MacroStepType::Action;
    QString       action;                          ///< Action string (for Action type)
    int           waitMs  = 0;                     ///< Delay in ms (for Wait type)
    QString       comment;                         ///< Description

    [[nodiscard]] QJsonObject toJson() const;
    static MacroStep fromJson(const QJsonObject& json);
};

// ── Macro definition ─────────────────────────────────────────────────────────

struct Macro {
    QString              id;             ///< Unique identifier (UUID)
    QString              name;           ///< Human-readable name
    QString              description;    ///< Optional description
    QString              hotkey;         ///< Keyboard shortcut (e.g. "Ctrl+F1")
    QVector<MacroStep>   steps;          ///< Ordered step list
    bool                 enabled = true; ///< Can be disabled without deleting

    [[nodiscard]] QJsonObject toJson() const;
    static Macro fromJson(const QJsonObject& json);
};

// ═══════════════════════════════════════════════════════════════════════════════
//  MacroEngine
// ═══════════════════════════════════════════════════════════════════════════════

class MacroEngine : public QObject {
    Q_OBJECT

public:
    explicit MacroEngine(QObject* parent = nullptr);
    ~MacroEngine() override;

    // ── Dependency injection ─────────────────────────────────────
    void setMixBus(compositing::MixBus* bus);
    void setAudioMixer(audio::AudioMixer* mixer);
    void setRecordingEngine(recording::RecordingEngine* engine);
    void setStreamOutput(recording::StreamOutput* stream);
    void setOutputWindowManager(display::OutputWindowManager* owm);
    void setMultiViewRenderer(display::MultiViewRenderer* renderer);
    void setInputManager(video::InputManager* mgr);

    // ── Action dispatch (core API) ───────────────────────────────
    /// Execute a single action string immediately.  Returns true if recognized.
    bool dispatch(const QString& actionString);

    /// Execute a compound action "action:param1:param2" by splitting on ':'.
    bool dispatch(const QString& action, int parameter, int value);

    // ── Macro CRUD ───────────────────────────────────────────────
    QString addMacro(const QString& name);           ///< Returns new macro ID
    bool    removeMacro(const QString& macroId);
    bool    renameMacro(const QString& macroId, const QString& newName);
    Macro*  macro(const QString& macroId);
    [[nodiscard]] const Macro* macro(const QString& macroId) const;
    [[nodiscard]] QVector<Macro> macros() const;
    [[nodiscard]] int macroCount() const;

    // ── Macro step editing ───────────────────────────────────────
    bool addStep(const QString& macroId, const MacroStep& step);
    bool insertStep(const QString& macroId, int index, const MacroStep& step);
    bool removeStep(const QString& macroId, int index);
    bool moveStep(const QString& macroId, int fromIndex, int toIndex);
    bool updateStep(const QString& macroId, int index, const MacroStep& step);

    // ── Macro hotkeys ────────────────────────────────────────────
    bool setHotkey(const QString& macroId, const QString& keySequence);
    void clearHotkey(const QString& macroId);

    // ── Macro execution ──────────────────────────────────────────
    void runMacro(const QString& macroId);
    void stopMacro();                                ///< Abort running macro
    [[nodiscard]] bool isMacroRunning() const;
    [[nodiscard]] QString runningMacroId() const;
    [[nodiscard]] int     runningStepIndex() const;

    // ── Serialization ────────────────────────────────────────────
    [[nodiscard]] QJsonObject toJson() const;
    bool fromJson(const QJsonObject& json);
    bool saveToFile(const QString& filePath) const;
    bool loadFromFile(const QString& filePath);

    // ── Available actions list (for UI combo boxes) ──────────────
    [[nodiscard]] QStringList availableActions() const;

signals:
    void macroAdded(const QString& macroId);
    void macroRemoved(const QString& macroId);
    void macroChanged(const QString& macroId);
    void macrosLoaded();

    void macroStarted(const QString& macroId);
    void macroStepExecuting(const QString& macroId, int stepIndex);
    void macroCompleted(const QString& macroId);
    void macroAborted(const QString& macroId);
    void macroError(const QString& macroId, const QString& error);

    void actionDispatched(const QString& action);
    void actionFailed(const QString& action, const QString& reason);

private:
    void executeNextStep();

    // Backend pointers (non-owning)
    compositing::MixBus*           m_mixBus       = nullptr;
    audio::AudioMixer*             m_audioMixer   = nullptr;
    recording::RecordingEngine*    m_recording    = nullptr;
    recording::StreamOutput*       m_stream       = nullptr;
    display::OutputWindowManager*  m_outputMgr    = nullptr;
    display::MultiViewRenderer*    m_multiView    = nullptr;
    video::InputManager*           m_inputManager = nullptr;

    // Macros storage
    QMap<QString, Macro> m_macros;         ///< macroId → Macro

    // Execution state
    QString  m_runningMacroId;
    int      m_runningStep = -1;
    QTimer   m_stepTimer;                  ///< For wait steps
    bool     m_abortRequested = false;
};

} // namespace core
