#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  UndoManager — Centralised undo/redo stack for all project operations.
//
//  Built on QUndoStack with custom QUndoCommand subclasses for:
//    • Layer property changes (transform, opacity, blend mode, visibility, etc.)
//    • Layer ordering (move, add, remove, duplicate)
//    • Scene management (create, rename, delete)
//    • MixBus assignments (PVW/PGM scene)
//
//  ID-BASED LOOKUP (v2.1.0):
//    All commands store scene/layer IDs (QString UUIDs) instead of raw pointers.
//    At undo/redo time, the command resolves the pointer via MixBus → Scene →
//    Layer. This eliminates use-after-free when a layer is deleted then undone.
//
//  Merging: consecutive same-property edits on the same layer collapse into one
//  command (e.g. dragging a gizmo emits many transform updates → one undo step).
//
//  Integration points:
//    • TransformGizmo::transformCommitted → pushes LayerTransformCommand
//    • Scene::layerAdded/Removed/Moved → pushes the corresponding command
//    • UI property panels → push per-property commands
//
//  Limits: configurable undo limit (default 200).
// ═══════════════════════════════════════════════════════════════════════════════

#include <QUndoStack>
#include <QUndoCommand>
#include <QColor>
#include <QString>

#include "compositing/layer.h"

namespace compositing {
class Scene;
class MixBus;
}

namespace core {

// ─────────────────────────────────────────────────────────────────────────────
//  UndoManager — singleton-style owner of the QUndoStack
// ─────────────────────────────────────────────────────────────────────────────
class UndoManager : public QObject {
    Q_OBJECT

public:
    explicit UndoManager(QObject* parent = nullptr);
    ~UndoManager() override = default;

    /// Set the MixBus reference used by all commands to resolve scene/layer IDs.
    /// Must be called before pushing any commands.
    void setMixBus(compositing::MixBus* mixBus) { m_mixBus = mixBus; }
    [[nodiscard]] compositing::MixBus* mixBus() const noexcept { return m_mixBus; }

    /// The underlying Qt undo stack (for QAction creation).
    [[nodiscard]] QUndoStack* stack() noexcept { return &m_stack; }

    /// Maximum number of undo steps retained.
    void setUndoLimit(int limit);
    [[nodiscard]] int undoLimit() const { return m_stack.undoLimit(); }

    /// Push a command onto the stack.
    void push(QUndoCommand* cmd);

    /// Convenience: undo / redo / clear.
    void undo()  { m_stack.undo(); }
    void redo()  { m_stack.redo(); }
    void clear() { m_stack.clear(); }

