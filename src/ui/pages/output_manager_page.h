#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  OutputManagerPage — full output management sidebar page.
//
//  Features:
//    • Dynamic 8-slot table synced with DisplayManager
//    • Per-slot: toggle fullscreen, test pattern, identify
//    • Global: Identify All, Close All, Save/Load config
//    • Real-time hot-plug updates
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QPointer>

#include <array>

class QLabel;
class QTableWidget;
class QPushButton;
class QComboBox;

namespace display {
class DisplayManager;
class OutputWindowManager;
}

namespace ui {

/**
 * @brief Output management page — configure and control up to 8 outputs.
 */
class OutputManagerPage : public QWidget {
    Q_OBJECT

public:
    explicit OutputManagerPage(QWidget* parent = nullptr);
    ~OutputManagerPage() override = default;

    /// Set the DisplayManager reference for live data.
    void setDisplayManager(display::DisplayManager* mgr);

    /// Set the OutputWindowManager for fullscreen / patterns / identify.
    void setOutputWindowManager(display::OutputWindowManager* mgr);

    /// Refresh the table from current state.
    void refreshTable();

signals:
    void configureOutput(int index);

private slots:
    void onIdentifyAll();
    void onCloseAll();
    void onSaveConfig();
    void onLoadConfig();

private:
    void buildUI();
    void updateRow(int row);
    void onTestPatternChanged(int slotIndex);
    void onToggleFullscreen(int slotIndex);
    void onIdentifySlot(int slotIndex);

    display::DisplayManager*      m_displayMgr      = nullptr;
    display::OutputWindowManager*  m_outputWindowMgr  = nullptr;

    QPointer<QTableWidget> m_table;
    QPointer<QLabel>       m_statusLabel;

    // Per-row combo for test patterns (stored to query current selection)
    std::array<QPointer<QComboBox>, 8>    m_patternCombos{};
    std::array<QPointer<QPushButton>, 8>  m_fullscreenBtns{};
};

} // namespace ui
