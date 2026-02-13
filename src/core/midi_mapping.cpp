// ═══════════════════════════════════════════════════════════════════════════════
//  MIDIMapping — implementation
// ═══════════════════════════════════════════════════════════════════════════════

#include "core/midi_mapping.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QStandardPaths>
#include <QDir>
#include <QDebug>

namespace core {

// ─── MIDIEventKey helpers ────────────────────────────────────────────────────

static QString messageTypeName(MIDIMessageType t) {
    switch (t) {
        case MIDIMessageType::NoteOn:          return QStringLiteral("NoteOn");
        case MIDIMessageType::NoteOff:         return QStringLiteral("NoteOff");
        case MIDIMessageType::ControlChange:   return QStringLiteral("CC");
        case MIDIMessageType::PitchBend:       return QStringLiteral("PitchBend");
        case MIDIMessageType::ProgramChange:   return QStringLiteral("ProgramChange");
        case MIDIMessageType::PolyPressure:    return QStringLiteral("PolyPressure");
        case MIDIMessageType::ChannelPressure: return QStringLiteral("ChannelPressure");
        default:                                return QStringLiteral("Unknown");
    }
}

static MIDIMessageType messageTypeFromName(const QString& name) {
    if (name == QLatin1String("NoteOn"))          return MIDIMessageType::NoteOn;
    if (name == QLatin1String("NoteOff"))         return MIDIMessageType::NoteOff;
    if (name == QLatin1String("CC"))              return MIDIMessageType::ControlChange;
    if (name == QLatin1String("PitchBend"))       return MIDIMessageType::PitchBend;
    if (name == QLatin1String("ProgramChange"))   return MIDIMessageType::ProgramChange;
    if (name == QLatin1String("PolyPressure"))    return MIDIMessageType::PolyPressure;
    if (name == QLatin1String("ChannelPressure")) return MIDIMessageType::ChannelPressure;
    return MIDIMessageType::Unknown;
}

QString MIDIEventKey::toString() const {
    return QStringLiteral("%1 ch%2 #%3")
        .arg(messageTypeName(type))
        .arg(channel)
        .arg(number);
}

// ─── MIDIActionBinding serialization ─────────────────────────────────────────

QJsonObject MIDIActionBinding::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("action")]    = action;
    obj[QStringLiteral("parameter")] = parameter;
    obj[QStringLiteral("label")]     = label;
    return obj;
}