    [[nodiscard]] bool canUndo() const { return m_stack.canUndo(); }
    [[nodiscard]] bool canRedo() const { return m_stack.canRedo(); }
    [[nodiscard]] QString undoText() const { return m_stack.undoText(); }
    [[nodiscard]] QString redoText() const { return m_stack.redoText(); }

signals:
    void canUndoChanged(bool canUndo);
    void canRedoChanged(bool canRedo);
    void undoTextChanged(const QString& text);
    void redoTextChanged(const QString& text);

private:
    QUndoStack m_stack;
    compositing::MixBus* m_mixBus = nullptr;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Command IDs for merging
// ─────────────────────────────────────────────────────────────────────────────
enum class UndoCommandId : int {
    LayerTransform  = 1001,
    LayerOpacity    = 1002,
    LayerBlendMode  = 1003,
    LayerName       = 1004,
    LayerTint       = 1005,
    LayerVisibility = 1006,
    LayerLock       = 1007,
    SceneRename     = 1008,
};

// ─────────────────────────────────────────────────────────────────────────────
//  Helper: resolve a Layer from scene/layer IDs via MixBus
// ─────────────────────────────────────────────────────────────────────────────
/// Resolve a layer pointer from MixBus → Scene → Layer at undo/redo time.
/// Returns nullptr if either the scene or layer no longer exists (safe no-op).
compositing::Layer* resolveLayer(compositing::MixBus* mixBus,
                                 const QString& sceneId,
                                 const QString& layerId);

/// Resolve a scene pointer from MixBus at undo/redo time.
compositing::Scene* resolveScene(compositing::MixBus* mixBus,
                                 const QString& sceneId);

// ─────────────────────────────────────────────────────────────────────────────
//  Layer Transform Command
// ─────────────────────────────────────────────────────────────────────────────
/// Captures before/after LayerTransform. Mergeable: consecutive transforms on
/// the same layer collapse into a single undo step.
class LayerTransformCommand : public QUndoCommand {
public:
    LayerTransformCommand(compositing::MixBus* mixBus,
                          const QString& sceneId,
                          const QString& layerId,
                          const QString& layerName,
                          const compositing::LayerTransform& oldTransform,
                          const compositing::LayerTransform& newTransform,
                          QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;
    int  id() const override { return static_cast<int>(UndoCommandId::LayerTransform); }
    bool mergeWith(const QUndoCommand* other) override;

private:
    compositing::MixBus* m_mixBus;
    QString              m_sceneId;
    QString              m_layerId;
    compositing::LayerTransform m_oldTransform;
    compositing::LayerTransform m_newTransform;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Layer Opacity Command
// ─────────────────────────────────────────────────────────────────────────────
class LayerOpacityCommand : public QUndoCommand {
public:
    LayerOpacityCommand(compositing::MixBus* mixBus,
                        const QString& sceneId,
                        const QString& layerId,
                        const QString& layerName,
                        float oldOpacity, float newOpacity,
                        QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;
    int  id() const override { return static_cast<int>(UndoCommandId::LayerOpacity); }
    bool mergeWith(const QUndoCommand* other) override;

private:
    compositing::MixBus* m_mixBus;
    QString              m_sceneId;
    QString              m_layerId;
    float                m_oldOpacity;
    float                m_newOpacity;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Layer Blend Mode Command
// ─────────────────────────────────────────────────────────────────────────────
class LayerBlendModeCommand : public QUndoCommand {
public:
    LayerBlendModeCommand(compositing::MixBus* mixBus,
                          const QString& sceneId,
                          const QString& layerId,
                          const QString& layerName,
                          compositing::BlendMode oldMode,
                          compositing::BlendMode newMode,
                          QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

private:
    compositing::MixBus* m_mixBus;
    QString              m_sceneId;
    QString              m_layerId;
    compositing::BlendMode m_oldMode;
    compositing::BlendMode m_newMode;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Layer Visibility Command
// ─────────────────────────────────────────────────────────────────────────────
class LayerVisibilityCommand : public QUndoCommand {
public:
    LayerVisibilityCommand(compositing::MixBus* mixBus,
                           const QString& sceneId,
                           const QString& layerId,
                           const QString& layerName,
                           bool oldVisible, bool newVisible,
                           QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

private:
    compositing::MixBus* m_mixBus;
    QString              m_sceneId;
    QString              m_layerId;
    bool                 m_oldVisible;
    bool                 m_newVisible;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Layer Name Command
// ─────────────────────────────────────────────────────────────────────────────
class LayerNameCommand : public QUndoCommand {
public:
    LayerNameCommand(compositing::MixBus* mixBus,
                     const QString& sceneId,
                     const QString& layerId,
                     const QString& oldName, const QString& newName,
                     QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

private:
    compositing::MixBus* m_mixBus;
    QString              m_sceneId;
    QString              m_layerId;
    QString              m_oldName;
    QString              m_newName;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Layer Add / Remove Commands
// ─────────────────────────────────────────────────────────────────────────────
class LayerAddCommand : public QUndoCommand {
public:
    /// The scene takes ownership of the new layer on redo; on undo the layer
    /// is removed but kept alive so it can be re-added on subsequent redo.
    LayerAddCommand(compositing::MixBus* mixBus,
                    const QString& sceneId,
                    const QString& sourceId,
                    video::InputSource* source,
                    QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

private:
    compositing::MixBus* m_mixBus;
    QString              m_sceneId;
    QString              m_sourceId;
    video::InputSource*  m_source;
    QString              m_layerId;   ///< Updated after each redo
};

class LayerRemoveCommand : public QUndoCommand {
public:
    /// Stores the z-index and a snapshot of the layer's properties so it can
    /// be restored on undo.
    LayerRemoveCommand(compositing::MixBus* mixBus,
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
                       QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

private:
    compositing::MixBus* m_mixBus;
    QString              m_sceneId;
    QString              m_layerId;
    QString              m_sourceId;
    video::InputSource*  m_source;
    int                  m_index;
    compositing::LayerTransform m_transform;
    float                m_opacity;
    compositing::BlendMode m_blendMode;
    bool                 m_visible;
    bool                 m_locked;
    QString              m_name;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Layer Move Command
// ─────────────────────────────────────────────────────────────────────────────
class LayerMoveCommand : public QUndoCommand {
public:
    LayerMoveCommand(compositing::MixBus* mixBus,
                     const QString& sceneId,
                     const QString& layerId,
                     int oldIndex, int newIndex,
                     QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

private:
    compositing::MixBus* m_mixBus;
    QString              m_sceneId;
    QString              m_layerId;
    int                  m_oldIndex;
    int                  m_newIndex;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Scene Rename Command
// ─────────────────────────────────────────────────────────────────────────────
class SceneRenameCommand : public QUndoCommand {
public:
    SceneRenameCommand(compositing::MixBus* mixBus,
                       const QString& sceneId,
                       const QString& oldName, const QString& newName,
                       QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

private:
    compositing::MixBus* m_mixBus;
    QString              m_sceneId;
    QString              m_oldName;
    QString              m_newName;
};

} // namespace core
