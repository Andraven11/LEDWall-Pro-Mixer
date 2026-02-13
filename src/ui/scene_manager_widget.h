#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  SceneManagerWidget — Scene list panel for PVW/PGM assignment.
//
//  Displays all scenes managed by MixBus with:
//    • Color indicators (green = Preview, red = Program)
//    • Click-to-select → assign to Preview
//    • Double-click → assign to Program
//    • Add / Remove / Duplicate / Rename scene buttons
//    • Drag reorder (future)
//
//  Lives below the input strip on the Mixer page.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>
#include <QPointer>
#include <QString>

namespace compositing {
class MixBus;
class Scene;
}

namespace ui {

class SceneManagerWidget : public QWidget {
    Q_OBJECT

public:
    explicit SceneManagerWidget(QWidget* parent = nullptr);
    ~SceneManagerWidget() override = default;

    /// Wire up the MixBus for scene management.
    void setMixBus(compositing::MixBus* mixBus);

signals:
    /// Emitted when user selects a scene (for preview management).
    void sceneSelected(const QString& sceneId);

private slots:
    void onAddScene();
    void onRemoveScene();
    void onDuplicateScene();
    void onRenameScene();
    void onItemClicked(QListWidgetItem* item);
    void onItemDoubleClicked(QListWidgetItem* item);
    void refreshSceneList();

private:
    void buildUI();
    void updateItemDecorations();
    QString currentSceneId() const;

    compositing::MixBus* m_mixBus = nullptr;
    QListWidget*  m_sceneList  = nullptr;
    QPushButton*  m_addBtn     = nullptr;
    QPushButton*  m_removeBtn  = nullptr;
    QPushButton*  m_dupBtn     = nullptr;
    QPushButton*  m_renameBtn  = nullptr;
};

} // namespace ui
