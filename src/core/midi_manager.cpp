// ═══════════════════════════════════════════════════════════════════════════════
//  MIDIManager — Windows Multimedia (WinMM) implementation
// ═══════════════════════════════════════════════════════════════════════════════
#include "core/midi_manager.h"
#include "core/logger.h"

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

#include <QMutexLocker>
#include <QMetaObject>

namespace core {

// ─── MIDIMessage helpers ────────────────────────────────────────────────────

QString MIDIMessage::toString() const
{
    switch (type) {
    case MIDIMessageType::NoteOn:
        return QStringLiteral("NoteOn  ch=%1 note=%2 vel=%3")
            .arg(channel).arg(data1).arg(data2);
    case MIDIMessageType::NoteOff:
        return QStringLiteral("NoteOff ch=%1 note=%2 vel=%3")
            .arg(channel).arg(data1).arg(data2);
    case MIDIMessageType::ControlChange:
        return QStringLiteral("CC      ch=%1 cc=%2 val=%3")
            .arg(channel).arg(data1).arg(data2);
    case MIDIMessageType::PitchBend:
        return QStringLiteral("PitchBend ch=%1 val=%2")
            .arg(channel).arg(data1 | (data2 << 7));
    case MIDIMessageType::ProgramChange:
        return QStringLiteral("ProgramChange ch=%1 pgm=%2")
            .arg(channel).arg(data1);
    default:
        return QStringLiteral("MIDI status=0x%1 d1=%2 d2=%3")
            .arg(static_cast<uint8_t>(type), 2, 16, QChar('0'))
            .arg(data1).arg(data2);
    }
}

// ─── WinMM callback (runs on system MIDI thread) ───────────────────────────

#ifdef _WIN32

static void CALLBACK midiInCallbackTrampoline(
    HMIDIIN  /*hMidiIn*/,
    UINT     wMsg,
    DWORD_PTR dwInstance,
    DWORD_PTR dwParam1,
    DWORD_PTR dwParam2)
{
    if (wMsg == MIM_DATA) {
        auto* self       = reinterpret_cast<MIDIManager*>(dwInstance);
        auto rawMsg      = static_cast<uint32_t>(dwParam1);
        auto timestampMs = static_cast<uint32_t>(dwParam2); // ms since midiInStart
        self->handleRawMessage(rawMsg, timestampMs);
    }
}

#endif // _WIN32

// ─── Construction / Destruction ─────────────────────────────────────────────

MIDIManager::MIDIManager(QObject* parent)
    : QObject(parent)
{
    m_pollTimer.setInterval(3000);  // Poll for hot-plug every 3 s
    connect(&m_pollTimer, &QTimer::timeout, this, &MIDIManager::refreshPorts);
}

MIDIManager::~MIDIManager()
{
    shutdown();
}

// ─── Lifecycle ──────────────────────────────────────────────────────────────

bool MIDIManager::initialize()
{
    if (m_initialized)
        return true;

    core::Logger::info("MIDIManager: initializing MIDI subsystem");

#ifdef _WIN32
    enumerateInputPorts();
    enumerateOutputPorts();

    const int inCount  = static_cast<int>(m_inputPorts.size());
    const int outCount = static_cast<int>(m_outputPorts.size());
    m_lastInputCount  = inCount;
    m_lastOutputCount = outCount;

    core::Logger::info(QStringLiteral("MIDIManager: found %1 input port(s), %2 output port(s)")
        .arg(inCount).arg(outCount));

    for (const auto& p : m_inputPorts) {
        core::Logger::info(QStringLiteral("  MIDI IN  [%1]: %2").arg(p.index).arg(p.name));
    }
    for (const auto& p : m_outputPorts) {
        core::Logger::info(QStringLiteral("  MIDI OUT [%1]: %2").arg(p.index).arg(p.name));
    }

    m_pollTimer.start();
    m_initialized = true;
    return true;
#else
    core::Logger::info("MIDIManager: MIDI support only available on Windows at this time");
    m_initialized = true;
    return true;
#endif
}

void MIDIManager::shutdown()
{
    if (!m_initialized)
        return;

    core::Logger::info("MIDIManager: shutting down");
    m_pollTimer.stop();
    closeInputPort();
    closeOutputPort();

    {
        QMutexLocker lock(&m_mutex);
        m_inputPorts.clear();
        m_outputPorts.clear();
    }

    m_initialized = false;
}

// ─── Status ─────────────────────────────────────────────────────────────────

QString MIDIManager::statusSummary() const
{
    if (!m_initialized)
        return QStringLiteral("MIDIManager: not initialized");

    QMutexLocker lock(&m_mutex);
    return QStringLiteral("MIDIManager: %1 in, %2 out ports — input: %3, output: %4")
        .arg(m_inputPorts.size())
        .arg(m_outputPorts.size())
        .arg(m_inputOpen ? m_openInputName : QStringLiteral("none"))
        .arg(m_outputOpen ? m_openOutputName : QStringLiteral("none"));
}

// ─── Enumeration ────────────────────────────────────────────────────────────

QList<MIDIPort> MIDIManager::inputPorts() const
{
    QMutexLocker lock(&m_mutex);
    QList<MIDIPort> result;
    result.reserve(static_cast<int>(m_inputPorts.size()));
    for (const auto& p : m_inputPorts)
        result.append(p);
    return result;
}

QList<MIDIPort> MIDIManager::outputPorts() const
{
    QMutexLocker lock(&m_mutex);
    QList<MIDIPort> result;
    result.reserve(static_cast<int>(m_outputPorts.size()));
    for (const auto& p : m_outputPorts)
        result.append(p);
    return result;
}

void MIDIManager::enumerateInputPorts()
{
#ifdef _WIN32
    QMutexLocker lock(&m_mutex);
    m_inputPorts.clear();

    const UINT numDevs = midiInGetNumDevs();
    for (UINT i = 0; i < numDevs; ++i) {
        MIDIINCAPSW caps{};
        if (midiInGetDevCapsW(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
            MIDIPort port;
            port.index   = static_cast<int>(i);
            port.name    = QString::fromWCharArray(caps.szPname);
            port.isInput = true;
            m_inputPorts.push_back(std::move(port));
        }
    }
#endif
}

void MIDIManager::enumerateOutputPorts()
{
#ifdef _WIN32
    QMutexLocker lock(&m_mutex);
    m_outputPorts.clear();

    const UINT numDevs = midiOutGetNumDevs();
    for (UINT i = 0; i < numDevs; ++i) {
        MIDIOUTCAPSW caps{};
        if (midiOutGetDevCapsW(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
            MIDIPort port;
            port.index   = static_cast<int>(i);
            port.name    = QString::fromWCharArray(caps.szPname);
            port.isInput = false;
            m_outputPorts.push_back(std::move(port));
        }
    }
#endif
}

void MIDIManager::refreshPorts()
{
#ifdef _WIN32
    const int inCount  = static_cast<int>(midiInGetNumDevs());
    const int outCount = static_cast<int>(midiOutGetNumDevs());

    if (inCount != m_lastInputCount || outCount != m_lastOutputCount) {
        m_lastInputCount  = inCount;
        m_lastOutputCount = outCount;

        enumerateInputPorts();
        enumerateOutputPorts();

        core::Logger::info(QStringLiteral("MIDIManager: port list changed — %1 in, %2 out")
            .arg(inCount).arg(outCount));
        emit portsChanged();
    }
#endif
}

// ─── Port open / close ──────────────────────────────────────────────────────

bool MIDIManager::openInputPort(int portIndex)
{
#ifdef _WIN32
    if (m_inputOpen)
        closeInputPort();

    HMIDIIN hMidiIn = nullptr;
    MMRESULT result = midiInOpen(
        &hMidiIn,
        static_cast<UINT>(portIndex),
        reinterpret_cast<DWORD_PTR>(midiInCallbackTrampoline),
        reinterpret_cast<DWORD_PTR>(this),
        CALLBACK_FUNCTION);

    if (result != MMSYSERR_NOERROR) {
        wchar_t errBuf[256]{};
        midiInGetErrorTextW(result, errBuf, 256);
        QString errMsg = QString::fromWCharArray(errBuf);
        core::Logger::error(QStringLiteral("MIDIManager: failed to open input port %1 — %2")
            .arg(portIndex).arg(errMsg));
        emit errorOccurred(errMsg);
        return false;
    }

    m_hMidiIn = static_cast<void*>(hMidiIn);
    m_inputOpen = true;

    // Find port name
    {
        QMutexLocker lock(&m_mutex);
        for (const auto& p : m_inputPorts) {
            if (p.index == portIndex) {
                m_openInputName = p.name;
                break;
            }
        }
    }

    // Start receiving
    midiInStart(hMidiIn);

    core::Logger::info(QStringLiteral("MIDIManager: opened input port [%1] '%2'")
        .arg(portIndex).arg(m_openInputName));
    return true;
#else
    Q_UNUSED(portIndex);
    return false;
#endif
}

void MIDIManager::closeInputPort()
{
#ifdef _WIN32
    if (!m_inputOpen || !m_hMidiIn)
        return;

    auto hMidiIn = static_cast<HMIDIIN>(m_hMidiIn);
    midiInStop(hMidiIn);
    midiInReset(hMidiIn);
    midiInClose(hMidiIn);

    core::Logger::info(QStringLiteral("MIDIManager: closed input port '%1'").arg(m_openInputName));
    m_hMidiIn = nullptr;
    m_inputOpen = false;
    m_openInputName.clear();
#endif
}

bool MIDIManager::openOutputPort(int portIndex)
{
#ifdef _WIN32
    if (m_outputOpen)
        closeOutputPort();

    HMIDIOUT hMidiOut = nullptr;
    MMRESULT result = midiOutOpen(
        &hMidiOut,
        static_cast<UINT>(portIndex),
        0, 0, CALLBACK_NULL);

    if (result != MMSYSERR_NOERROR) {
        wchar_t errBuf[256]{};
        midiOutGetErrorTextW(result, errBuf, 256);
        QString errMsg = QString::fromWCharArray(errBuf);
        core::Logger::error(QStringLiteral("MIDIManager: failed to open output port %1 — %2")
            .arg(portIndex).arg(errMsg));
        emit errorOccurred(errMsg);
        return false;
    }

    m_hMidiOut = static_cast<void*>(hMidiOut);
    m_outputOpen = true;

    // Find port name
    {
        QMutexLocker lock(&m_mutex);
        for (const auto& p : m_outputPorts) {
            if (p.index == portIndex) {
                m_openOutputName = p.name;
                break;
            }
        }
    }

    core::Logger::info(QStringLiteral("MIDIManager: opened output port [%1] '%2'")
        .arg(portIndex).arg(m_openOutputName));
    return true;
#else
    Q_UNUSED(portIndex);
    return false;
#endif
}

void MIDIManager::closeOutputPort()
{
#ifdef _WIN32
    if (!m_outputOpen || !m_hMidiOut)
        return;

    auto hMidiOut = static_cast<HMIDIOUT>(m_hMidiOut);
    midiOutClose(hMidiOut);

    core::Logger::info(QStringLiteral("MIDIManager: closed output port '%1'").arg(m_openOutputName));
    m_hMidiOut = nullptr;
    m_outputOpen = false;
    m_openOutputName.clear();
#endif
}

// ─── Output ─────────────────────────────────────────────────────────────────

bool MIDIManager::sendMessage(uint8_t status, uint8_t data1, uint8_t data2)
{
#ifdef _WIN32
    if (!m_outputOpen || !m_hMidiOut)
        return false;

    auto hMidiOut = static_cast<HMIDIOUT>(m_hMidiOut);
    DWORD msg = status | (static_cast<DWORD>(data1) << 8) | (static_cast<DWORD>(data2) << 16);
    MMRESULT result = midiOutShortMsg(hMidiOut, msg);
    return result == MMSYSERR_NOERROR;
#else
    Q_UNUSED(status); Q_UNUSED(data1); Q_UNUSED(data2);
    return false;
#endif
}

bool MIDIManager::sendNoteOn(uint8_t channel, uint8_t note, uint8_t velocity)
{
    return sendMessage(static_cast<uint8_t>(0x90 | (channel & 0x0F)), note & 0x7F, velocity & 0x7F);
}

bool MIDIManager::sendNoteOff(uint8_t channel, uint8_t note)
{
    return sendMessage(static_cast<uint8_t>(0x80 | (channel & 0x0F)), note & 0x7F, 0);
}

bool MIDIManager::sendCC(uint8_t channel, uint8_t cc, uint8_t value)
{
    return sendMessage(static_cast<uint8_t>(0xB0 | (channel & 0x0F)), cc & 0x7F, value & 0x7F);
}

// ─── Raw message parsing (called from WinMM callback thread) ────────────────

void MIDIManager::handleRawMessage(uint32_t rawMsg, uint32_t timestampMs)
{
    const uint8_t statusByte = static_cast<uint8_t>(rawMsg & 0xFF);
    const uint8_t d1         = static_cast<uint8_t>((rawMsg >> 8) & 0x7F);
    const uint8_t d2         = static_cast<uint8_t>((rawMsg >> 16) & 0x7F);

    MIDIMessage msg;
    msg.data1     = d1;
    msg.data2     = d2;
    msg.channel   = statusByte & 0x0F;
    msg.timestamp = timestampMs;

    const uint8_t msgType = statusByte & 0xF0;
    switch (msgType) {
    case 0x80: msg.type = MIDIMessageType::NoteOff; break;
    case 0x90: msg.type = (d2 == 0) ? MIDIMessageType::NoteOff : MIDIMessageType::NoteOn; break;
    case 0xA0: msg.type = MIDIMessageType::PolyPressure; break;
    case 0xB0: msg.type = MIDIMessageType::ControlChange; break;
    case 0xC0: msg.type = MIDIMessageType::ProgramChange; break;
    case 0xD0: msg.type = MIDIMessageType::ChannelPressure; break;
    case 0xE0: msg.type = MIDIMessageType::PitchBend; break;
    default:   msg.type = MIDIMessageType::Unknown; return;  // Skip sysex, realtime, etc.
    }

    // Post to the Qt thread via queued invocation
    QMetaObject::invokeMethod(this, [this, msg]() {
        emit messageReceived(msg);
    }, Qt::QueuedConnection);
}

} // namespace core
