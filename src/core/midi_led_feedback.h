#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  MIDILedFeedback — drive controller LEDs from application state
//
//  Monitors application state (PGM source, PVW selection, recording,
//  playback) and sends MIDI NoteOn messages to the connected output
//  device so that the controller's RGB/LED pads reflect current state.
//
//  • Source on PGM → red (velocity 3)
//  • Source on PVW → green (velocity 1)
//  • Recording active → blinking record button (velocity 5)
//  • Selected → amber (velocity 5)
//
//  Update rate: ~10 Hz (100 ms timer), configurable.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QTimer>
#include <QVector>
#include <QHash>

namespace core {

class MIDIManager;
class MIDIMapping;

class MIDILedFeedback : public QObject {
    Q_OBJECT

public:
    explicit MIDILedFeedback(QObject* parent = nullptr);
    ~MIDILedFeedback() override = default;

    /// Wire to manager/mapping so we know which output to use and which
    /// notes correspond to which inputs.
    void setMIDIManager(MIDIManager* manager);
    void setMIDIMapping(MIDIMapping* mapping);

    /// Start / stop the feedback loop.
    void start();
    void stop();

    /// Whether feedback is currently running.
    [[nodiscard]] bool isRunning() const noexcept { return m_timer.isActive(); }

    // ── Application state setters ────────────────────────────────
    /// Set which input index is currently on PGM.
    void setPGMSource(int index);

    /// Set which input index is currently on PVW.
    void setPVWSource(int index);

    /// Set recording state.
    void setRecording(bool recording);

    /// Set selected input index (for UI highlight).
    void setSelectedInput(int index);

    /// Update rate in ms (default 100).
    void setUpdateInterval(int ms);

private slots:
    void updateLeds();

private:
    void sendLedState(int note, int velocity, int channel = 0);

    MIDIManager*  m_midiManager = nullptr;
    MIDIMapping*  m_midiMapping = nullptr;
    QTimer        m_timer;

    // Application state
    int  m_pgmSource     = -1;
    int  m_pvwSource     = -1;
    int  m_selectedInput = -1;
    bool m_recording     = false;

    // Blink state for recording LED
    bool m_blinkOn       = false;
    int  m_blinkCounter  = 0;

    // Cache of last-sent LED state to avoid redundant MIDI messages
    QHash<int, int> m_prevLedState;
};

} // namespace core
