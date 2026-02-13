#include "ui/input_strip_widget.h"
#include "ui/theme.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QPushButton>
#include <QMouseEvent>
#include <QPainter>
#include <QSizePolicy>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  InputCardWidget
// ═══════════════════════════════════════════════════════════════════════════════

InputCardWidget::InputCardWidget(const InputInfo& info, QWidget* parent)
    : QWidget(parent)
    , m_info(info) {
    setFixedSize(Theme::InputThumbWidth, Theme::InputThumbHeight + 28);
    setCursor(Qt::PointingHandCursor);
    buildUI();
    updateStyle();
}

void InputCardWidget::buildUI() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // ── Thumbnail area ───────────────────────────────────────────
    m_thumbnailLabel = new QLabel(this);
    m_thumbnailLabel->setFixedSize(Theme::InputThumbWidth, Theme::InputThumbHeight);
    m_thumbnailLabel->setAlignment(Qt::AlignCenter);
    m_thumbnailLabel->setStyleSheet(
        QStringLiteral("background-color: %1; border: none; border-radius: 2px;")
            .arg(Theme::BgDarkest));

    // Show type icon as placeholder
    m_thumbnailLabel->setText(typeIconText());
    m_thumbnailLabel->setStyleSheet(
        m_thumbnailLabel->styleSheet() +
        QStringLiteral(" font-size: 28px; color: %1;").arg(typeColorHex()));

    layout->addWidget(m_thumbnailLabel);

    // ── Bottom info bar ──────────────────────────────────────────
    auto* infoBar = new QWidget(this);
    infoBar->setFixedHeight(28);
    infoBar->setStyleSheet(
        QStringLiteral("background-color: %1;").arg(Theme::BgCard));

    auto* infoLayout = new QHBoxLayout(infoBar);
    infoLayout->setContentsMargins(4, 2, 4, 2);
    infoLayout->setSpacing(4);

    // Input number badge
    m_numberLabel = new QLabel(QString::number(m_info.number), infoBar);
    m_numberLabel->setFixedSize(20, 20);
    m_numberLabel->setAlignment(Qt::AlignCenter);
    m_numberLabel->setStyleSheet(
        QStringLiteral("background-color: %1; color: white; font-size: 10px; "
                        "font-weight: bold; border-radius: 3px;")
            .arg(typeColorHex()));
    infoLayout->addWidget(m_numberLabel);

    // Input name
    m_nameLabel = new QLabel(m_info.name, infoBar);
    m_nameLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 10px;").arg(Theme::TextPrimary));
    m_nameLabel->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    infoLayout->addWidget(m_nameLabel, 1);

    // Type indicator
    m_typeLabel = new QLabel(this);
    m_typeLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 9px;").arg(Theme::TextMuted));

    switch (m_info.type) {
        case InputInfo::VideoFile:     m_typeLabel->setText(tr("VID")); break;
        case InputInfo::CaptureDevice: m_typeLabel->setText(tr("CAP")); break;
        case InputInfo::Image:         m_typeLabel->setText(tr("IMG")); break;
        case InputInfo::AudioFile:     m_typeLabel->setText(tr("AUD")); break;
        case InputInfo::PDF:           m_typeLabel->setText(tr("PDF")); break;
        case InputInfo::TestPattern:   m_typeLabel->setText(tr("TST")); break;
        case InputInfo::NDI:           m_typeLabel->setText(tr("NDI")); break;
        case InputInfo::Color:         m_typeLabel->setText(tr("CLR")); break;
    }
    infoLayout->addWidget(m_typeLabel);

    layout->addWidget(infoBar);
}

void InputCardWidget::setInputInfo(const InputInfo& info) {
    m_info = info;
    if (m_nameLabel) m_nameLabel->setText(info.name);
    if (m_numberLabel) m_numberLabel->setText(QString::number(info.number));
    updateStyle();
}

void InputCardWidget::setSelected(bool selected) {
    m_selected = selected;
    updateStyle();
}

void InputCardWidget::setPreview(bool preview) {
    m_isPreview = preview;
    updateStyle();
}

void InputCardWidget::setProgram(bool program) {
    m_isProgram = program;
    updateStyle();
}

void InputCardWidget::updateStyle() {
    QString borderColor;
    if (m_isProgram) {
        borderColor = Theme::ProgramBorder;
    } else if (m_isPreview) {
        borderColor = Theme::PreviewBorder;
    } else if (m_selected) {
        borderColor = Theme::AccentBlue;
    } else {
        borderColor = Theme::BorderMedium;
    }

    setStyleSheet(
        QStringLiteral("InputCardWidget { background-color: %1; border: 2px solid %2; border-radius: 4px; }")
            .arg(Theme::BgCard, borderColor));
}

QString InputCardWidget::typeIconText() const {
    switch (m_info.type) {
        case InputInfo::VideoFile:     return QStringLiteral("🎬");
        case InputInfo::CaptureDevice: return QStringLiteral("📹");
        case InputInfo::Image:         return QStringLiteral("🖼");
        case InputInfo::AudioFile:     return QStringLiteral("🎵");
        case InputInfo::PDF:           return QStringLiteral("📄");
        case InputInfo::TestPattern:   return QStringLiteral("📊");
        case InputInfo::NDI:           return QStringLiteral("📡");
        case InputInfo::Color:         return QStringLiteral("🎨");
    }
    return QStringLiteral("?");
}

