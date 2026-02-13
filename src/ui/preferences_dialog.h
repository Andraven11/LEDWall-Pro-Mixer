#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  PreferencesDialog — Application settings (language, general options)
// ═══════════════════════════════════════════════════════════════════════════════

#include <QDialog>
#include <QPointer>

class QComboBox;
class QLabel;
class QDialogButtonBox;
class QGroupBox;
class QCheckBox;

namespace core {
class TranslationManager;
enum class Language : int;
}

namespace ui {

class PreferencesDialog : public QDialog {
    Q_OBJECT

public:
    explicit PreferencesDialog(core::TranslationManager* translationMgr,
                               QWidget* parent = nullptr);
    ~PreferencesDialog() override = default;

private slots:
    void onLanguageChanged(int index);
    void onAccepted();

private:
    void buildUI();
    void loadSettings();
    void saveSettings();

    core::TranslationManager* m_translationMgr = nullptr;

    // ── Widgets ──────────────────────────────────────────────────
    QPointer<QComboBox>        m_languageCombo;
    QPointer<QCheckBox>        m_restoreLayoutCheck;
    QPointer<QCheckBox>        m_showTooltipsCheck;
    QPointer<QDialogButtonBox> m_buttons;
};

} // namespace ui
