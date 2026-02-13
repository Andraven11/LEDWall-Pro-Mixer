#include "ui/scene_manager_widget.h"
#include "ui/theme.h"
#include "compositing/mix_bus.h"
#include "compositing/scene.h"
#include "core/logger.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QInputDialog>
#include <QMessageBox>
#include <QFont>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

SceneManagerWidget::SceneManagerWidget(QWidget* parent)
    : QWidget(parent) {
    buildUI();
}

void SceneManagerWidget::buildUI() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->setSpacing(4);

    // ── Header ───────────────────────────────────────────────────
    auto* header = new QLabel(QStringLiteral("SCENE"), this);
    header->setAlignment(Qt::AlignCenter);
    header->setStyleSheet(
        QStringLiteral("font-size: 10px; font-weight: bold; color: %1; "
                        "padding: 2px;")
            .arg(Theme::TextSecondary));
    root->addWidget(header);

    // ── Scene list ───────────────────────────────────────────────
    m_sceneList = new QListWidget(this);
    m_sceneList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_sceneList->setMinimumHeight(80);
    m_sceneList->setStyleSheet(
        QStringLiteral(
            "QListWidget { background-color: %1; border: 1px solid %2; border-radius: 4px; }"
            "QListWidget::item { padding: 6px 8px; color: %3; border-bottom: 1px solid %2; }"
            "QListWidget::item:selected { background-color: %4; }"
            "QListWidget::item:hover { background-color: %5; }")
            .arg(Theme::BgDark, Theme::BorderDark, Theme::TextPrimary,
                 Theme::BgSelected, Theme::BgHover));
    root->addWidget(m_sceneList, 1);

    connect(m_sceneList, &QListWidget::itemClicked,
            this, &SceneManagerWidget::onItemClicked);
    connect(m_sceneList, &QListWidget::itemDoubleClicked,
            this, &SceneManagerWidget::onItemDoubleClicked);

    // ── Button row ───────────────────────────────────────────────
    auto* btnRow = new QHBoxLayout();
    btnRow->setSpacing(4);

    auto makeBtn = [this](const QString& text, const QString& tip) -> QPushButton* {
        auto* btn = new QPushButton(text, this);
        btn->setToolTip(tip);
        btn->setFixedHeight(26);
        btn->setStyleSheet(
            QStringLiteral(
                "QPushButton { background-color: %1; color: %2; border: 1px solid %3; "
                "border-radius: 3px; font-size: 11px; padding: 2px 6px; }"
                "QPushButton:hover { background-color: %4; }")
                .arg(Theme::BgCard, Theme::TextPrimary, Theme::BorderMedium, Theme::BgHover));
        return btn;
    };

    m_addBtn    = makeBtn(QStringLiteral("+"),   tr("Add Scene"));
    m_removeBtn = makeBtn(QStringLiteral("−"),   tr("Remove Scene"));
    m_dupBtn    = makeBtn(QStringLiteral("⧉"),   tr("Duplicate Scene"));
    m_renameBtn = makeBtn(QStringLiteral("✎"),   tr("Rename Scene"));

    btnRow->addWidget(m_addBtn);
    btnRow->addWidget(m_removeBtn);
    btnRow->addWidget(m_dupBtn);
    btnRow->addWidget(m_renameBtn);
    root->addLayout(btnRow);

    connect(m_addBtn,    &QPushButton::clicked, this, &SceneManagerWidget::onAddScene);
    connect(m_removeBtn, &QPushButton::clicked, this, &SceneManagerWidget::onRemoveScene);
    connect(m_dupBtn,    &QPushButton::clicked, this, &SceneManagerWidget::onDuplicateScene);
    connect(m_renameBtn, &QPushButton::clicked, this, &SceneManagerWidget::onRenameScene);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  MixBus wiring
// ═══════════════════════════════════════════════════════════════════════════════