QString InputCardWidget::typeColorHex() const {
    switch (m_info.type) {
        case InputInfo::VideoFile:     return Theme::AccentBlue;
        case InputInfo::CaptureDevice: return Theme::AccentOrange;
        case InputInfo::Image:         return Theme::AccentGreen;
        case InputInfo::AudioFile:     return QStringLiteral("#9C27B0");
        case InputInfo::PDF:           return QStringLiteral("#795548");
        case InputInfo::TestPattern:   return Theme::TextMuted;
        case InputInfo::NDI:           return Theme::AccentYellow;
        case InputInfo::Color:         return QStringLiteral("#E91E63");
    }
    return Theme::TextMuted;
}

void InputCardWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        emit clicked(m_info.id);
    } else if (event->button() == Qt::RightButton) {
        emit rightClicked(m_info.id);
    }
    QWidget::mousePressEvent(event);
}

void InputCardWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        emit doubleClicked(m_info.id);
    }
    QWidget::mouseDoubleClickEvent(event);
}

void InputCardWidget::paintEvent(QPaintEvent* event) {
    // Default paint (stylesheet-based)
    QWidget::paintEvent(event);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  InputStripWidget
// ═══════════════════════════════════════════════════════════════════════════════

InputStripWidget::InputStripWidget(QWidget* parent)
    : QWidget(parent) {
    buildUI();
}

void InputStripWidget::buildUI() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // ── Header ───────────────────────────────────────────────────
    auto* headerBar = new QHBoxLayout();
    headerBar->setContentsMargins(8, 4, 8, 4);

    auto* titleLabel = new QLabel(tr("INPUTS"), this);
    titleLabel->setObjectName(QStringLiteral("sectionTitle"));
    titleLabel->setStyleSheet(
        QStringLiteral("font-size: 11px; font-weight: bold; color: %1;").arg(Theme::TextSecondary));
    headerBar->addWidget(titleLabel);

    headerBar->addStretch();

    auto* addBtn = new QPushButton(tr("+ Add"), this);
    addBtn->setFixedHeight(24);
    addBtn->setToolTip(tr("Add a new input source"));
    addBtn->setStyleSheet(
        QStringLiteral("QPushButton { background-color: %1; color: %2; border: 1px solid %3; "
                        "border-radius: 3px; padding: 2px 10px; font-size: 11px; } "
                        "QPushButton:hover { border-color: %4; color: %4; }")
            .arg(Theme::BgCard, Theme::TextSecondary, Theme::BorderMedium, Theme::AccentBlue));
    connect(addBtn, &QPushButton::clicked, this, &InputStripWidget::addInputRequested);
    headerBar->addWidget(addBtn);

    mainLayout->addLayout(headerBar);

    // ── Scroll area with input cards ─────────────────────────────
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFixedHeight(Theme::InputThumbHeight + 28 + 12); // card + padding
    m_scrollArea->setStyleSheet(
        QStringLiteral("QScrollArea { background-color: %1; border: none; }").arg(Theme::BgDark));

    m_containerWidget = new QWidget(m_scrollArea);
    m_containerLayout = new QHBoxLayout(m_containerWidget);
    m_containerLayout->setContentsMargins(8, 4, 8, 4);
    m_containerLayout->setSpacing(6);
    m_containerLayout->addStretch(); // Push cards to the left

    m_scrollArea->setWidget(m_containerWidget);
    mainLayout->addWidget(m_scrollArea);
}

void InputStripWidget::addInput(const InputInfo& info) {
    auto* card = new InputCardWidget(info, m_containerWidget);

    connect(card, &InputCardWidget::clicked, this, [this](const QString& id) {
        // Deselect previous
        if (auto* prev = findCard(m_selectedId)) {
            prev->setSelected(false);
        }
        m_selectedId = id;
        if (auto* c = findCard(id)) {
            c->setSelected(true);
        }
        emit inputSelected(id);
    });

    connect(card, &InputCardWidget::doubleClicked, this, &InputStripWidget::inputActivated);
    connect(card, &InputCardWidget::rightClicked, this, &InputStripWidget::inputContextMenu);

    // Insert before the stretch
    m_containerLayout->insertWidget(m_containerLayout->count() - 1, card);
    m_cards.append(card);
}

void InputStripWidget::removeInput(const QString& id) {
    for (int i = 0; i < m_cards.size(); ++i) {
        if (m_cards[i]->inputInfo().id == id) {
            m_containerLayout->removeWidget(m_cards[i]);
            delete m_cards[i];
            m_cards.removeAt(i);
            break;
        }
    }
    if (m_selectedId == id) m_selectedId.clear();
}

void InputStripWidget::updateInput(const InputInfo& info) {
    if (auto* card = findCard(info.id)) {
        card->setInputInfo(info);
    }
}

void InputStripWidget::clearInputs() {
    for (auto* card : m_cards) {
        m_containerLayout->removeWidget(card);
        delete card;
    }
    m_cards.clear();
    m_selectedId.clear();
}

void InputStripWidget::setPreviewInput(const QString& id) {
    if (auto* prev = findCard(m_previewId)) prev->setPreview(false);
    m_previewId = id;
    if (auto* card = findCard(id)) card->setPreview(true);
}

void InputStripWidget::setProgramInput(const QString& id) {
    if (auto* prev = findCard(m_programId)) prev->setProgram(false);
    m_programId = id;
    if (auto* card = findCard(id)) card->setProgram(true);
}

InputCardWidget* InputStripWidget::findCard(const QString& id) const {
    for (auto* card : m_cards) {
        if (card->inputInfo().id == id) return card;
    }
    return nullptr;
}

} // namespace ui
