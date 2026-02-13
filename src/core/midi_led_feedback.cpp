// ═══════════════════════════════════════════════════════════════════════════════
//  MIDILedFeedback — implementation
// ═══════════════════════════════════════════════════════════════════════════════

#include "core/midi_led_feedback.h"
#include "core/midi_manager.h"
#include "core/midi_mapping.h"

#include <QDebug>

namespace core {

MIDILedFeedback::MIDILedFeedback(QObject* parent)
    : QObject(parent)
{
    m_timer.setInterval(100);  // 10 Hz
    connect(&m_timer, &QTimer::timeout, this, &MIDILedFeedback::updateLeds);
}

void MIDILedFeedback::setMIDIManager(MIDIManager* manager)
{
    m_midiManager = manager;
}

void MIDILedFeedback::setMIDIMapping(MIDIMapping* mapping)
{
    m_midiMapping = mapping;
}

void MIDILedFeedback::start()
{
    if (!m_midiManager) {
        qWarning() << "[MIDILedFeedback] Cannot start: no MIDIManager set";
        return;
    }
    m_timer.start();
    qDebug() << "[MIDILedFeedback] Started LED feedback at"
             << m_timer.interval() << "ms interval";
}

void MIDILedFeedback::stop()
{
    m_timer.stop();
    m_prevLedState.clear();
    qDebug() << "[MIDILedFeedback] Stopped LED feedback";
}

// ── Application state setters ────────────────────────────────────────────────

void MIDILedFeedback::setPGMSource(int index)   { m_pgmSource     = index; }
void MIDILedFeedback::setPVWSource(int index)   { m_pvwSource     = index; }
void MIDILedFeedback::setRecording(bool rec)    { m_recording     = rec; }
void MIDILedFeedback::setSelectedInput(int idx) { m_selectedInput = idx; }
void MIDILedFeedback::setUpdateInterval(int ms) { m_timer.setInterval(ms); }

// ── LED update logic ─────────────────────────────────────────────────────────

void MIDILedFeedback::updateLeds()
{
    if (!m_midiManager || !m_midiMapping) return;

    // Blink counter for record LED (toggle every 5 ticks = 500 ms)
    m_blinkCounter++;
    if (m_blinkCounter >= 5) {
        m_blinkCounter = 0;
        m_blinkOn = !m_blinkOn;
    }

    // Walk the current mappings and set LEDs based on action type.
    const auto mappings = m_midiMapping->allMappings();
    for (auto it = mappings.constBegin(); it != mappings.constEnd(); ++it) {
        const auto& key     = it.key();
        const auto& binding = it.value();

        // Only send LED state for NoteOn-mapped events
        // (CCs don't typically have LEDs on most controllers)
        if (key.type != MIDIMessageType::NoteOn) continue;

        int velocity = 0; // 0 = LED off

        if (binding.action == QLatin1String("select_input")) {
            int inputIndex = binding.parameter;
            if (inputIndex == m_pgmSource) {
                velocity = 3;   // Red — source is LIVE on PGM
            } else if (inputIndex == m_pvwSource) {
                velocity = 1;   // Green — source on PVW
            } else if (inputIndex == m_selectedInput) {
                velocity = 5;   // Amber — selected in UI
            }
            // else velocity = 0 → LED off
        }
        else if (binding.action == QLatin1String("cut") ||
                 binding.action == QLatin1String("auto_transition")) {
            // Always lit dimly as available actions
            velocity = 1;
        }
        else if (binding.action == QLatin1String("record_toggle")) {
            if (m_recording) {
                velocity = m_blinkOn ? 3 : 0;  // Blink red while recording
            } else {
                velocity = 1;  // Dim green when idle
            }
        }
        else if (binding.action == QLatin1String("scene_recall")) {
            velocity = 1;  // Dim — available
        }

        if (velocity != m_prevLedState.value(key.number, -1)) {
            sendLedState(key.number, velocity, key.channel);
            m_prevLedState[key.number] = velocity;
        }
    }
}

void MIDILedFeedback::sendLedState(int note, int velocity, int channel)
{
    if (!m_midiManager) return;
    m_midiManager->sendNoteOn(static_cast<uint8_t>(channel),
                              static_cast<uint8_t>(note),
                              static_cast<uint8_t>(velocity));
}

} // namespace core