MIDIActionBinding MIDIActionBinding::fromJson(const QJsonObject& obj) {
    MIDIActionBinding b;
    b.action    = obj.value(QStringLiteral("action")).toString();
    b.parameter = obj.value(QStringLiteral("parameter")).toInt(0);
    b.label     = obj.value(QStringLiteral("label")).toString();
    return b;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  MIDIMapping
// ═══════════════════════════════════════════════════════════════════════════════

MIDIMapping::MIDIMapping(QObject* parent)
    : QObject(parent)
{
}

void MIDIMapping::setMIDIManager(MIDIManager* manager)
{
    if (m_midiManager) {
        disconnect(m_midiManager, &MIDIManager::messageReceived,
                   this, &MIDIMapping::onMIDIMessage);
    }
    m_midiManager = manager;
    if (m_midiManager) {
        connect(m_midiManager, &MIDIManager::messageReceived,
                this, &MIDIMapping::onMIDIMessage);
    }
}

// ── Mapping CRUD ─────────────────────────────────────────────────────────────

void MIDIMapping::setMapping(const MIDIEventKey& key, const MIDIActionBinding& binding)
{
    m_mappings[key] = binding;
    emit mappingsChanged();
}

void MIDIMapping::removeMapping(const MIDIEventKey& key)
{
    if (m_mappings.remove(key)) {
        emit mappingsChanged();
    }
}

const MIDIActionBinding* MIDIMapping::findBinding(const MIDIEventKey& key) const
{
    auto it = m_mappings.constFind(key);
    if (it != m_mappings.constEnd()) {
        return &it.value();
    }
    return nullptr;
}

void MIDIMapping::clearAllMappings()
{
    m_mappings.clear();
    emit mappingsChanged();
}

// ── MIDI Learn ───────────────────────────────────────────────────────────────

void MIDIMapping::startLearn(const MIDIActionBinding& targetAction)
{
    m_learning    = true;
    m_learnTarget = targetAction;
    qDebug() << "[MIDIMapping] MIDI Learn started for action:" << targetAction.action;
}

void MIDIMapping::cancelLearn()
{
    m_learning = false;
    m_learnTarget = {};
    emit learnCancelled();
}

// ── Incoming MIDI dispatch ───────────────────────────────────────────────────

void MIDIMapping::onMIDIMessage(const core::MIDIMessage& msg)
{
    // Build lookup key
    MIDIEventKey key;
    key.type    = msg.type;
    key.channel = msg.channel;

    // For NoteOn/NoteOff/CC/PolyPressure, data1 is the note/CC number.
    // For PitchBend/ProgramChange/ChannelPressure, number stays 0.
    if (msg.type == MIDIMessageType::NoteOn  ||
        msg.type == MIDIMessageType::NoteOff ||
        msg.type == MIDIMessageType::ControlChange ||
        msg.type == MIDIMessageType::PolyPressure) {
        key.number = msg.data1;
    }

    // ── MIDI Learn ──────────────────────────────
    if (m_learning) {
        // Only learn from "significant" events
        if (msg.type == MIDIMessageType::NoteOn ||
            msg.type == MIDIMessageType::ControlChange) {
            setMapping(key, m_learnTarget);
            m_learning = false;
            QString desc = key.toString();
            qDebug() << "[MIDIMapping] Learned:" << m_learnTarget.action << "→" << desc;
            emit learnCompleted(m_learnTarget.action, desc);
            m_learnTarget = {};
        }
        return;  // swallow message during learn
    }

    // ── Normal dispatch ─────────────────────────
    const MIDIActionBinding* binding = findBinding(key);
    if (!binding) return;

    // Determine the value to send with the action.
    // For CC/PitchBend this is the continuous value; for NoteOn it's velocity.
    int value = 0;
    switch (msg.type) {
        case MIDIMessageType::NoteOn:
            value = msg.data2;   // velocity
            break;
        case MIDIMessageType::NoteOff:
            value = 0;
            break;
        case MIDIMessageType::ControlChange:
            value = msg.data2;   // CC value 0-127
            break;
        case MIDIMessageType::PitchBend:
            // data1=LSB, data2=MSB → 14-bit value, center=8192
            value = (msg.data2 << 7) | msg.data1;
            break;
        case MIDIMessageType::ProgramChange:
            value = msg.data1;
            break;
        default:
            value = msg.data2;
            break;
    }

    dispatchAction(*binding, value);
}

void MIDIMapping::dispatchAction(const MIDIActionBinding& binding, int value)
{
    emit actionTriggered(binding.action, binding.parameter, value);
}

// ── JSON serialization ───────────────────────────────────────────────────────

QJsonObject MIDIMapping::toJson() const
{
    QJsonArray arr;
    for (auto it = m_mappings.constBegin(); it != m_mappings.constEnd(); ++it) {
        QJsonObject entry;
        QJsonObject keyObj;
        keyObj[QStringLiteral("type")]    = messageTypeName(it.key().type);
        keyObj[QStringLiteral("channel")] = it.key().channel;
        keyObj[QStringLiteral("number")]  = it.key().number;
        entry[QStringLiteral("event")]    = keyObj;
        entry[QStringLiteral("binding")]  = it.value().toJson();
        arr.append(entry);
    }
    QJsonObject root;
    root[QStringLiteral("version")]  = 1;
    root[QStringLiteral("mappings")] = arr;
    return root;
}

void MIDIMapping::fromJson(const QJsonObject& obj)
{
    m_mappings.clear();
    QJsonArray arr = obj.value(QStringLiteral("mappings")).toArray();
    for (const auto& val : arr) {
        QJsonObject entry  = val.toObject();
        QJsonObject keyObj = entry.value(QStringLiteral("event")).toObject();

        MIDIEventKey key;
        key.type    = messageTypeFromName(keyObj.value(QStringLiteral("type")).toString());
        key.channel = static_cast<uint8_t>(keyObj.value(QStringLiteral("channel")).toInt(0));
        key.number  = static_cast<uint8_t>(keyObj.value(QStringLiteral("number")).toInt(0));

        MIDIActionBinding binding = MIDIActionBinding::fromJson(
            entry.value(QStringLiteral("binding")).toObject());

        m_mappings[key] = binding;
    }
    emit mappingsChanged();
}

bool MIDIMapping::saveToFile(const QString& filePath) const
{
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning() << "[MIDIMapping] Cannot save to" << filePath << file.errorString();
        return false;
    }
    QJsonDocument doc(toJson());
    file.write(doc.toJson(QJsonDocument::Indented));
    return true;
}

