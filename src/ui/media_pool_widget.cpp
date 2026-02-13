#include "ui/media_pool_widget.h"
#include "ui/theme.h"
#include "core/media_pool.h"
#include "core/logger.h"
#include "compositing/mix_bus.h"
#include "video/input_manager.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QLabel>
#include <QPushButton>
#include <QButtonGroup>
#include <QFileDialog>
#include <QMenu>
#include <QAction>
#include <QDrag>
#include <QMimeData>
#include <QMouseEvent>
#include <QFileInfo>
#include <QApplication>
#include <QPainter>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

MediaPoolWidget::MediaPoolWidget(QWidget* parent)
    : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    // Title
    auto* title = new QLabel(tr("MEDIA POOL"), this);
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(QStringLiteral(
        "font-size: 12px; font-weight: bold; color: %1; padding: 4px;")
        .arg(Theme::TextPrimary));
    layout->addWidget(title);

    // Toolbar (search + filter buttons + import)
    layout->addWidget(createToolbar());

    // Media list (grid-style via QListWidget in IconMode)
    m_listWidget = new QListWidget(this);
    m_listWidget->setViewMode(QListView::IconMode);
    m_listWidget->setIconSize(QSize(80, 60));
    m_listWidget->setGridSize(QSize(100, 90));
    m_listWidget->setResizeMode(QListView::Adjust);
    m_listWidget->setWrapping(true);
    m_listWidget->setSpacing(4);
    m_listWidget->setSelectionMode(QAbstractItemView::SingleSelection);
    m_listWidget->setDragEnabled(true);
    m_listWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    m_listWidget->setStyleSheet(QStringLiteral(
        "QListWidget {"
        "  background-color: %1;"
        "  border: 1px solid %2;"
        "  border-radius: 4px;"
        "}"
        "QListWidget::item {"
        "  color: %3;"
        "  padding: 4px;"
        "  border-radius: 4px;"
        "}"
        "QListWidget::item:selected {"
        "  background-color: %4;"
        "  border: 1px solid %5;"
        "}"
        "QListWidget::item:hover {"
        "  background-color: %6;"
        "}")
        .arg(Theme::BgDarkest, Theme::BorderDark, Theme::TextPrimary,
             Theme::BgSelected, Theme::AccentBlue, Theme::BgHover));

    connect(m_listWidget, &QListWidget::itemDoubleClicked,
            this, &MediaPoolWidget::onItemDoubleClicked);
    connect(m_listWidget, &QWidget::customContextMenuRequested,
            this, &MediaPoolWidget::onItemContextMenu);
    connect(m_listWidget, &QListWidget::itemSelectionChanged,
            this, &MediaPoolWidget::onSelectionChanged);

    layout->addWidget(m_listWidget, 1);

    // Status bar
    layout->addWidget(createStatusBar());
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Toolbar
// ═══════════════════════════════════════════════════════════════════════════════

