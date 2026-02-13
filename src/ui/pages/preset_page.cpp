#include "ui/pages/preset_page.h"
#include "ui/theme.h"
#include "core/logger.h"

#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace ui {

PresetPage::PresetPage(QWidget* parent)
    : QWidget(parent) {
    buildUI();
    refreshPresetList();
}

// ── Helpers ──────────────────────────────────────────────────────────────────

QString PresetPage::presetsDir() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                  + QStringLiteral("/presets");
    QDir().mkpath(dir);
    return dir;
}

void PresetPage::refreshPresetList() {
    if (!m_presetList) return;
    m_presetList->clear();

    QDir dir(presetsDir());
    const QStringList files = dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    if (files.isEmpty()) {
        m_presetList->addItem(tr("(no saved presets)"));
        return;
    }
    for (const QString& f : files) {
        m_presetList->addItem(QFileInfo(f).baseName());
    }
}

// ── UI ───────────────────────────────────────────────────────────────────────

void PresetPage::buildUI() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);

    auto* title = new QLabel(tr("Preset"), this);
    title->setStyleSheet(
        QStringLiteral("font-size: 16px; font-weight: bold; color: %1; background: transparent;")
            .arg(Theme::TextPrimary));
    layout->addWidget(title);

    // ── Buttons bar ──────────────────────────────────────────────
    auto* btnBar = new QHBoxLayout();

    auto makeBtn = [&](const QString& text, const char* color) {
        auto* btn = new QPushButton(text, this);
        btn->setStyleSheet(
            QStringLiteral("QPushButton { background-color: %1; color: white; padding: 6px 16px; border-radius: 4px; }"
                            "QPushButton:hover { opacity: 0.8; }").arg(color));
        return btn;
    };

    auto* saveBtn   = makeBtn(tr("Save Preset"), Theme::AccentBlue);
    auto* loadBtn   = makeBtn(tr("Load"),         Theme::AccentGreen);
    auto* deleteBtn = makeBtn(tr("Delete"),       Theme::AccentRed);

    btnBar->addWidget(saveBtn);
    btnBar->addWidget(loadBtn);
    btnBar->addWidget(deleteBtn);
    btnBar->addStretch();
    layout->addLayout(btnBar);

    // ── Preset list ──────────────────────────────────────────────
    m_presetList = new QListWidget(this);
    m_presetList->setAlternatingRowColors(true);
    m_presetList->setStyleSheet(
        QStringLiteral("QListWidget { alternate-background-color: %1; }")
            .arg(Theme::BgPanel));
    layout->addWidget(m_presetList, 1);

    // ── Connections ──────────────────────────────────────────────
    connect(saveBtn, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        QString name = QInputDialog::getText(this, tr("Save Preset"),
                                              tr("Preset name:"), QLineEdit::Normal,
                                              QString(), &ok);
        if (!ok || name.trimmed().isEmpty()) return;
        name = name.trimmed();

        // Build a minimal preset JSON — consumers can enrich via presetSaved signal
        QJsonObject root;
        root[QStringLiteral("name")]    = name;
        root[QStringLiteral("version")] = QStringLiteral("1.0");

        QString path = presetsDir() + QStringLiteral("/") + name + QStringLiteral(".json");
        QFile file(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
            file.close();
            core::Logger::info(QStringLiteral("Preset saved: %1").arg(name));
            emit presetSaved(name);
        } else {
            core::Logger::error(QStringLiteral("Failed to save preset: %1").arg(path));
        }
        refreshPresetList();
    });

    connect(loadBtn, &QPushButton::clicked, this, [this]() {
        auto* item = m_presetList->currentItem();
        if (!item || item->text().startsWith(QLatin1Char('('))) return;

        const QString name = item->text();
        QString path = presetsDir() + QStringLiteral("/") + name + QStringLiteral(".json");
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            core::Logger::error(QStringLiteral("Cannot read preset: %1").arg(path));
            return;
        }
        QByteArray data = file.readAll();
        file.close();

        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(data, &err);
        if (doc.isNull()) {
            core::Logger::error(QStringLiteral("Invalid preset JSON: %1").arg(err.errorString()));
            return;
        }
        core::Logger::info(QStringLiteral("Preset loaded: %1").arg(name));
        emit presetLoaded(name);
    });

    connect(deleteBtn, &QPushButton::clicked, this, [this]() {
        auto* item = m_presetList->currentItem();
        if (!item || item->text().startsWith(QLatin1Char('('))) return;

        const QString name = item->text();
        if (QMessageBox::question(this, tr("Delete Preset"),
                                   tr("Delete preset \"%1\"?").arg(name))
            != QMessageBox::Yes) {
            return;
        }

        QString path = presetsDir() + QStringLiteral("/") + name + QStringLiteral(".json");
        if (QFile::remove(path)) {
            core::Logger::info(QStringLiteral("Preset deleted: %1").arg(name));
        }
        refreshPresetList();
    });
}

} // namespace ui