bool MIDIMapping::loadFromFile(const QString& filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "[MIDIMapping] Cannot open" << filePath << file.errorString();
        return false;
    }
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError) {
        qWarning() << "[MIDIMapping] JSON parse error:" << err.errorString();
        return false;
    }
    fromJson(doc.object());
    qDebug() << "[MIDIMapping] Loaded" << m_mappings.size() << "mappings from" << filePath;
    return true;
}

// ── Built-in profiles ────────────────────────────────────────────────────────

QStringList MIDIMapping::availableProfiles()
{
    return {
        QStringLiteral("generic"),
        QStringLiteral("akai_apc40"),
        QStringLiteral("akai_apc_mini"),
        QStringLiteral("akai_apc40_mk2"),
        QStringLiteral("akai_midimix"),
        QStringLiteral("behringer_xtouch_compact"),
        QStringLiteral("behringer_xtouch_mini"),
        QStringLiteral("behringer_xtouch_one"),
        QStringLiteral("behringer_bcf2000"),
    };
}

bool MIDIMapping::loadBuiltInProfile(const QString& profileName)
{
    QJsonObject p = builtInProfile(profileName);
    if (p.isEmpty()) {
        qWarning() << "[MIDIMapping] Unknown built-in profile:" << profileName;
        return false;
    }
    fromJson(p);
    qDebug() << "[MIDIMapping] Loaded built-in profile:" << profileName
             << "with" << m_mappings.size() << "mappings";
    return true;
}

