#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  MIDIMapping — MIDI event → application action binding
//
//  Maps incoming MIDI messages (NoteOn, CC, PitchBend) to application
//  actions (cut, auto_transition, select_input, fader, volume, etc.).
//  Supports MIDI Learn mode, per-controller profiles (JSON), and
//  default profiles for known controllers (Akai APC40, APC Mini, etc.).
//
//  Thread safety: all public methods are safe from the UI thread.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QMap>
#include <QJsonObject>
#include <QJsonArray>

#include "core/midi_manager.h"

namespace core {

// ─── MIDI Event key (for mapping lookup) ────────────────────────────────────

struct MIDIEventKey {
    MIDIMessageType type    = MIDIMessageType::Unknown;
    uint8_t         channel = 0;
    uint8_t         number  = 0;   ///< Note or CC number

    bool operator<(const MIDIEventKey& other) const noexcept {
        if (type != other.type) return static_cast<uint8_t>(type) < static_cast<uint8_t>(other.type);
        if (channel != other.channel) return channel < other.channel;
        return number < other.number;
    }

    bool operator==(const MIDIEventKey& other) const noexcept {
        return type == other.type && channel == other.channel && number == other.number;
    }

    [[nodiscard]] QString toString() const;
};

// ─── Action binding ─────────────────────────────────────────────────────────

struct MIDIActionBinding {
    QString action;      ///< e.g. "cut", "auto_transition", "select_input", "fader", "volume"
    int     parameter = 0; ///< e.g. input index for "select_input", channel for "volume"
    QString label;       ///< Human-readable label for UI

    [[nodiscard]] QJsonObject toJson() const;
    static MIDIActionBinding fromJson(const QJsonObject& obj);
};

// ═══════════════════════════════════════════════════════════════════════════════
//  MIDIMapping
// ═══════════════════════════════════════════════════════════════════════════════

class MIDIMapping : public QObject {
    Q_OBJECT

public:
    explicit MIDIMapping(QObject* parent = nullptr);
    ~MIDIMapping() override = default;

    /// Set the MIDIManager to receive messages from.
    void setMIDIManager(MIDIManager* manager);

    // ── Mapping management ───────────────────────────────────────
    /// Add or update a mapping.
    void setMapping(const MIDIEventKey& key, const MIDIActionBinding& binding);

    /// Remove a mapping.
    void removeMapping(const MIDIEventKey& key);

    /// Get the binding for a MIDI event, or nullptr if none.
    [[nodiscard]] const MIDIActionBinding* findBinding(const MIDIEventKey& key) const;

    /// Get all current mappings.
    [[nodiscard]] QMap<MIDIEventKey, MIDIActionBinding> allMappings() const { return m_mappings; }

    /// Remove all mappings.
    void clearAllMappings();

    /// Number of active mappings.
    [[nodiscard]] int mappingCount() const { return m_mappings.size(); }

    // ── MIDI Learn mode ──────────────────────────────────────────
    /// Enter MIDI Learn mode — the next incoming MIDI event will be
    /// bound to the specified action.
    void startLearn(const MIDIActionBinding& targetAction);

    /// Cancel MIDI Learn mode without binding.
    void cancelLearn();

    /// Whether MIDI Learn mode is active.
    [[nodiscard]] bool isLearning() const noexcept { return m_learning; }

    // ── Profile serialization ────────────────────────────────────
    /// Save all mappings to a JSON object.
    [[nodiscard]] QJsonObject toJson() const;

    /// Load mappings from a JSON object. Replaces existing mappings.
    void fromJson(const QJsonObject& obj);

    /// Save to a file.
    bool saveToFile(const QString& filePath) const;

    /// Load from a file.
    bool loadFromFile(const QString& filePath);

    /// Load a built-in profile by name ("akai_apc40", "akai_apc_mini", "generic").
    bool loadBuiltInProfile(const QString& profileName);

    /// Available built-in profile names.
    [[nodiscard]] static QStringList availableProfiles();

signals:
    /// An action was triggered by an incoming MIDI message.
    void actionTriggered(const QString& action, int parameter, int value);

    /// MIDI Learn completed — a new binding was created.
    void learnCompleted(const QString& action, const QString& midiDescription);

    /// MIDI Learn cancelled.
    void learnCancelled();

    /// Mappings changed (added/removed/loaded).
    void mappingsChanged();

private slots:
    void onMIDIMessage(const core::MIDIMessage& msg);

private:
    void dispatchAction(const MIDIActionBinding& binding, int value);
    static QJsonObject builtInProfile(const QString& name);

    MIDIManager* m_midiManager = nullptr;
    QMap<MIDIEventKey, MIDIActionBinding> m_mappings;

    // MIDI Learn state
    bool               m_learning = false;
    MIDIActionBinding  m_learnTarget;
};

} // namespace core
