#include "core/macro_engine.h"
#include "core/logger.h"

#include "compositing/mix_bus.h"
#include "compositing/scene.h"
#include "compositing/transition.h"
#include "audio/audio_mixer.h"
#include "audio/audio_channel.h"
#include "recording/recording_engine.h"
#include "recording/stream_output.h"
#include "display/output_window_manager.h"
#include "display/multi_view_renderer.h"
#include "video/input_manager.h"

#include <QJsonDocument>
#include <QFile>
#include <QUuid>

namespace core {

// ═══════════════════════════════════════════════════════════════════════════════
//  MacroStep serialization
// ═══════════════════════════════════════════════════════════════════════════════

QJsonObject MacroStep::toJson() const
{
    QJsonObject obj;
    switch (type) {
    case MacroStepType::Action:  obj["type"] = QStringLiteral("action");  break;
    case MacroStepType::Wait:    obj["type"] = QStringLiteral("wait");    break;
    case MacroStepType::Comment: obj["type"] = QStringLiteral("comment"); break;
    }
    if (!action.isEmpty())  obj["action"]  = action;
    if (waitMs > 0)         obj["waitMs"]  = waitMs;
    if (!comment.isEmpty()) obj["comment"] = comment;
    return obj;
}

MacroStep MacroStep::fromJson(const QJsonObject& json)
{
    MacroStep s;
    const QString t = json.value("type").toString();
    if (t == QLatin1String("wait"))         s.type = MacroStepType::Wait;
    else if (t == QLatin1String("comment")) s.type = MacroStepType::Comment;
    else                                    s.type = MacroStepType::Action;

    s.action  = json.value("action").toString();
    s.waitMs  = json.value("waitMs").toInt(0);
    s.comment = json.value("comment").toString();
    return s;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Macro serialization
// ═══════════════════════════════════════════════════════════════════════════════

QJsonObject Macro::toJson() const
{
    QJsonObject obj;
    obj["id"]          = id;
    obj["name"]        = name;
    obj["description"] = description;
    obj["hotkey"]      = hotkey;
    obj["enabled"]     = enabled;

    QJsonArray stepsArr;
    for (const auto& step : steps)
        stepsArr.append(step.toJson());
    obj["steps"] = stepsArr;
    return obj;
}

Macro Macro::fromJson(const QJsonObject& json)
{
    Macro m;
    m.id          = json.value("id").toString();
    m.name        = json.value("name").toString();
    m.description = json.value("description").toString();
    m.hotkey      = json.value("hotkey").toString();
    m.enabled     = json.value("enabled").toBool(true);

    const QJsonArray arr = json.value("steps").toArray();
    m.steps.reserve(arr.size());
    for (const auto& val : arr)
        m.steps.append(MacroStep::fromJson(val.toObject()));
    return m;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  MacroEngine — Construction
// ═══════════════════════════════════════════════════════════════════════════════

MacroEngine::MacroEngine(QObject* parent)
    : QObject(parent)
{
    m_stepTimer.setSingleShot(true);
    connect(&m_stepTimer, &QTimer::timeout, this, &MacroEngine::executeNextStep);
}

MacroEngine::~MacroEngine()
{
    stopMacro();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Dependency injection
// ═══════════════════════════════════════════════════════════════════════════════

void MacroEngine::setMixBus(compositing::MixBus* bus)               { m_mixBus       = bus; }
void MacroEngine::setAudioMixer(audio::AudioMixer* mixer)           { m_audioMixer   = mixer; }
void MacroEngine::setRecordingEngine(recording::RecordingEngine* e)  { m_recording    = e; }
void MacroEngine::setStreamOutput(recording::StreamOutput* s)        { m_stream       = s; }
void MacroEngine::setOutputWindowManager(display::OutputWindowManager* o) { m_outputMgr = o; }
void MacroEngine::setMultiViewRenderer(display::MultiViewRenderer* r) { m_multiView   = r; }
void MacroEngine::setInputManager(video::InputManager* mgr)          { m_inputManager = mgr; }

// ═══════════════════════════════════════════════════════════════════════════════
//  Action dispatch — core router
// ═══════════════════════════════════════════════════════════════════════════════

bool MacroEngine::dispatch(const QString& actionString)
{
    if (actionString.isEmpty()) return false;

    // Split "action:param1:param2" into parts
    const QStringList parts = actionString.split(QLatin1Char(':'));
    const QString& cmd = parts[0];

    // ── Transition actions ───────────────────────────────────────
    if (cmd == QLatin1String("cut")) {
        if (!m_mixBus) { emit actionFailed(actionString, tr("MixBus not available")); return false; }
        m_mixBus->cut();
        Logger::info(QStringLiteral("[Macro] CUT executed"));
        emit actionDispatched(actionString);
        return true;
    }

    if (cmd == QLatin1String("auto_transition") || cmd == QLatin1String("auto")) {
        if (!m_mixBus) { emit actionFailed(actionString, tr("MixBus not available")); return false; }
        m_mixBus->autoTransition();
        Logger::info(QStringLiteral("[Macro] AUTO transition executed"));
        emit actionDispatched(actionString);
        return true;
    }

    // ── Scene selection ──────────────────────────────────────────
    if (cmd == QLatin1String("select_pgm") && parts.size() >= 2) {
        if (!m_mixBus) { emit actionFailed(actionString, tr("MixBus not available")); return false; }
        m_mixBus->setProgramScene(parts[1]);
        Logger::info(QStringLiteral("[Macro] PGM → %1").arg(parts[1]));
        emit actionDispatched(actionString);
        return true;
    }

    if (cmd == QLatin1String("select_pvw") && parts.size() >= 2) {
        if (!m_mixBus) { emit actionFailed(actionString, tr("MixBus not available")); return false; }
        m_mixBus->setPreviewScene(parts[1]);
        Logger::info(QStringLiteral("[Macro] PVW → %1").arg(parts[1]));
        emit actionDispatched(actionString);
        return true;
    }

    // ── Transition config ────────────────────────────────────────
    if (cmd == QLatin1String("transition_type") && parts.size() >= 2) {
        if (!m_mixBus || !m_mixBus->transitionEngine()) {
            emit actionFailed(actionString, tr("TransitionEngine not available"));
            return false;
        }
        bool ok = false;
        const int type = parts[1].toInt(&ok);
        if (ok) {
            m_mixBus->transitionEngine()->setTransitionType(
                static_cast<compositing::TransitionType>(type));
            Logger::info(QStringLiteral("[Macro] Transition type → %1").arg(type));
            emit actionDispatched(actionString);
            return true;
        }
    }

    if (cmd == QLatin1String("transition_duration") && parts.size() >= 2) {
        if (!m_mixBus || !m_mixBus->transitionEngine()) {
            emit actionFailed(actionString, tr("TransitionEngine not available"));
            return false;
        }
        bool ok = false;
        const int ms = parts[1].toInt(&ok);
        if (ok && ms > 0) {
            m_mixBus->transitionEngine()->setDurationMs(ms);
            Logger::info(QStringLiteral("[Macro] Transition duration → %1ms").arg(ms));
            emit actionDispatched(actionString);
            return true;
        }
    }

    // ── Recording ────────────────────────────────────────────────
    if (cmd == QLatin1String("recording_stop")) {
        if (!m_recording) { emit actionFailed(actionString, tr("RecordingEngine not available")); return false; }
        m_recording->stopRecording();
        Logger::info("[Macro] Recording stopped");
        emit actionDispatched(actionString);
        return true;
    }

    if (cmd == QLatin1String("recording_pause")) {
        if (!m_recording) { emit actionFailed(actionString, tr("RecordingEngine not available")); return false; }
        m_recording->pauseRecording();
        Logger::info("[Macro] Recording paused");
        emit actionDispatched(actionString);
        return true;
    }

    if (cmd == QLatin1String("recording_resume")) {
        if (!m_recording) { emit actionFailed(actionString, tr("RecordingEngine not available")); return false; }
        m_recording->resumeRecording();
        Logger::info("[Macro] Recording resumed");
        emit actionDispatched(actionString);
        return true;
    }

    // ── Streaming ────────────────────────────────────────────────
    if (cmd == QLatin1String("stream_stop")) {
        if (!m_stream) { emit actionFailed(actionString, tr("StreamOutput not available")); return false; }
        m_stream->stopStream();
        Logger::info("[Macro] Streaming stopped");
        emit actionDispatched(actionString);
        return true;
    }

    // ── Audio ────────────────────────────────────────────────────
    if (cmd == QLatin1String("master_volume") && parts.size() >= 2) {
        if (!m_audioMixer) { emit actionFailed(actionString, tr("AudioMixer not available")); return false; }
        bool ok = false;
        const int pct = parts[1].toInt(&ok);
        if (ok) {
            m_audioMixer->setMasterVolumePercent(std::clamp(pct, 0, 100));
            Logger::info(QStringLiteral("[Macro] Master volume → %1%%").arg(pct));
            emit actionDispatched(actionString);
            return true;
        }
    }

    if (cmd == QLatin1String("master_mute") && parts.size() >= 2) {
        if (!m_audioMixer) { emit actionFailed(actionString, tr("AudioMixer not available")); return false; }
        m_audioMixer->setMasterMuted(parts[1] != QLatin1String("0"));
        Logger::info(QStringLiteral("[Macro] Master mute → %1").arg(parts[1]));
        emit actionDispatched(actionString);
        return true;
    }

    if (cmd == QLatin1String("channel_volume") && parts.size() >= 3) {
        if (!m_audioMixer) { emit actionFailed(actionString, tr("AudioMixer not available")); return false; }
        auto* ch = m_audioMixer->channel(parts[1]);
        if (!ch) { emit actionFailed(actionString, tr("Audio channel not found: %1").arg(parts[1])); return false; }
        bool ok = false;
        const int pct = parts[2].toInt(&ok);
        if (ok) {
            ch->setVolumePercent(std::clamp(pct, 0, 100));
            Logger::info(QStringLiteral("[Macro] Channel %1 volume → %2%%").arg(parts[1]).arg(pct));
            emit actionDispatched(actionString);
            return true;
        }
    }

    if (cmd == QLatin1String("channel_mute") && parts.size() >= 3) {
        if (!m_audioMixer) { emit actionFailed(actionString, tr("AudioMixer not available")); return false; }
        auto* ch = m_audioMixer->channel(parts[1]);
        if (!ch) { emit actionFailed(actionString, tr("Audio channel not found: %1").arg(parts[1])); return false; }
        ch->setMuted(parts[2] != QLatin1String("0"));
        Logger::info(QStringLiteral("[Macro] Channel %1 mute → %2").arg(parts[1], parts[2]));
        emit actionDispatched(actionString);
        return true;
    }

    if (cmd == QLatin1String("afv") && parts.size() >= 2) {
        if (!m_audioMixer) { emit actionFailed(actionString, tr("AudioMixer not available")); return false; }
        m_audioMixer->setAudioFollowsVideo(parts[1] != QLatin1String("0"));
        Logger::info(QStringLiteral("[Macro] AFV → %1").arg(parts[1]));
        emit actionDispatched(actionString);
        return true;
    }

    // ── Output management ────────────────────────────────────────
    if (cmd == QLatin1String("output_open") && parts.size() >= 3) {
        if (!m_outputMgr) { emit actionFailed(actionString, tr("OutputWindowManager not available")); return false; }
        bool ok = false;
        const int slot = parts[1].toInt(&ok);
        if (ok) {
            m_outputMgr->openOutput(slot, parts[2]);
            Logger::info(QStringLiteral("[Macro] Output slot %1 → %2").arg(slot).arg(parts[2]));
            emit actionDispatched(actionString);
            return true;
        }
    }

    if (cmd == QLatin1String("output_close") && parts.size() >= 2) {
        if (!m_outputMgr) { emit actionFailed(actionString, tr("OutputWindowManager not available")); return false; }
        bool ok = false;
        const int slot = parts[1].toInt(&ok);
        if (ok) {
            m_outputMgr->closeOutput(slot);
            Logger::info(QStringLiteral("[Macro] Output slot %1 closed").arg(slot));
            emit actionDispatched(actionString);
            return true;
        }
    }

    // ── Multi-View ───────────────────────────────────────────────
    if (cmd == QLatin1String("multiview_enable") && parts.size() >= 2) {
        if (!m_multiView) { emit actionFailed(actionString, tr("MultiViewRenderer not available")); return false; }
        m_multiView->setEnabled(parts[1] != QLatin1String("0"));
        Logger::info(QStringLiteral("[Macro] Multi-View → %1").arg(parts[1]));
        emit actionDispatched(actionString);
        return true;
    }

    // ── Wait (macro-only) ────────────────────────────────────────
    if (cmd == QLatin1String("wait") && parts.size() >= 2) {
        // Wait is handled by the macro runner, not here.
        // If dispatched directly, just log it.
        Logger::debug(QStringLiteral("[Macro] Wait %1ms (no-op in direct dispatch)").arg(parts[1]));
        emit actionDispatched(actionString);
        return true;
    }

    // ── Run another macro ────────────────────────────────────────
    if (cmd == QLatin1String("run_macro") && parts.size() >= 2) {
        if (isMacroRunning()) {
            emit actionFailed(actionString, tr("Cannot nest macro execution"));
            return false;
        }
        runMacro(parts[1]);
        emit actionDispatched(actionString);
        return true;
    }

    // Unrecognized action
    Logger::warn(QStringLiteral("[Macro] Unknown action: %1").arg(actionString));
    emit actionFailed(actionString, tr("Unknown action"));
    return false;
}

bool MacroEngine::dispatch(const QString& action, int parameter, int value)
{
    // Build compound action string — matches MIDIMapping convention
    if (action == QLatin1String("select_input") || action == QLatin1String("select_pvw")) {
        // parameter = scene index
        if (!m_mixBus) return false;
        auto* scene = m_mixBus->sceneAt(parameter);
        if (!scene) return false;
        return dispatch(QStringLiteral("select_pvw:%1").arg(scene->id()));
    }

    if (action == QLatin1String("fader") || action == QLatin1String("t_bar")) {
        // value = 0-127 MIDI range → 0.0-1.0
        if (!m_mixBus || !m_mixBus->transitionEngine()) return false;
        const float progress = static_cast<float>(value) / 127.0f;
        auto* te = m_mixBus->transitionEngine();
        if (!te->isActive())
            te->startManualTransition();
        te->setManualProgress(progress);
        if (progress >= 1.0f)
            te->completeManualTransition();
        return true;
    }

    if (action == QLatin1String("volume")) {
        // parameter = channel index, value = 0-127
        if (!m_audioMixer) return false;
        const int pct = (value * 100) / 127;
        if (parameter == -1) {
            m_audioMixer->setMasterVolumePercent(pct);
        } else {
            auto channels = m_audioMixer->channels();
            if (parameter >= 0 && parameter < static_cast<int>(channels.size())) {
                channels[static_cast<size_t>(parameter)]->setVolumePercent(pct);
            }
        }
        return true;
    }

    // Default: dispatch as plain string
    return dispatch(action);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Macro CRUD
// ═══════════════════════════════════════════════════════════════════════════════

QString MacroEngine::addMacro(const QString& name)
{
    Macro m;
    m.id   = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m.name = name.isEmpty() ? tr("New Macro") : name;
    m_macros.insert(m.id, m);
    emit macroAdded(m.id);
    Logger::info(QStringLiteral("[Macro] Created macro '%1' (%2)").arg(m.name, m.id));
    return m.id;
}

bool MacroEngine::removeMacro(const QString& macroId)
{
    if (!m_macros.contains(macroId)) return false;
    if (m_runningMacroId == macroId) stopMacro();
    m_macros.remove(macroId);
    emit macroRemoved(macroId);
    return true;
}

bool MacroEngine::renameMacro(const QString& macroId, const QString& newName)
{
    auto it = m_macros.find(macroId);
    if (it == m_macros.end()) return false;
    it->name = newName;
    emit macroChanged(macroId);
    return true;
}

Macro* MacroEngine::macro(const QString& macroId)
{
    auto it = m_macros.find(macroId);
    return it != m_macros.end() ? &(*it) : nullptr;
}

const Macro* MacroEngine::macro(const QString& macroId) const
{
    auto it = m_macros.find(macroId);
    return it != m_macros.end() ? &(*it) : nullptr;
}

QVector<Macro> MacroEngine::macros() const
{
    QVector<Macro> result;
    result.reserve(m_macros.size());
    for (const auto& m : m_macros)
        result.append(m);
    return result;
}

int MacroEngine::macroCount() const { return m_macros.size(); }

// ═══════════════════════════════════════════════════════════════════════════════
//  Macro step editing
// ═══════════════════════════════════════════════════════════════════════════════

bool MacroEngine::addStep(const QString& macroId, const MacroStep& step)
{
    auto it = m_macros.find(macroId);
    if (it == m_macros.end()) return false;
    it->steps.append(step);
    emit macroChanged(macroId);
    return true;
}

bool MacroEngine::insertStep(const QString& macroId, int index, const MacroStep& step)
{
    auto it = m_macros.find(macroId);
    if (it == m_macros.end()) return false;
    if (index < 0 || index > it->steps.size()) return false;
    it->steps.insert(index, step);
    emit macroChanged(macroId);
    return true;
}

bool MacroEngine::removeStep(const QString& macroId, int index)
{
    auto it = m_macros.find(macroId);
    if (it == m_macros.end()) return false;
    if (index < 0 || index >= it->steps.size()) return false;
    it->steps.removeAt(index);
    emit macroChanged(macroId);
    return true;
}

bool MacroEngine::moveStep(const QString& macroId, int fromIndex, int toIndex)
{
    auto it = m_macros.find(macroId);
    if (it == m_macros.end()) return false;
    const int count = it->steps.size();
    if (fromIndex < 0 || fromIndex >= count) return false;
    if (toIndex < 0 || toIndex >= count) return false;
    if (fromIndex == toIndex) return true;

    MacroStep step = it->steps[fromIndex];
    it->steps.removeAt(fromIndex);
    it->steps.insert(toIndex, step);
    emit macroChanged(macroId);
    return true;
}

bool MacroEngine::updateStep(const QString& macroId, int index, const MacroStep& step)
{
    auto it = m_macros.find(macroId);
    if (it == m_macros.end()) return false;
    if (index < 0 || index >= it->steps.size()) return false;
    it->steps[index] = step;
    emit macroChanged(macroId);
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Hotkey management
// ═══════════════════════════════════════════════════════════════════════════════

bool MacroEngine::setHotkey(const QString& macroId, const QString& keySequence)
{
    auto it = m_macros.find(macroId);
    if (it == m_macros.end()) return false;
    it->hotkey = keySequence;
    emit macroChanged(macroId);
    return true;
}

void MacroEngine::clearHotkey(const QString& macroId)
{
    auto it = m_macros.find(macroId);
    if (it == m_macros.end()) return;
    it->hotkey.clear();
    emit macroChanged(macroId);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Macro execution
// ═══════════════════════════════════════════════════════════════════════════════

void MacroEngine::runMacro(const QString& macroId)
{
    if (isMacroRunning()) {
        Logger::warn(QStringLiteral("[Macro] Cannot run '%1' — macro '%2' already running")
                         .arg(macroId, m_runningMacroId));
        return;
    }

    auto it = m_macros.find(macroId);
    if (it == m_macros.end()) {
        Logger::warn(QStringLiteral("[Macro] Macro not found: %1").arg(macroId));
        emit macroError(macroId, tr("Macro not found"));
        return;
    }

    if (!it->enabled) {
        Logger::info(QStringLiteral("[Macro] Macro '%1' is disabled").arg(it->name));
        return;
    }

    if (it->steps.isEmpty()) {
        Logger::info(QStringLiteral("[Macro] Macro '%1' has no steps").arg(it->name));
        emit macroCompleted(macroId);
        return;
    }

    m_runningMacroId = macroId;
    m_runningStep    = 0;
    m_abortRequested = false;

    Logger::info(QStringLiteral("[Macro] Running macro '%1' (%2 steps)")
                     .arg(it->name).arg(it->steps.size()));
    emit macroStarted(macroId);

    executeNextStep();
}

void MacroEngine::stopMacro()
{
    if (!isMacroRunning()) return;

    m_abortRequested = true;
    m_stepTimer.stop();

    const QString id = m_runningMacroId;
    m_runningMacroId.clear();
    m_runningStep = -1;

    Logger::info(QStringLiteral("[Macro] Macro aborted: %1").arg(id));
    emit macroAborted(id);
}

bool MacroEngine::isMacroRunning() const   { return !m_runningMacroId.isEmpty(); }
QString MacroEngine::runningMacroId() const { return m_runningMacroId; }
int     MacroEngine::runningStepIndex() const { return m_runningStep; }

void MacroEngine::executeNextStep()
{
    if (m_abortRequested || m_runningMacroId.isEmpty()) return;

    auto it = m_macros.find(m_runningMacroId);
    if (it == m_macros.end()) {
        m_runningMacroId.clear();
        m_runningStep = -1;
        return;
    }

    // Check if all steps done
    if (m_runningStep >= it->steps.size()) {
        const QString id = m_runningMacroId;
        m_runningMacroId.clear();
        m_runningStep = -1;
        Logger::info(QStringLiteral("[Macro] Macro completed: %1").arg(id));
        emit macroCompleted(id);
        return;
    }

    const MacroStep& step = it->steps[m_runningStep];
    emit macroStepExecuting(m_runningMacroId, m_runningStep);

    switch (step.type) {
    case MacroStepType::Action:
        dispatch(step.action);
        ++m_runningStep;
        // Continue immediately (use 0ms timer to keep event loop responsive)
        QTimer::singleShot(0, this, &MacroEngine::executeNextStep);
        break;

    case MacroStepType::Wait:
    {
        const int ms = std::max(1, step.waitMs);
        Logger::debug(QStringLiteral("[Macro] Waiting %1ms at step %2")
                          .arg(ms).arg(m_runningStep));
        ++m_runningStep;
        m_stepTimer.start(ms);
        break;
    }

    case MacroStepType::Comment:
        // Skip comments
        ++m_runningStep;
        QTimer::singleShot(0, this, &MacroEngine::executeNextStep);
        break;
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Serialization
// ═══════════════════════════════════════════════════════════════════════════════

QJsonObject MacroEngine::toJson() const
{
    QJsonObject obj;
    QJsonArray macrosArr;
    for (const auto& m : m_macros)
        macrosArr.append(m.toJson());
    obj["macros"] = macrosArr;
    return obj;
}

bool MacroEngine::fromJson(const QJsonObject& json)
{
    m_macros.clear();
    const QJsonArray arr = json.value("macros").toArray();
    for (const auto& val : arr) {
        Macro m = Macro::fromJson(val.toObject());
        if (!m.id.isEmpty())
            m_macros.insert(m.id, m);
    }
    emit macrosLoaded();
    return true;
}

bool MacroEngine::saveToFile(const QString& filePath) const
{
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        Logger::error(QStringLiteral("[Macro] Cannot save to %1").arg(filePath));
        return false;
    }
    file.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    Logger::info(QStringLiteral("[Macro] Saved %1 macros to %2")
                     .arg(m_macros.size()).arg(filePath));
    return true;
}

bool MacroEngine::loadFromFile(const QString& filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        Logger::warn(QStringLiteral("[Macro] Cannot open %1").arg(filePath));
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (doc.isNull()) {
        Logger::error(QStringLiteral("[Macro] Invalid JSON in %1").arg(filePath));
        return false;
    }
    fromJson(doc.object());
    Logger::info(QStringLiteral("[Macro] Loaded %1 macros from %2")
                     .arg(m_macros.size()).arg(filePath));
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Available actions list
// ═══════════════════════════════════════════════════════════════════════════════

QStringList MacroEngine::availableActions() const
{
    QStringList actions;
    actions << QStringLiteral("cut")
            << QStringLiteral("auto_transition")
            << QStringLiteral("select_pgm:<sceneId>")
            << QStringLiteral("select_pvw:<sceneId>")
            << QStringLiteral("transition_type:<0-15>")
            << QStringLiteral("transition_duration:<ms>")
            << QStringLiteral("recording_stop")
            << QStringLiteral("recording_pause")
            << QStringLiteral("recording_resume")
            << QStringLiteral("stream_stop")
            << QStringLiteral("master_volume:<0-100>")
            << QStringLiteral("master_mute:<0|1>")
            << QStringLiteral("channel_volume:<id>:<0-100>")
            << QStringLiteral("channel_mute:<id>:<0|1>")
            << QStringLiteral("afv:<0|1>")
            << QStringLiteral("output_open:<slot>:<outputId>")
            << QStringLiteral("output_close:<slot>")
            << QStringLiteral("multiview_enable:<0|1>")
            << QStringLiteral("wait:<ms>")
            << QStringLiteral("run_macro:<macroId>");
    return actions;
}

} // namespace core
