#include "core/undo_manager.h"
#include "compositing/scene.h"
#include "compositing/mix_bus.h"
#include "core/logger.h"

namespace core {

// ═══════════════════════════════════════════════════════════════════════════════
//  ID-based resolution helpers
// ═══════════════════════════════════════════════════════════════════════════════

compositing::Scene* resolveScene(compositing::MixBus* mixBus,
                                 const QString& sceneId) {
    if (!mixBus || sceneId.isEmpty()) return nullptr;
    return mixBus->scene(sceneId);
}

compositing::Layer* resolveLayer(compositing::MixBus* mixBus,
                                 const QString& sceneId,
                                 const QString& layerId) {
    auto* scene = resolveScene(mixBus, sceneId);
    if (!scene || layerId.isEmpty()) return nullptr;
    return scene->layerById(layerId);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  UndoManager
// ═══════════════════════════════════════════════════════════════════════════════

UndoManager::UndoManager(QObject* parent)
    : QObject(parent) {
    m_stack.setUndoLimit(200);

    connect(&m_stack, &QUndoStack::canUndoChanged, this, &UndoManager::canUndoChanged);
    connect(&m_stack, &QUndoStack::canRedoChanged, this, &UndoManager::canRedoChanged);
    connect(&m_stack, &QUndoStack::undoTextChanged, this, &UndoManager::undoTextChanged);
    connect(&m_stack, &QUndoStack::redoTextChanged, this, &UndoManager::redoTextChanged);
}

void UndoManager::setUndoLimit(int limit) {
    m_stack.setUndoLimit(limit);
}

void UndoManager::push(QUndoCommand* cmd) {
    if (!cmd) return;
    m_stack.push(cmd);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LayerTransformCommand
// ═══════════════════════════════════════════════════════════════════════════════

LayerTransformCommand::LayerTransformCommand(
    compositing::MixBus* mixBus,
    const QString& sceneId,
    const QString& layerId,
    const QString& layerName,
    const compositing::LayerTransform& oldTransform,
    const compositing::LayerTransform& newTransform,
    QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_mixBus(mixBus)
    , m_sceneId(sceneId)
    , m_layerId(layerId)
    , m_oldTransform(oldTransform)
    , m_newTransform(newTransform) {
    setText(QStringLiteral("Transform '%1'").arg(layerName));
}

void LayerTransformCommand::undo() {
    if (auto* layer = resolveLayer(m_mixBus, m_sceneId, m_layerId))
        layer->setTransform(m_oldTransform);
}

void LayerTransformCommand::redo() {
    if (auto* layer = resolveLayer(m_mixBus, m_sceneId, m_layerId))
        layer->setTransform(m_newTransform);
}

bool LayerTransformCommand::mergeWith(const QUndoCommand* other) {
    if (other->id() != id()) return false;
    auto* o = static_cast<const LayerTransformCommand*>(other);
    if (o->m_layerId != m_layerId || o->m_sceneId != m_sceneId) return false;
    m_newTransform = o->m_newTransform;
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LayerOpacityCommand
// ═══════════════════════════════════════════════════════════════════════════════

LayerOpacityCommand::LayerOpacityCommand(
    compositing::MixBus* mixBus,
    const QString& sceneId,
    const QString& layerId,
    const QString& layerName,
    float oldOpacity, float newOpacity,
    QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_mixBus(mixBus)
    , m_sceneId(sceneId)
    , m_layerId(layerId)
    , m_oldOpacity(oldOpacity)
    , m_newOpacity(newOpacity) {
    setText(QStringLiteral("Opacity '%1'").arg(layerName));
}

void LayerOpacityCommand::undo() {
    if (auto* layer = resolveLayer(m_mixBus, m_sceneId, m_layerId))
        layer->setOpacity(m_oldOpacity);
}

void LayerOpacityCommand::redo() {
    if (auto* layer = resolveLayer(m_mixBus, m_sceneId, m_layerId))
        layer->setOpacity(m_newOpacity);
}

bool LayerOpacityCommand::mergeWith(const QUndoCommand* other) {
    if (other->id() != id()) return false;
    auto* o = static_cast<const LayerOpacityCommand*>(other);
    if (o->m_layerId != m_layerId || o->m_sceneId != m_sceneId) return false;
    m_newOpacity = o->m_newOpacity;
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LayerBlendModeCommand
// ═══════════════════════════════════════════════════════════════════════════════

LayerBlendModeCommand::LayerBlendModeCommand(
    compositing::MixBus* mixBus,
    const QString& sceneId,
    const QString& layerId,
    const QString& layerName,
    compositing::BlendMode oldMode,
    compositing::BlendMode newMode,
    QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_mixBus(mixBus)
    , m_sceneId(sceneId)
    , m_layerId(layerId)
    , m_oldMode(oldMode)
    , m_newMode(newMode) {
    setText(QStringLiteral("Blend Mode '%1'").arg(layerName));
}

void LayerBlendModeCommand::undo() {
    if (auto* layer = resolveLayer(m_mixBus, m_sceneId, m_layerId))
        layer->setBlendMode(m_oldMode);
}

void LayerBlendModeCommand::redo() {
    if (auto* layer = resolveLayer(m_mixBus, m_sceneId, m_layerId))
        layer->setBlendMode(m_newMode);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LayerVisibilityCommand
// ═══════════════════════════════════════════════════════════════════════════════

LayerVisibilityCommand::LayerVisibilityCommand(
    compositing::MixBus* mixBus,
    const QString& sceneId,
    const QString& layerId,
    const QString& layerName,
    bool oldVisible, bool newVisible,
    QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_mixBus(mixBus)
    , m_sceneId(sceneId)
    , m_layerId(layerId)
    , m_oldVisible(oldVisible)
    , m_newVisible(newVisible) {
    setText(QStringLiteral("%1 '%2'")
                .arg(newVisible ? QStringLiteral("Show") : QStringLiteral("Hide"),
                     layerName));
}

void LayerVisibilityCommand::undo() {
    if (auto* layer = resolveLayer(m_mixBus, m_sceneId, m_layerId))
        layer->setVisible(m_oldVisible);
}

void LayerVisibilityCommand::redo() {
    if (auto* layer = resolveLayer(m_mixBus, m_sceneId, m_layerId))
        layer->setVisible(m_newVisible);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LayerNameCommand
// ═══════════════════════════════════════════════════════════════════════════════

LayerNameCommand::LayerNameCommand(
    compositing::MixBus* mixBus,
    const QString& sceneId,
    const QString& layerId,
    const QString& oldName, const QString& newName,
    QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_mixBus(mixBus)
    , m_sceneId(sceneId)
    , m_layerId(layerId)
    , m_oldName(oldName)
    , m_newName(newName) {
    setText(QStringLiteral("Rename '%1' → '%2'").arg(oldName, newName));
}

void LayerNameCommand::undo() {
    if (auto* layer = resolveLayer(m_mixBus, m_sceneId, m_layerId))
        layer->setName(m_oldName);
}

void LayerNameCommand::redo() {
    if (auto* layer = resolveLayer(m_mixBus, m_sceneId, m_layerId))
        layer->setName(m_newName);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LayerAddCommand
// ═══════════════════════════════════════════════════════════════════════════════

LayerAddCommand::LayerAddCommand(
    compositing::MixBus* mixBus,
    const QString& sceneId,
    const QString& sourceId,
    video::InputSource* source,
    QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_mixBus(mixBus)
    , m_sceneId(sceneId)
    , m_sourceId(sourceId)
    , m_source(source) {
    setText(QStringLiteral("Add Layer"));
}

void LayerAddCommand::undo() {
    if (auto* scene = resolveScene(m_mixBus, m_sceneId)) {
        if (!m_layerId.isEmpty())
            scene->removeLayer(m_layerId);
    }
}

void LayerAddCommand::redo() {
    if (!m_source) return;
    if (auto* scene = resolveScene(m_mixBus, m_sceneId)) {
        auto* layer = scene->addLayer(m_sourceId, m_source);
        if (layer) m_layerId = layer->id();
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LayerRemoveCommand
// ═══════════════════════════════════════════════════════════════════════════════

LayerRemoveCommand::LayerRemoveCommand(
    compositing::MixBus* mixBus,
    const QString& sceneId,
    const QString& layerId,
    const QString& sourceId,
    video::InputSource* source,
    int index,
    const compositing::LayerTransform& transform,
    float opacity,
    compositing::BlendMode blendMode,
    bool visible, bool locked,
    const QString& name,
    QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_mixBus(mixBus)
    , m_sceneId(sceneId)
    , m_layerId(layerId)
    , m_sourceId(sourceId)
    , m_source(source)
    , m_index(index)
    , m_transform(transform)
    , m_opacity(opacity)
    , m_blendMode(blendMode)
    , m_visible(visible)
    , m_locked(locked)
    , m_name(name) {
    setText(QStringLiteral("Delete '%1'").arg(m_name));
}

void LayerRemoveCommand::undo() {
    if (!m_source) return;
    if (auto* scene = resolveScene(m_mixBus, m_sceneId)) {
        auto* layer = scene->insertLayer(m_index, m_sourceId, m_source);
        if (layer) {
            layer->setName(m_name);
            layer->setTransform(m_transform);
            layer->setOpacity(m_opacity);
            layer->setBlendMode(m_blendMode);
            layer->setVisible(m_visible);
            layer->setLocked(m_locked);
            m_layerId = layer->id();
        }
    }
}

void LayerRemoveCommand::redo() {
    if (auto* scene = resolveScene(m_mixBus, m_sceneId)) {
        if (!m_layerId.isEmpty())
            scene->removeLayer(m_layerId);
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LayerMoveCommand
// ═══════════════════════════════════════════════════════════════════════════════

LayerMoveCommand::LayerMoveCommand(
    compositing::MixBus* mixBus,
    const QString& sceneId,
    const QString& layerId,
    int oldIndex, int newIndex,
    QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_mixBus(mixBus)
    , m_sceneId(sceneId)
    , m_layerId(layerId)
    , m_oldIndex(oldIndex)
    , m_newIndex(newIndex) {
    setText(QStringLiteral("Move Layer"));
}

void LayerMoveCommand::undo() {
    if (auto* scene = resolveScene(m_mixBus, m_sceneId))
        scene->moveLayer(m_layerId, m_oldIndex);
}

void LayerMoveCommand::redo() {
    if (auto* scene = resolveScene(m_mixBus, m_sceneId))
        scene->moveLayer(m_layerId, m_newIndex);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  SceneRenameCommand
// ═══════════════════════════════════════════════════════════════════════════════

SceneRenameCommand::SceneRenameCommand(
    compositing::MixBus* mixBus,
    const QString& sceneId,
    const QString& oldName, const QString& newName,
    QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_mixBus(mixBus)
    , m_sceneId(sceneId)
    , m_oldName(oldName)
    , m_newName(newName) {
    setText(QStringLiteral("Rename Scene '%1' → '%2'").arg(oldName, newName));
}

void SceneRenameCommand::undo() {
    if (auto* scene = resolveScene(m_mixBus, m_sceneId))
        scene->setName(m_oldName);
}

void SceneRenameCommand::redo() {
    if (auto* scene = resolveScene(m_mixBus, m_sceneId))
        scene->setName(m_newName);
}

} // namespace core