QWidget* MediaPoolWidget::createToolbar() {
    auto* toolbar = new QWidget(this);
    auto* tLayout = new QVBoxLayout(toolbar);
    tLayout->setContentsMargins(0, 0, 0, 0);
    tLayout->setSpacing(4);

    // Search field
    m_searchField = new QLineEdit(toolbar);
    m_searchField->setPlaceholderText(tr("🔍 Search media..."));
    m_searchField->setClearButtonEnabled(true);
    m_searchField->setToolTip(tr("Search media by name"));
    m_searchField->setStyleSheet(QStringLiteral(
        "QLineEdit {"
        "  background-color: %1; color: %2; border: 1px solid %3;"
        "  border-radius: 4px; padding: 4px 8px; font-size: 11px;"
        "}"
        "QLineEdit:focus { border-color: %4; }")
        .arg(Theme::BgDark, Theme::TextPrimary, Theme::BorderMedium, Theme::AccentBlue));
    connect(m_searchField, &QLineEdit::textChanged,
            this, &MediaPoolWidget::onSearchTextChanged);
    tLayout->addWidget(m_searchField);

    // Filter buttons row
    auto* filterRow = new QHBoxLayout();
    filterRow->setSpacing(3);

    auto makeFilterBtn = [&](const QString& text) -> QPushButton* {
        auto* btn = new QPushButton(text, toolbar);
        btn->setCheckable(true);
        btn->setFixedHeight(26);
        btn->setStyleSheet(QStringLiteral(
            "QPushButton {"
            "  background-color: %1; color: %2; border: 1px solid %3;"
            "  border-radius: 3px; padding: 2px 8px; font-size: 10px;"
            "}"
            "QPushButton:checked {"
            "  background-color: %4; color: white; border-color: %4;"
            "}"
            "QPushButton:hover { background-color: %5; }")
            .arg(Theme::BgPanel, Theme::TextSecondary, Theme::BorderDark,
                 Theme::AccentBlue, Theme::BgHover));
        return btn;
    };

    auto* btnAll   = makeFilterBtn(tr("All"));
    auto* btnVideo = makeFilterBtn(tr("Video"));
    auto* btnImage = makeFilterBtn(tr("Images"));
    auto* btnAudio = makeFilterBtn(tr("Audio"));

    btnAll->setToolTip(tr("Show all media types"));
    btnVideo->setToolTip(tr("Show video files only"));
    btnImage->setToolTip(tr("Show image files only"));
    btnAudio->setToolTip(tr("Show audio files only"));

    btnAll->setChecked(true);

    m_filterGroup = new QButtonGroup(toolbar);
    m_filterGroup->setExclusive(true);
    m_filterGroup->addButton(btnAll,   -1);
    m_filterGroup->addButton(btnVideo,  0);
    m_filterGroup->addButton(btnImage,  1);
    m_filterGroup->addButton(btnAudio,  2);
    connect(m_filterGroup, &QButtonGroup::idClicked,
            this, &MediaPoolWidget::onFilterChanged);

    filterRow->addWidget(btnAll);
    filterRow->addWidget(btnVideo);
    filterRow->addWidget(btnImage);
    filterRow->addWidget(btnAudio);

    // Import button
    auto* importBtn = new QPushButton(tr("+ Import"), toolbar);
    importBtn->setFixedHeight(26);
    importBtn->setToolTip(tr("Import media files into the pool"));
    importBtn->setStyleSheet(QStringLiteral(
        "QPushButton {"
        "  background-color: %1; color: white; border: none;"
        "  border-radius: 3px; padding: 2px 10px; font-size: 10px; font-weight: bold;"
        "}"
        "QPushButton:hover { background-color: #1976D2; }")
        .arg(Theme::AccentBlue));
    connect(importBtn, &QPushButton::clicked, this, &MediaPoolWidget::onImportClicked);
    filterRow->addWidget(importBtn);

    filterRow->addStretch();
    tLayout->addLayout(filterRow);

    return toolbar;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Status bar
// ═══════════════════════════════════════════════════════════════════════════════

QWidget* MediaPoolWidget::createStatusBar() {
    auto* bar = new QWidget(this);
    auto* barLayout = new QHBoxLayout(bar);
    barLayout->setContentsMargins(4, 2, 4, 2);
    barLayout->setSpacing(8);

    m_statusLabel = new QLabel(tr("Items: 0"), bar);
    m_statusLabel->setStyleSheet(QStringLiteral(
        "font-size: 10px; color: %1;").arg(Theme::TextMuted));
    barLayout->addWidget(m_statusLabel);
    barLayout->addStretch();

    return bar;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Setters
// ═══════════════════════════════════════════════════════════════════════════════

void MediaPoolWidget::setMediaPool(core::MediaPool* pool) {
    if (m_pool) {
        disconnect(m_pool, nullptr, this, nullptr);
    }
    m_pool = pool;
    if (pool) {
        connect(pool, &core::MediaPool::mediaAdded, this, &MediaPoolWidget::refreshList);
        connect(pool, &core::MediaPool::mediaRemoved, this, &MediaPoolWidget::refreshList);
    }
    refreshList();
}

void MediaPoolWidget::setMixBus(compositing::MixBus* mixBus) {
    m_mixBus = mixBus;
}

void MediaPoolWidget::setInputManager(video::InputManager* mgr) {
    m_inputManager = mgr;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  List population
// ═══════════════════════════════════════════════════════════════════════════════

void MediaPoolWidget::refreshList() {
    if (!m_pool) {
        m_listWidget->clear();
        return;
    }

    // Filter + search
    const QString searchText = m_searchField ? m_searchField->text() : QString();
    core::MediaItem::Type typeFilter = core::MediaItem::Type::Unknown;
    if (m_activeFilter == 0) typeFilter = core::MediaItem::Type::Video;
    else if (m_activeFilter == 1) typeFilter = core::MediaItem::Type::Image;
    else if (m_activeFilter == 2) typeFilter = core::MediaItem::Type::Audio;

    QList<core::MediaItem*> filtered;
    if (searchText.isEmpty()) {
        filtered = m_pool->items(typeFilter);
    } else {
        auto searched = m_pool->search(searchText);
        for (auto* item : searched) {
            if (typeFilter == core::MediaItem::Type::Unknown || item->type == typeFilter) {
                filtered.append(item);
            }
        }
    }

    populateList(filtered);
}

void MediaPoolWidget::populateList(const QList<core::MediaItem*>& items) {
    m_listWidget->clear();

    for (auto* mi : items) {
        // Type-based icon
        QString icon;
        QColor iconColor;
        switch (mi->type) {
        case core::MediaItem::Type::Video:
            icon = QStringLiteral("🎬");
            iconColor = QColor(Theme::AccentBlue);
            break;
        case core::MediaItem::Type::Image:
            icon = QStringLiteral("🖼");
            iconColor = QColor(Theme::AccentGreen);
            break;
        case core::MediaItem::Type::Audio:
            icon = QStringLiteral("🔊");
            iconColor = QColor(Theme::AccentYellow);
            break;
        default:
            icon = QStringLiteral("📄");
            iconColor = QColor(Theme::TextMuted);
            break;
        }

        // Build display text
        QString displayName = mi->name;
        if (displayName.length() > 14) {
            displayName = displayName.left(12) + QStringLiteral("…");
        }

        // Build tooltip
        QString tooltip = tr("%1\nType: %2")
                              .arg(mi->name, core::MediaItem::typeName(mi->type));
        if (mi->width > 0 && mi->height > 0) {
            tooltip += tr("\nResolution: %1×%2").arg(mi->width).arg(mi->height);
        }
        if (mi->durationSec > 0.01) {
            tooltip += tr("\nDuration: %1").arg(formatDuration(mi->durationSec));
        }
        if (!mi->codec.isEmpty()) {
            tooltip += tr("\nCodec: %1").arg(mi->codec);
        }
        tooltip += tr("\nSize: %1").arg(formatFileSize(mi->fileSize));
        if (mi->hasAlpha) {
            tooltip += tr("\n⚠ Alpha channel present");
        }

        // Create pixmap icon with colored background
        QPixmap px(80, 60);
        px.fill(QColor(Theme::BgCard));
        {
            QPainter p(&px);
            p.setRenderHint(QPainter::Antialiasing);
            // Background
            p.setBrush(QColor(Theme::BgDark));
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(px.rect().adjusted(1, 1, -1, -1), 4, 4);

            // Type icon (emoji-like text)
            QFont iconFont = font();
            iconFont.setPointSize(20);
            p.setFont(iconFont);
            p.setPen(iconColor);
            p.drawText(QRect(0, 2, 80, 40), Qt::AlignCenter, icon);

            // Resolution badge (for video/image)
            if (mi->width > 0 && mi->height > 0) {
                QFont badgeFont = font();
                badgeFont.setPointSize(6);
                p.setFont(badgeFont);
                p.setPen(QColor(Theme::TextMuted));
                p.drawText(QRect(0, 44, 78, 14), Qt::AlignRight | Qt::AlignVCenter,
                           QStringLiteral("%1×%2").arg(mi->width).arg(mi->height));
            }

            // Alpha badge
            if (mi->hasAlpha) {
                p.setBrush(QColor(Theme::AccentGreen));
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPoint(70, 8), 6, 6);
                QFont alphaFont = font();
                alphaFont.setPointSize(5);
                alphaFont.setBold(true);
                p.setFont(alphaFont);
                p.setPen(Qt::white);
                p.drawText(QRect(64, 2, 12, 12), Qt::AlignCenter, QStringLiteral("α"));
            }
        }

        auto* item = new QListWidgetItem(QIcon(px), displayName, m_listWidget);
        item->setToolTip(tooltip);
        item->setData(Qt::UserRole, mi->id);
        item->setData(Qt::UserRole + 1, mi->filePath);
        item->setData(Qt::UserRole + 2, static_cast<int>(mi->type));
    }

    // Update status
    if (m_statusLabel) {
        m_statusLabel->setText(tr("Items: %1").arg(items.size()));
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Slots
// ═══════════════════════════════════════════════════════════════════════════════

void MediaPoolWidget::onImportClicked() {
    if (!m_pool) return;

    QStringList files = QFileDialog::getOpenFileNames(
        this,
        tr("Import Media"),
        QString(),
        tr("All media (*.mp4 *.mov *.mkv *.avi *.ts *.webm *.flv *.wmv "
           "*.png *.jpg *.jpeg *.bmp *.gif *.tiff *.webp *.tga *.svg *.exr "
           "*.mp3 *.wav *.aac *.flac *.ogg *.opus *.wma *.aiff *.m4a);;"
           "Video (*.mp4 *.mov *.mkv *.avi *.ts *.webm *.flv *.wmv);;"
           "Images (*.png *.jpg *.jpeg *.bmp *.gif *.tiff *.webp *.tga *.svg *.exr);;"
           "Audio (*.mp3 *.wav *.aac *.flac *.ogg *.opus *.wma *.aiff *.m4a);;"
           "All files (*.*)"));

    for (const auto& file : files) {
        m_pool->addMedia(file);
    }
}

void MediaPoolWidget::onFilterChanged(int filterId) {
    m_activeFilter = filterId;
    refreshList();
}

void MediaPoolWidget::onSearchTextChanged(const QString& /*text*/) {
    refreshList();
}

void MediaPoolWidget::onItemDoubleClicked(QListWidgetItem* item) {
    if (!item || !m_inputManager) return;

    const QString id = item->data(Qt::UserRole).toString();
    const QString filePath = item->data(Qt::UserRole + 1).toString();
    const auto type = static_cast<core::MediaItem::Type>(item->data(Qt::UserRole + 2).toInt());

    // Use full name from MediaPool (item->text() is truncated for display)
    QString name;
    if (m_pool) {
        if (auto* mi = m_pool->item(id)) {
            name = mi->name;
        }
    }
    if (name.isEmpty()) {
        name = QFileInfo(filePath).completeBaseName();
    }

    switch (type) {
    case core::MediaItem::Type::Video:
        m_inputManager->addFileSource(filePath, name);
        break;
    case core::MediaItem::Type::Image:
        m_inputManager->addImageSource(filePath, name);
        break;
    case core::MediaItem::Type::Audio:
        m_inputManager->addAudioSource(filePath, name);
        break;
    default:
        m_inputManager->addFileSource(filePath, name);
        break;
    }

    core::Logger::info(QStringLiteral("MediaPool: '%1' added as input source").arg(name));
}

void MediaPoolWidget::onItemContextMenu(const QPoint& pos) {
    auto* item = m_listWidget->itemAt(pos);
    if (!item) return;

    const QString itemId   = item->data(Qt::UserRole).toString();
    const QString filePath = item->data(Qt::UserRole + 1).toString();
    const auto type = static_cast<core::MediaItem::Type>(item->data(Qt::UserRole + 2).toInt());

    QMenu menu(this);

    auto* addPVW = menu.addAction(tr("Add to Preview"));
    connect(addPVW, &QAction::triggered, this, [this, filePath]() {
        emit addToPreviewRequested(filePath);
    });

    auto* addPGM = menu.addAction(tr("Add to Program"));
    connect(addPGM, &QAction::triggered, this, [this, filePath]() {
        emit addToProgramRequested(filePath);
    });

    if (type == core::MediaItem::Type::Video) {
        menu.addSeparator();
        auto* useStinger = menu.addAction(tr("Use as Stinger"));
        connect(useStinger, &QAction::triggered, this, [this, filePath]() {
            emit useAsStingerRequested(filePath);
        });
    }

    menu.addSeparator();

    auto* removeAction = menu.addAction(tr("Remove from pool"));
    connect(removeAction, &QAction::triggered, this, [this, itemId]() {
        if (m_pool) m_pool->removeMedia(itemId);
    });

    menu.exec(m_listWidget->mapToGlobal(pos));
}

void MediaPoolWidget::onSelectionChanged() {
    if (!m_statusLabel || !m_pool) return;

    auto selected = m_listWidget->selectedItems();
    if (selected.isEmpty()) {
        m_statusLabel->setText(tr("Items: %1").arg(m_listWidget->count()));
        return;
    }

    auto* item = selected.first();
    const QString id = item->data(Qt::UserRole).toString();
    auto* mi = m_pool->item(id);
    if (!mi) return;

    QString info = QStringLiteral("%1").arg(mi->name);
    if (mi->width > 0 && mi->height > 0) {
        info += QStringLiteral("  |  %1×%2").arg(mi->width).arg(mi->height);
    }
    if (mi->durationSec > 0.01) {
        info += QStringLiteral("  |  %1").arg(formatDuration(mi->durationSec));
    }
    m_statusLabel->setText(info);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Helpers
// ═══════════════════════════════════════════════════════════════════════════════

QString MediaPoolWidget::formatDuration(double seconds) const {
    int totalSec = static_cast<int>(seconds);
    int h = totalSec / 3600;
    int m = (totalSec % 3600) / 60;
    int s = totalSec % 60;

    if (h > 0)
        return QStringLiteral("%1:%2:%3")
            .arg(h).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QChar('0'));
}

QString MediaPoolWidget::formatFileSize(int64_t bytes) const {
    if (bytes < 1024)
        return tr("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return tr("%1 KB").arg(bytes / 1024);
    if (bytes < 1024LL * 1024 * 1024)
        return tr("%1 MB").arg(bytes / (1024 * 1024));
    return tr("%1.%2 GB")
        .arg(bytes / (1024LL * 1024 * 1024))
        .arg((bytes % (1024LL * 1024 * 1024)) * 10 / (1024LL * 1024 * 1024));
}

} // namespace ui
