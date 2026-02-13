#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  MediaPoolWidget — Sidebar page for browsing and managing media assets.
//
//  Layout:
//  ┌──────────────────────────────────────────────────┐
//  │  🔍 [Search field________________________]       │
//  │  [Tutti] [Video] [Immagini] [Audio] [+ Importa]  │
//  ├──────────────────────────────────────────────────┤
//  │  ┌────┐ ┌────┐ ┌────┐ ┌────┐ ┌────┐ ┌────┐     │
//  │  │ 🎬 │ │ 🖼  │ │ 🎬 │ │ 🔊 │ │ 🎬 │ │ 🖼  │     │
//  │  │name│ │name│ │name│ │name│ │name│ │name│     │
//  │  └────┘ └────┘ └────┘ └────┘ └────┘ └────┘     │
//  │  ... (scrollable grid)                           │
//  ├──────────────────────────────────────────────────┤
//  │  Items: 42  │  Selected: video.mp4  │  1920×1080 │
//  └──────────────────────────────────────────────────┘
//
//  Features:
//    • Grid view with type-colored icons
//    • Inline search / filter by type
//    • Drag items to InputStrip or Scene (mime: application/x-media-pool-item)
//    • Right-click context menu: Add to PVW/PGM, Use as Stinger, Remove
//    • Double-click → adds to InputManager as InputSource
//    • Status bar with item count, selection info, resolution
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QPointer>

class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QLabel;
class QPushButton;
class QButtonGroup;

namespace core {
class MediaPool;
struct MediaItem;
}

namespace compositing {
class MixBus;
}

namespace video {
class InputManager;
}

namespace ui {

class MediaPoolWidget : public QWidget {
    Q_OBJECT

public:
    explicit MediaPoolWidget(QWidget* parent = nullptr);
    ~MediaPoolWidget() override = default;

    void setMediaPool(core::MediaPool* pool);
    void setMixBus(compositing::MixBus* mixBus);
    void setInputManager(video::InputManager* mgr);

signals:
    /// Emitted when user requests adding a media item as a source.
    void addToPreviewRequested(const QString& filePath);
    void addToProgramRequested(const QString& filePath);
    void useAsStingerRequested(const QString& filePath);

public slots:
    void refreshList();

private slots:
    void onImportClicked();
    void onFilterChanged(int filterId);
    void onSearchTextChanged(const QString& text);
    void onItemDoubleClicked(QListWidgetItem* item);
    void onItemContextMenu(const QPoint& pos);
    void onSelectionChanged();

private:
    QWidget* createToolbar();
    QWidget* createStatusBar();
    void populateList(const QList<core::MediaItem*>& items);
    QString formatDuration(double seconds) const;
    QString formatFileSize(int64_t bytes) const;

    core::MediaPool*      m_pool         = nullptr;
    compositing::MixBus*  m_mixBus       = nullptr;
    video::InputManager*  m_inputManager = nullptr;

    QPointer<QLineEdit>    m_searchField;
    QPointer<QListWidget>  m_listWidget;
    QPointer<QLabel>       m_statusLabel;
    QPointer<QButtonGroup> m_filterGroup;

    int m_activeFilter = -1;  ///< -1 = All, 0 = Video, 1 = Image, 2 = Audio
};

} // namespace ui
