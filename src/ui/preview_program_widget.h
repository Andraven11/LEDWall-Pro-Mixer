#pragma once

#include <QWidget>
#include <QPointer>
#include <QString>
#include <QList>

#include "display/output_device.h"

#include <array>
#include <vector>

class QLabel;
class QComboBox;
class QLineEdit;
class QVBoxLayout;
class QHBoxLayout;
class QPushButton;

namespace display {
class DisplayManager;
class OutputWindowManager;
}

namespace ui {

class VideoViewport;

/**
 * @brief Monitor widget showing either Preview or Program output.
 *
 * Layout (top → bottom):
 *
 *   ┌─[1][2][3][4][5][6][7][8]──[▼ Output Device ▼]──[Name]──[CONN]──W:__ H:__ Hz:__ [Apply]─┐
 *   │  PREVIEW / PROGRAM   ·  input label                                                     │
 *   │  ┌──────────────────────────────────────────┐                                            │
 *   │  │            VideoViewport                 │                                            │
 *   │  │         (aspect-ratio locked)            │                                            │
 *   │  └──────────────────────────────────────────┘                                            │
 *   │  status label                                                                            │
 *   └─────────────────────────────────────────────────────────────────────────────────────────┘
 *
 * Each of the 8 slots independently stores which output device is assigned to it
 * and at what resolution.  The dropdown + fields reflect the *currently active slot*.
 */
class MonitorWidget : public QWidget {
    Q_OBJECT

public:
    enum Role { Preview, Program };
    static constexpr int SlotCount = 8;

    explicit MonitorWidget(Role role, QWidget* parent = nullptr);
    ~MonitorWidget() override = default;

    /// Access the embedded OpenGL viewport for rendering
    [[nodiscard]] VideoViewport* viewport() const { return m_viewport; }

    // ── Output window manager (for duplicate detection) ──────────

    /// Set the output window manager reference (for duplicate detection & fullscreen).
    void setOutputWindowManager(display::OutputWindowManager* mgr) { m_outputWindowMgr = mgr; }

    // ── Output device list ───────────────────────────────────────

    /// Replace the list of assignable output devices.
    void setAvailableOutputs(const std::vector<display::OutputDevice>& outputs);

    // ── Slot management ──────────────────────────────────────────

    /// Currently active slot index (0-7).
    [[nodiscard]] int currentSlot() const { return m_currentSlot; }

    /// Set the active slot (0-7).
    void setCurrentSlot(int slot);

    /// Output device id assigned to the given slot, or empty.
    [[nodiscard]] QString slotOutputId(int slot) const;

    /// Currently selected output device id (for the active slot).
    [[nodiscard]] QString selectedOutputId() const;

    /// Currently selected output device (for the active slot), or nullptr.
    [[nodiscard]] const display::OutputDevice* selectedOutput() const;

    // ── Resolution ───────────────────────────────────────────────

    [[nodiscard]] int resWidth()  const { return m_resWidth; }
    [[nodiscard]] int resHeight() const { return m_resHeight; }
    [[nodiscard]] int refreshHz() const { return m_refreshHz; }

    /// Manually override resolution (e.g. from config sync).
    void setResolution(int width, int height, int refreshHz);

    // ── Display info ─────────────────────────────────────────────

    void setDisplayName(const QString& name);
    void setResolutionText(const QString& text);
    void setInputLabel(const QString& inputName);
    void setActive(bool active);

    [[nodiscard]] Role role() const { return m_role; }

signals:
    void clicked();
    void doubleClicked();

    /// Emitted when a slot is selected (0-7).
    void slotChanged(int slotIndex);

    /// Emitted when screen selection changes in the dropdown (for the active slot).
    void outputSelected(const QString& outputId);

    /// Emitted when Apply is pressed for the active slot.
    void configApplied(const QString& outputId, int width, int height, int hz,
                       const QString& name);

    /// Emitted whenever a slot's config changes (dropdown, apply, name).
    /// Used for PVW↔PGM bidirectional sync.
    void slotConfigUpdated(int slot, const QString& outputId,
                           int width, int height, int hz,
                           const QString& name);

public slots:
    /// Receive a slot update from the peer monitor (no re-emit → no loop).
    void updateSlotFromPeer(int slot, const QString& outputId,
                            int width, int height, int hz,
                            const QString& name);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* obj, QEvent* event) override;

private slots:
    void onSlotButtonClicked(int slot);
    void onOutputComboChanged(int comboIndex);
    void applyOutputConfig();

private:
    void buildUI();
    void updateBorderStyle();
    void enforceViewportAspectRatio();
    void populateFieldsFromSlot();
    void populateFieldsFromOutput(const display::OutputDevice& dev);
    void saveCurrentSlotFields();
    void updateSlotButtonStyles();

    Role m_role;
    bool m_active = false;

    // ── Per-slot state ───────────────────────────────────────────
    struct SlotState {
        QString assignedOutputId;   // "" = none / first available
        int     width     = 1920;
        int     height    = 1080;
        int     refreshHz = 60;
        QString customName;         // user-editable name
    };
    std::array<SlotState, SlotCount> m_slots{};
    int m_currentSlot = 0;          // active slot (0-7)

    // ── Available output devices (from DisplayManager) ───────────
    std::vector<display::OutputDevice> m_availableOutputs;

    // ── Output window manager ────────────────────────────────────
    display::OutputWindowManager* m_outputWindowMgr = nullptr;

    // ── Widgets ──────────────────────────────────────────────────
    QPointer<VideoViewport> m_viewport;
    QPointer<QWidget>  m_viewportFrame;
    QPointer<QLabel>   m_roleLabel;
    QPointer<QLabel>   m_displayLabel;
    QPointer<QLabel>   m_inputLabel;

    // Slot buttons (1-8)
    QList<QPointer<QPushButton>> m_slotButtons;

    // Output selector & configuration fields
    QPointer<QComboBox>   m_outputCombo;
    QPointer<QLineEdit>   m_outputNameEdit;
    QPointer<QLabel>      m_connectionLabel;
    QPointer<QLineEdit>   m_widthEdit;
    QPointer<QLineEdit>   m_heightEdit;
    QPointer<QComboBox>   m_hzCombo;
    QPointer<QPushButton> m_applyBtn;

    // Current resolution state (from active slot — drives viewport aspect)
    int m_resWidth   = 1920;
    int m_resHeight  = 1080;
    int m_refreshHz  = 60;
};

/**
 * @brief Container widget holding Preview (left) and Program (right) monitors
 *        with transition controls in between.
 */
class PreviewProgramWidget : public QWidget {
    Q_OBJECT

public:
    explicit PreviewProgramWidget(QWidget* parent = nullptr);
    ~PreviewProgramWidget() override = default;

    [[nodiscard]] MonitorWidget* previewMonitor() const { return m_preview; }
    [[nodiscard]] MonitorWidget* programMonitor() const { return m_program; }

signals:
    void cutRequested();
    void autoRequested();

private:
    void buildUI();

    QPointer<MonitorWidget> m_preview;
    QPointer<MonitorWidget> m_program;
};

} // namespace ui
