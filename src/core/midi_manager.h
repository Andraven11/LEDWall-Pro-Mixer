#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  MIDIManager — cross-platform MIDI device discovery, I/O, and dispatch
//
//  Enumerates system MIDI ports via the Windows Multimedia (WinMM) API,
//  opens input/output ports, and dispatches incoming MIDI messages as
//  Qt signals. Thread-safe: the WinMM callback runs on a system thread
//  and posts events to the Qt event loop via QMetaObject::invokeMethod.
//
//  Future: Linux support via ALSA, macOS via CoreMIDI — same interface.
//
//  Compile guard: ENABLE_MIDI (set by CMake — ON by default on Windows).
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QStringList>
#include <QMutex>
#include <QTimer>

#include <cstdint>
#include <memory>
#include <vector>

namespace core {

// ─── MIDI message types ─────────────────────────────────────────────────────

enum class MIDIMessageType : uint8_t {
    NoteOff       = 0x80,
    NoteOn        = 0x90,
    PolyPressure  = 0xA0,
    ControlChange = 0xB0,
    ProgramChange = 0xC0,
    ChannelPressure= 0xD0,
    PitchBend     = 0xE0,
    SystemExcl    = 0xF0,
    Unknown       = 0x00
};

/// Represents a single MIDI message (parsed).
struct MIDIMessage {
    MIDIMessageType type    = MIDIMessageType::Unknown;
    uint8_t         channel = 0;   ///< 0-15
    uint8_t         data1   = 0;   ///< Note / CC number
    uint8_t         data2   = 0;   ///< Velocity / CC value
    int64_t         timestamp = 0; ///< milliseconds since port open

    /// Convenience: is this a NoteOn with velocity > 0?
    [[nodiscard]] bool isNoteOnEvent() const noexcept {
        return type == MIDIMessageType::NoteOn && data2 > 0;
    }

    /// Convenience: is this a Control Change?
    [[nodiscard]] bool isCC() const noexcept {
        return type == MIDIMessageType::ControlChange;
    }

    /// Human-readable description
    [[nodiscard]] QString toString() const;
};

// ─── Port descriptor ────────────────────────────────────────────────────────

struct MIDIPort {
    int     index = -1;        ///< System port index
    QString name;              ///< Device name
    bool    isInput = false;   ///< true = input port, false = output port
};

// ═══════════════════════════════════════════════════════════════════════════════
//  MIDIManager
// ═══════════════════════════════════════════════════════════════════════════════

class MIDIManager : public QObject {
    Q_OBJECT

public:
    explicit MIDIManager(QObject* parent = nullptr);
    ~MIDIManager() override;

    /// Enumerate MIDI ports and start polling for hot-plug changes.
    bool initialize();

    /// Close all open ports and stop polling.
    void shutdown();

    // ── Status ───────────────────────────────────────────────────
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }
    [[nodiscard]] QString statusSummary() const;

    // ── Device enumeration ───────────────────────────────────────
    [[nodiscard]] QList<MIDIPort> inputPorts() const;
    [[nodiscard]] QList<MIDIPort> outputPorts() const;

    /// Refresh the port list. Emits portsChanged() if anything changed.
    void refreshPorts();

    // ── Port open / close ────────────────────────────────────────
    /// Open a MIDI input port by index. Returns true on success.
    bool openInputPort(int portIndex);

    /// Close the currently open input port.
    void closeInputPort();

    /// Open a MIDI output port by index. Returns true on success.
    bool openOutputPort(int portIndex);

    /// Close the currently open output port.
    void closeOutputPort();

    /// Whether an input port is currently open.
    [[nodiscard]] bool isInputOpen() const noexcept { return m_inputOpen; }

    /// Whether an output port is currently open.
    [[nodiscard]] bool isOutputOpen() const noexcept { return m_outputOpen; }

    [[nodiscard]] QString openInputName() const { return m_openInputName; }
    [[nodiscard]] QString openOutputName() const { return m_openOutputName; }

    // ── Output ───────────────────────────────────────────────────
    /// Send a raw 3-byte MIDI message to the open output port.
    bool sendMessage(uint8_t status, uint8_t data1, uint8_t data2);

    /// Send a Note On message.
    bool sendNoteOn(uint8_t channel, uint8_t note, uint8_t velocity);

    /// Send a Note Off message.
    bool sendNoteOff(uint8_t channel, uint8_t note);

    /// Send a Control Change message.
    bool sendCC(uint8_t channel, uint8_t cc, uint8_t value);

signals:
    /// Emitted for every incoming MIDI message (on the Qt thread).
    void messageReceived(const core::MIDIMessage& msg);

    /// Input/output port lists changed (hot-plug).
    void portsChanged();

    /// An error occurred.
    void errorOccurred(const QString& message);

public:
    /// Called from the WinMM callback thread — posts to Qt thread.
    /// Public because the static CALLBACK trampoline in the .cpp needs access.
    void handleRawMessage(uint32_t rawMsg, uint32_t timestampMs);

private:
    void enumerateInputPorts();
    void enumerateOutputPorts();

    // Platform handles (void* to avoid #include <windows.h> in header)
    void*   m_hMidiIn  = nullptr;
    void*   m_hMidiOut = nullptr;

    bool    m_inputOpen  = false;
    bool    m_outputOpen = false;
    QString m_openInputName;
    QString m_openOutputName;

    mutable QMutex          m_mutex;
    std::vector<MIDIPort>   m_inputPorts;
    std::vector<MIDIPort>   m_outputPorts;

    QTimer  m_pollTimer;  ///< Polls for port count changes (hot-plug)
    int     m_lastInputCount  = -1;
    int     m_lastOutputCount = -1;

    bool    m_initialized = false;
};

} // namespace core