// Static helper that returns hard-coded profile data.
QJsonObject MIDIMapping::builtInProfile(const QString& name)
{
    // Helper to create a single mapping entry quickly.
    auto entry = [](const QString& type, int ch, int num,
                    const QString& action, int param, const QString& label) -> QJsonObject {
        QJsonObject e;
        QJsonObject ev;
        ev[QStringLiteral("type")]    = type;
        ev[QStringLiteral("channel")] = ch;
        ev[QStringLiteral("number")]  = num;
        e[QStringLiteral("event")]    = ev;
        QJsonObject b;
        b[QStringLiteral("action")]    = action;
        b[QStringLiteral("parameter")] = param;
        b[QStringLiteral("label")]     = label;
        e[QStringLiteral("binding")]   = b;
        return e;
    };

    QJsonArray arr;

    // ── Generic profile — CC-based faders + note buttons ───────
    if (name == QLatin1String("generic")) {
        // CC 1-4 → faders for inputs 1-4
        for (int i = 0; i < 4; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, i + 1,
                             QStringLiteral("fader"), i,
                             QStringLiteral("Fader %1").arg(i + 1)));
        // Notes 0-3 → select input 1-4
        for (int i = 0; i < 4; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, i,
                             QStringLiteral("select_input"), i,
                             QStringLiteral("Select Input %1").arg(i + 1)));
        // Note 4 → cut
        arr.append(entry(QStringLiteral("NoteOn"), 0, 4,
                         QStringLiteral("cut"), 0, QStringLiteral("Cut")));
        // Note 5 → auto transition
        arr.append(entry(QStringLiteral("NoteOn"), 0, 5,
                         QStringLiteral("auto_transition"), 0,
                         QStringLiteral("Auto Transition")));
        // Note 6 → record toggle
        arr.append(entry(QStringLiteral("NoteOn"), 0, 6,
                         QStringLiteral("record_toggle"), 0,
                         QStringLiteral("Record Toggle")));
    }
    // ── Akai APC40 ────────────────────────────────────────────────
    else if (name == QLatin1String("akai_apc40")) {
        // Clip Launch pads row 0 (notes 53-57) → select input 1-5
        for (int i = 0; i < 5; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 53 + i,
                             QStringLiteral("select_input"), i,
                             QStringLiteral("Select Input %1").arg(i + 1)));
        // Channel faders (CC 7, channels 0-4) → faders
        for (int i = 0; i < 5; ++i)
            arr.append(entry(QStringLiteral("CC"), i, 7,
                             QStringLiteral("fader"), i,
                             QStringLiteral("Fader %1").arg(i + 1)));
        // Master fader (CC 14, channel 0) → master opacity
        arr.append(entry(QStringLiteral("CC"), 0, 14,
                         QStringLiteral("master_opacity"), 0,
                         QStringLiteral("Master")));
        // Scene Launch buttons (notes 82-86) → scene recall
        for (int i = 0; i < 5; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 82 + i,
                             QStringLiteral("scene_recall"), i,
                             QStringLiteral("Scene %1").arg(i + 1)));
        // Play → auto transition
        arr.append(entry(QStringLiteral("NoteOn"), 0, 91,
                         QStringLiteral("auto_transition"), 0,
                         QStringLiteral("Auto Transition")));
        // Stop All Clips → cut
        arr.append(entry(QStringLiteral("NoteOn"), 0, 81,
                         QStringLiteral("cut"), 0,
                         QStringLiteral("Cut")));
        // Record → record toggle
        arr.append(entry(QStringLiteral("NoteOn"), 0, 93,
                         QStringLiteral("record_toggle"), 0,
                         QStringLiteral("Record Toggle")));
        // Crossfader (CC 15) → T-bar
        arr.append(entry(QStringLiteral("CC"), 0, 15,
                         QStringLiteral("t_bar"), 0,
                         QStringLiteral("T-Bar")));
    }
    // ── Akai APC Mini ─────────────────────────────────────────────
    else if (name == QLatin1String("akai_apc_mini")) {
        // Bottom row pads (notes 0-7) → select input 1-8
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, i,
                             QStringLiteral("select_input"), i,
                             QStringLiteral("Select Input %1").arg(i + 1)));
        // Vertical faders (CC 48-55) → faders
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, 48 + i,
                             QStringLiteral("fader"), i,
                             QStringLiteral("Fader %1").arg(i + 1)));
        // Master fader (CC 56) → master opacity
        arr.append(entry(QStringLiteral("CC"), 0, 56,
                         QStringLiteral("master_opacity"), 0,
                         QStringLiteral("Master")));
        // Shift (note 98) → cut
        arr.append(entry(QStringLiteral("NoteOn"), 0, 98,
                         QStringLiteral("cut"), 0,
                         QStringLiteral("Cut")));
        // Row 2 pads (notes 8-15) → scene recall
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 8 + i,
                             QStringLiteral("scene_recall"), i,
                             QStringLiteral("Scene %1").arg(i + 1)));
    }
    // ── Akai APC40 MK2 ───────────────────────────────────────────
    else if (name == QLatin1String("akai_apc40_mk2")) {
        // Clip Launch pads row 0 (notes 0-7, ch0) → select input 1-8
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, i,
                             QStringLiteral("select_input"), i,
                             QStringLiteral("Select Input %1").arg(i + 1)));
        // Channel faders (CC 7, channels 0-7) → faders
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), i, 7,
                             QStringLiteral("fader"), i,
                             QStringLiteral("Fader %1").arg(i + 1)));
        // Master fader (CC 14, ch0) → master opacity
        arr.append(entry(QStringLiteral("CC"), 0, 14,
                         QStringLiteral("master_opacity"), 0,
                         QStringLiteral("Master")));
        // Device control knobs (CC 16-23, ch0) → effect parameters
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, 16 + i,
                             QStringLiteral("effect_param"), i,
                             QStringLiteral("Effect Param %1").arg(i + 1)));
        // Row 1 pads (notes 8-15) → scene recall
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 8 + i,
                             QStringLiteral("scene_recall"), i,
                             QStringLiteral("Scene %1").arg(i + 1)));
        // Scene Launch (notes 82-86) → transition type select
        for (int i = 0; i < 5; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 82 + i,
                             QStringLiteral("transition_select"), i,
                             QStringLiteral("Transition %1").arg(i + 1)));
        // Play → auto transition
        arr.append(entry(QStringLiteral("NoteOn"), 0, 91,
                         QStringLiteral("auto_transition"), 0,
                         QStringLiteral("Auto Transition")));
        // Stop All Clips → cut
        arr.append(entry(QStringLiteral("NoteOn"), 0, 81,
                         QStringLiteral("cut"), 0,
                         QStringLiteral("Cut")));
        // Record → record toggle
        arr.append(entry(QStringLiteral("NoteOn"), 0, 93,
                         QStringLiteral("record_toggle"), 0,
                         QStringLiteral("Record Toggle")));
        // Crossfader (CC 15) → T-bar
        arr.append(entry(QStringLiteral("CC"), 0, 15,
                         QStringLiteral("t_bar"), 0,
                         QStringLiteral("T-Bar")));
        // Pan knobs (CC 48-55, ch0) → volume channels 1-8
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, 48 + i,
                             QStringLiteral("volume"), i,
                             QStringLiteral("Volume %1").arg(i + 1)));
        // Solo buttons (notes 49-56) → toggle input solo
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 49 + i,
                             QStringLiteral("solo_input"), i,
                             QStringLiteral("Solo %1").arg(i + 1)));
        // A/B buttons (notes 66-73) → assign to bus A/B
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 66 + i,
                             QStringLiteral("assign_bus"), i,
                             QStringLiteral("Bus Assign %1").arg(i + 1)));
    }
    // ── Akai MIDI Mix ─────────────────────────────────────────────
    else if (name == QLatin1String("akai_midimix")) {
        // 8 channel faders (CC 19,23,27,31,49,53,57,61 — ch0) → faders
        const int faderCCs[] = {19, 23, 27, 31, 49, 53, 57, 61};
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, faderCCs[i],
                             QStringLiteral("fader"), i,
                             QStringLiteral("Fader %1").arg(i + 1)));
        // Master fader (CC 62) → master opacity
        arr.append(entry(QStringLiteral("CC"), 0, 62,
                         QStringLiteral("master_opacity"), 0,
                         QStringLiteral("Master")));
        // Knob row 1 (CC 16,20,24,28,46,50,54,58) → volume
        const int knob1CCs[] = {16, 20, 24, 28, 46, 50, 54, 58};
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, knob1CCs[i],
                             QStringLiteral("volume"), i,
                             QStringLiteral("Volume %1").arg(i + 1)));
        // Knob row 2 (CC 17,21,25,29,47,51,55,59) → effect params
        const int knob2CCs[] = {17, 21, 25, 29, 47, 51, 55, 59};
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, knob2CCs[i],
                             QStringLiteral("effect_param"), i,
                             QStringLiteral("Effect Param %1").arg(i + 1)));
        // Mute buttons (notes 1,4,7,10,13,16,19,22) → select input
        const int muteNotes[] = {1, 4, 7, 10, 13, 16, 19, 22};
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, muteNotes[i],
                             QStringLiteral("select_input"), i,
                             QStringLiteral("Select Input %1").arg(i + 1)));
        // Solo buttons (notes 2,5,8,11,14,17,20,23) → scene recall
        const int soloNotes[] = {2, 5, 8, 11, 14, 17, 20, 23};
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, soloNotes[i],
                             QStringLiteral("scene_recall"), i,
                             QStringLiteral("Scene %1").arg(i + 1)));
        // Rec Arm buttons (notes 3,6,9,12,15,18,21,24) → toggle layer
        const int recNotes[] = {3, 6, 9, 12, 15, 18, 21, 24};
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, recNotes[i],
                             QStringLiteral("toggle_layer"), i,
                             QStringLiteral("Toggle Layer %1").arg(i + 1)));
        // SEND ALL → cut
        arr.append(entry(QStringLiteral("NoteOn"), 0, 25,
                         QStringLiteral("cut"), 0,
                         QStringLiteral("Cut")));
    }
    // ── Behringer X-Touch Compact ─────────────────────────────────
    else if (name == QLatin1String("behringer_xtouch_compact")) {
        // 9 rotary encoders (CC 10-18, ch0 in MC mode) → volume / effect params
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, 10 + i,
                             QStringLiteral("volume"), i,
                             QStringLiteral("Volume %1").arg(i + 1)));
        arr.append(entry(QStringLiteral("CC"), 0, 18,
                         QStringLiteral("master_volume"), 0,
                         QStringLiteral("Master Volume")));

        // 9 faders (CC 1-9, ch0 in MC mode) → faders
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, 1 + i,
                             QStringLiteral("fader"), i,
                             QStringLiteral("Fader %1").arg(i + 1)));
        arr.append(entry(QStringLiteral("CC"), 0, 9,
                         QStringLiteral("master_opacity"), 0,
                         QStringLiteral("Master")));

        // Top row buttons (notes 32-39) → select input
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 32 + i,
                             QStringLiteral("select_input"), i,
                             QStringLiteral("Select Input %1").arg(i + 1)));

        // Middle row buttons (notes 40-47) → scene recall
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 40 + i,
                             QStringLiteral("scene_recall"), i,
                             QStringLiteral("Scene %1").arg(i + 1)));

        // Bottom row buttons (notes 48-55) → toggle layer
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 48 + i,
                             QStringLiteral("toggle_layer"), i,
                             QStringLiteral("Toggle Layer %1").arg(i + 1)));

        // Right-side transport buttons
        arr.append(entry(QStringLiteral("NoteOn"), 0, 56,
                         QStringLiteral("cut"), 0,
                         QStringLiteral("Cut")));
        arr.append(entry(QStringLiteral("NoteOn"), 0, 57,
                         QStringLiteral("auto_transition"), 0,
                         QStringLiteral("Auto Transition")));
        arr.append(entry(QStringLiteral("NoteOn"), 0, 58,
                         QStringLiteral("record_toggle"), 0,
                         QStringLiteral("Record Toggle")));
        arr.append(entry(QStringLiteral("NoteOn"), 0, 59,
                         QStringLiteral("stream_toggle"), 0,
                         QStringLiteral("Stream Toggle")));

        // Encoder push buttons (notes 0-8) → toggle effect on channel
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, i,
                             QStringLiteral("toggle_effect"), i,
                             QStringLiteral("Toggle Effect %1").arg(i + 1)));

        // Jog wheel (CC 60, relative) → T-bar
        arr.append(entry(QStringLiteral("CC"), 0, 60,
                         QStringLiteral("t_bar"), 0,
                         QStringLiteral("T-Bar")));
    }
    // ── Behringer X-Touch Mini ────────────────────────────────────
    else if (name == QLatin1String("behringer_xtouch_mini")) {
        // 8 rotary encoders (CC 1-8, ch0 in MC mode, layer A) → volume
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, 1 + i,
                             QStringLiteral("volume"), i,
                             QStringLiteral("Volume %1").arg(i + 1)));

        // Fader (CC 9, ch0) → master opacity
        arr.append(entry(QStringLiteral("CC"), 0, 9,
                         QStringLiteral("master_opacity"), 0,
                         QStringLiteral("Master")));

        // Top row buttons (notes 8-15) → select input
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 8 + i,
                             QStringLiteral("select_input"), i,
                             QStringLiteral("Select Input %1").arg(i + 1)));

        // Bottom row buttons (notes 0-7) → scene recall
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, i,
                             QStringLiteral("scene_recall"), i,
                             QStringLiteral("Scene %1").arg(i + 1)));

        // Encoder push (notes 32-39) → toggle effect
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 32 + i,
                             QStringLiteral("toggle_effect"), i,
                             QStringLiteral("Toggle Effect %1").arg(i + 1)));

        // Layer A button (note 16) → cut
        arr.append(entry(QStringLiteral("NoteOn"), 0, 16,
                         QStringLiteral("cut"), 0,
                         QStringLiteral("Cut")));
        // Layer B button (note 17) → auto transition
        arr.append(entry(QStringLiteral("NoteOn"), 0, 17,
                         QStringLiteral("auto_transition"), 0,
                         QStringLiteral("Auto Transition")));
    }
    // ── Behringer X-Touch One ─────────────────────────────────────
    else if (name == QLatin1String("behringer_xtouch_one")) {
        // Motorized fader (CC 70, ch0) → master opacity (Mackie Control emulation)
        arr.append(entry(QStringLiteral("CC"), 0, 70,
                         QStringLiteral("master_opacity"), 0,
                         QStringLiteral("Master")));
        // Encoder (CC 16, ch0) → T-bar (relative)
        arr.append(entry(QStringLiteral("CC"), 0, 16,
                         QStringLiteral("t_bar"), 0,
                         QStringLiteral("T-Bar")));
        // Rec (note 0) → record toggle
        arr.append(entry(QStringLiteral("NoteOn"), 0, 0,
                         QStringLiteral("record_toggle"), 0,
                         QStringLiteral("Record Toggle")));
        // Solo (note 1) → cut
        arr.append(entry(QStringLiteral("NoteOn"), 0, 1,
                         QStringLiteral("cut"), 0,
                         QStringLiteral("Cut")));
        // Mute (note 2) → auto transition
        arr.append(entry(QStringLiteral("NoteOn"), 0, 2,
                         QStringLiteral("auto_transition"), 0,
                         QStringLiteral("Auto Transition")));
        // Select (note 3) → select next input
        arr.append(entry(QStringLiteral("NoteOn"), 0, 3,
                         QStringLiteral("select_next_input"), 0,
                         QStringLiteral("Next Input")));
        // F1-F6 function keys (notes 54-59) → scene recall
        for (int i = 0; i < 6; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 54 + i,
                             QStringLiteral("scene_recall"), i,
                             QStringLiteral("Scene %1").arg(i + 1)));
        // Transport: Play (note 94) → stream toggle
        arr.append(entry(QStringLiteral("NoteOn"), 0, 94,
                         QStringLiteral("stream_toggle"), 0,
                         QStringLiteral("Stream Toggle")));
    }
    // ── Behringer BCF2000 ─────────────────────────────────────────
    else if (name == QLatin1String("behringer_bcf2000")) {
        // 8 motorized faders (CC 81-88, ch0 in BCF preset 1) → faders
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, 81 + i,
                             QStringLiteral("fader"), i,
                             QStringLiteral("Fader %1").arg(i + 1)));
        // 8 rotary encoders top row (CC 1-8) → volume
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, 1 + i,
                             QStringLiteral("volume"), i,
                             QStringLiteral("Volume %1").arg(i + 1)));
        // 8 rotary encoders middle row (CC 33-40) → effect params
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("CC"), 0, 33 + i,
                             QStringLiteral("effect_param"), i,
                             QStringLiteral("Effect Param %1").arg(i + 1)));
        // Push encoder row 1 (notes 33-40) → select input
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 33 + i,
                             QStringLiteral("select_input"), i,
                             QStringLiteral("Select Input %1").arg(i + 1)));
        // Top row buttons (notes 65-72) → scene recall
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 65 + i,
                             QStringLiteral("scene_recall"), i,
                             QStringLiteral("Scene %1").arg(i + 1)));
        // Bottom row buttons (notes 73-80) → toggle layer
        for (int i = 0; i < 8; ++i)
            arr.append(entry(QStringLiteral("NoteOn"), 0, 73 + i,
                             QStringLiteral("toggle_layer"), i,
                             QStringLiteral("Toggle Layer %1").arg(i + 1)));
        // Store / Learn / Edit buttons
        arr.append(entry(QStringLiteral("NoteOn"), 0, 81,
                         QStringLiteral("cut"), 0,
                         QStringLiteral("Cut")));
        arr.append(entry(QStringLiteral("NoteOn"), 0, 82,
                         QStringLiteral("auto_transition"), 0,
                         QStringLiteral("Auto Transition")));
        arr.append(entry(QStringLiteral("NoteOn"), 0, 83,
                         QStringLiteral("record_toggle"), 0,
                         QStringLiteral("Record Toggle")));
    }
    else {
        return {};  // unknown profile
    }

    QJsonObject root;
    root[QStringLiteral("version")]  = 1;
    root[QStringLiteral("mappings")] = arr;
    return root;
}

} // namespace core