void SceneManagerWidget::setMixBus(compositing::MixBus* mixBus) {
    // Disconnect old MixBus to prevent duplicate signal connections
    if (m_mixBus) {
        disconnect(m_mixBus, nullptr, this, nullptr);
    }

    m_mixBus = mixBus;
    if (!mixBus) return;

    connect(mixBus, &compositing::MixBus::scenesChanged,
            this, &SceneManagerWidget::refreshSceneList);
    connect(mixBus, &compositing::MixBus::programChanged,
            this, [this](const QString&) { updateItemDecorations(); });
    connect(mixBus, &compositing::MixBus::previewChanged,
            this, [this](const QString&) { updateItemDecorations(); });
    connect(mixBus, &compositing::MixBus::programPreviewSwapped,
            this, [this]() { updateItemDecorations(); });

    refreshSceneList();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Scene list population
// ═══════════════════════════════════════════════════════════════════════════════

void SceneManagerWidget::refreshSceneList() {
    if (!m_sceneList || !m_mixBus) return;

    const QString prevSelected = currentSceneId();
    m_sceneList->blockSignals(true);
    m_sceneList->clear();

    const auto scenes = m_mixBus->scenes();
    int restoreRow = -1;
    for (int i = 0; i < static_cast<int>(scenes.size()); ++i) {
        auto* scene = scenes[static_cast<size_t>(i)];
        auto* item = new QListWidgetItem(scene->name());
        item->setData(Qt::UserRole, scene->id());
        m_sceneList->addItem(item);

        if (scene->id() == prevSelected) {
            restoreRow = i;
        }
    }

    m_sceneList->blockSignals(false);

    if (restoreRow >= 0) {
        m_sceneList->setCurrentRow(restoreRow);
    }

    updateItemDecorations();
}

void SceneManagerWidget::updateItemDecorations() {
    if (!m_sceneList || !m_mixBus) return;

    const QString pgmId = m_mixBus->programSceneId();
    const QString pvwId = m_mixBus->previewSceneId();

    for (int i = 0; i < m_sceneList->count(); ++i) {
        auto* item = m_sceneList->item(i);
        const QString id = item->data(Qt::UserRole).toString();

        QString prefix;
        QColor textColor(Theme::TextPrimary);

        if (id == pgmId) {
            prefix = QStringLiteral("🔴 ");
            textColor = QColor(Theme::AccentRed);
        } else if (id == pvwId) {
            prefix = QStringLiteral("🟢 ");
            textColor = QColor(Theme::AccentGreen);
        }

        // Retrieve the original scene name from MixBus
        auto* scene = m_mixBus->scene(id);
        const QString name = scene ? scene->name() : id;
        item->setText(prefix + name);
        item->setForeground(textColor);
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  User interactions
// ═══════════════════════════════════════════════════════════════════════════════

QString SceneManagerWidget::currentSceneId() const {
    auto* item = m_sceneList ? m_sceneList->currentItem() : nullptr;
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void SceneManagerWidget::onItemClicked(QListWidgetItem* item) {
    if (!m_mixBus || !item) return;
    const QString id = item->data(Qt::UserRole).toString();
    m_mixBus->setPreviewScene(id);
    emit sceneSelected(id);
    core::Logger::info(QStringLiteral("Scene '%1' assigned to Preview").arg(id));
}

void SceneManagerWidget::onItemDoubleClicked(QListWidgetItem* item) {
    if (!m_mixBus || !item) return;
    const QString id = item->data(Qt::UserRole).toString();
    m_mixBus->setProgramScene(id);
    core::Logger::info(QStringLiteral("Scene '%1' assigned to Program").arg(id));
}

void SceneManagerWidget::onAddScene() {
    if (!m_mixBus) return;

    bool ok = false;
    QString name = QInputDialog::getText(this, tr("New Scene"),
                                          tr("Scene name:"), QLineEdit::Normal,
                                          QStringLiteral("Scene %1").arg(m_mixBus->sceneCount() + 1),
                                          &ok);
    if (!ok || name.trimmed().isEmpty()) return;

    auto* scene = m_mixBus->createScene(name.trimmed());
    if (scene) {
        core::Logger::info(QStringLiteral("Created scene '%1'").arg(scene->name()));
    }
}

void SceneManagerWidget::onRemoveScene() {
    if (!m_mixBus) return;

    const QString id = currentSceneId();
    if (id.isEmpty()) return;

    if (m_mixBus->sceneCount() <= 1) {
        QMessageBox::warning(this, tr("Error"),
                             tr("You cannot remove the last scene."));
        return;
    }

    auto* scene = m_mixBus->scene(id);
    const QString name = scene ? scene->name() : id;

    auto answer = QMessageBox::question(
        this, tr("Remove Scene"),
        tr("Remove scene '%1'?").arg(name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);

    if (answer == QMessageBox::Yes) {
        m_mixBus->removeScene(id);
        core::Logger::info(QStringLiteral("Removed scene '%1'").arg(name));
    }
}

void SceneManagerWidget::onDuplicateScene() {
    if (!m_mixBus) return;

    const QString id = currentSceneId();
    if (id.isEmpty()) return;

    auto* original = m_mixBus->scene(id);
    if (!original) return;

    // Create a new empty scene with a copy-suffix name.
    // Full layer duplication requires source lookup which the widget
    // doesn't own — the scene is created empty for the user to populate.
    const QString newName = original->name() + QStringLiteral(" (copy)");
    auto* newScene = m_mixBus->createScene(newName);

    if (newScene) {
        core::Logger::info(QStringLiteral("Duplicated scene '%1' → '%2'")
                               .arg(original->name(), newName));
    }
}

void SceneManagerWidget::onRenameScene() {
    if (!m_mixBus) return;

    const QString id = currentSceneId();
    if (id.isEmpty()) return;

    auto* scene = m_mixBus->scene(id);
    if (!scene) return;

    bool ok = false;
    QString newName = QInputDialog::getText(this, tr("Rename Scene"),
                                             tr("New name:"), QLineEdit::Normal,
                                             scene->name(), &ok);
    if (!ok || newName.trimmed().isEmpty()) return;

    scene->setName(newName.trimmed());
    refreshSceneList();
    core::Logger::info(QStringLiteral("Renamed scene to '%1'").arg(newName.trimmed()));
}

} // namespace ui
