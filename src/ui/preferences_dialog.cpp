#include "ui/preferences_dialog.h"
#include "core/translation_manager.h"
#include "core/logger.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QMessageBox>
#include <QSettings>

namespace ui {

PreferencesDialog::PreferencesDialog(core::TranslationManager* translationMgr,
                                     QWidget* parent)
    : QDialog(parent)
    , m_translationMgr(translationMgr) {
    buildUI();
    loadSettings();
    setMinimumWidth(420);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  UI construction
// ═══════════════════════════════════════════════════════════════════════════════

void PreferencesDialog::buildUI() {
    setWindowTitle(tr("Preferences"));

    auto* mainLayout = new QVBoxLayout(this);

    // ── Language group ───────────────────────────────────────────
    auto* langGroup = new QGroupBox(tr("Language / Lingua"), this);
    auto* langForm  = new QFormLayout(langGroup);

    m_languageCombo = new QComboBox(langGroup);
    // Items: display name + ISO code stored as user data
    m_languageCombo->addItem(QStringLiteral("English"), QStringLiteral("en"));
    m_languageCombo->addItem(QStringLiteral("Italiano"), QStringLiteral("it"));

    // Select current language
    if (m_translationMgr) {
        const QString currentCode = m_translationMgr->currentLanguageCode();
        for (int i = 0; i < m_languageCombo->count(); ++i) {
            if (m_languageCombo->itemData(i).toString() == currentCode) {
                m_languageCombo->setCurrentIndex(i);
                break;
            }
        }
    }

    auto* langHint = new QLabel(
        tr("Choose the interface language.\n"
           "Scegli la lingua dell'interfaccia."), langGroup);
    langHint->setStyleSheet(QStringLiteral("color: #888; font-size: 11px;"));

    langForm->addRow(tr("Interface language:"), m_languageCombo);
    langForm->addRow(langHint);

    mainLayout->addWidget(langGroup);

    // ── General group ────────────────────────────────────────────
    auto* generalGroup = new QGroupBox(tr("General"), this);
    auto* generalLayout = new QVBoxLayout(generalGroup);

    m_restoreLayoutCheck = new QCheckBox(
        tr("Restore window layout on startup"), generalGroup);
    m_restoreLayoutCheck->setToolTip(
        tr("Restore the last saved window layout when the application starts"));
    generalLayout->addWidget(m_restoreLayoutCheck);

    m_showTooltipsCheck = new QCheckBox(
        tr("Show tooltips on hover"), generalGroup);
    m_showTooltipsCheck->setToolTip(
        tr("Show helpful tooltip balloons when hovering over buttons and icons"));
    generalLayout->addWidget(m_showTooltipsCheck);

    mainLayout->addWidget(generalGroup);

    // ── Buttons ──────────────────────────────────────────────────
    mainLayout->addStretch();

    m_buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_buttons->button(QDialogButtonBox::Ok)->setToolTip(tr("Apply settings and close"));
    m_buttons->button(QDialogButtonBox::Cancel)->setToolTip(tr("Discard changes"));
    connect(m_buttons, &QDialogButtonBox::accepted, this, &PreferencesDialog::onAccepted);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    mainLayout->addWidget(m_buttons);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Settings persistence (QSettings)
// ═══════════════════════════════════════════════════════════════════════════════

void PreferencesDialog::loadSettings() {
    QSettings s(QStringLiteral("LEDWallProMixer"), QStringLiteral("LEDWallProMixer"));

    const bool restoreLayout = s.value("preferences/restoreLayout", true).toBool();
    m_restoreLayoutCheck->setChecked(restoreLayout);

    const bool showTooltips = s.value("preferences/showTooltips", true).toBool();
    m_showTooltipsCheck->setChecked(showTooltips);
}

void PreferencesDialog::saveSettings() {
    QSettings s(QStringLiteral("LEDWallProMixer"), QStringLiteral("LEDWallProMixer"));

    const QString langCode = m_languageCombo->currentData().toString();
    s.setValue("preferences/language", langCode);
    s.setValue("preferences/restoreLayout", m_restoreLayoutCheck->isChecked());
    s.setValue("preferences/showTooltips", m_showTooltipsCheck->isChecked());
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Slots
// ═══════════════════════════════════════════════════════════════════════════════

void PreferencesDialog::onLanguageChanged(int index) {
    Q_UNUSED(index);
}

void PreferencesDialog::onAccepted() {
    saveSettings();

    // Apply language change immediately
    if (m_translationMgr) {
        const QString langCode = m_languageCombo->currentData().toString();
        if (langCode != m_translationMgr->currentLanguageCode()) {
            m_translationMgr->setLanguage(langCode);
            core::Logger::info(QStringLiteral("Language changed to: %1").arg(langCode));
        }
    }

    accept();
}

} // namespace ui
