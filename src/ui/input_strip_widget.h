#pragma once

#include <QWidget>
#include <QPointer>
#include <QString>
#include <QList>
#include <QSize>

class QLabel;
class QScrollArea;
class QHBoxLayout;

namespace ui {

/**
 * @brief Represents a single input source in the input strip.
 *
 * Input types include: video files, capture devices, images, audio, PDFs, etc.
 */
struct InputInfo {
    enum Type {
        VideoFile,
        CaptureDevice,
        Image,
        AudioFile,
        PDF,
        TestPattern,
        NDI,
        Color
    };

    QString id;
    QString name;
    QString filePath;
    Type    type = VideoFile;
    int     number = 0;          // Input number (1-based)
    bool    isActive = false;    // Currently playing/active
    bool    isPreview = false;   // Assigned to preview
    bool    isProgram = false;   // Assigned to program
};

/**
 * @brief Single input card widget shown in the input strip.
 *
 * Shows a small thumbnail preview, input number, name, and type icon.
 * Click to select for preview, double-click to put on program.
 */
class InputCardWidget : public QWidget {
    Q_OBJECT

public:
    explicit InputCardWidget(const InputInfo& info, QWidget* parent = nullptr);
    ~InputCardWidget() override = default;

    void setInputInfo(const InputInfo& info);
    [[nodiscard]] const InputInfo& inputInfo() const { return m_info; }

    void setSelected(bool selected);
    void setPreview(bool preview);
    void setProgram(bool program);

signals:
    void clicked(const QString& inputId);
    void doubleClicked(const QString& inputId);
    void rightClicked(const QString& inputId);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void buildUI();
    void updateStyle();
    QString typeIconText() const;
    QString typeColorHex() const;

    InputInfo m_info;
    bool m_selected = false;
    bool m_isPreview = false;
    bool m_isProgram = false;

    QPointer<QLabel> m_thumbnailLabel;
    QPointer<QLabel> m_numberLabel;
    QPointer<QLabel> m_nameLabel;
    QPointer<QLabel> m_typeLabel;
};

/**
 * @brief Scrollable horizontal strip of input source thumbnails.
 *
 * Inspired by vMix's bottom input row. Shows all loaded inputs as
 * small preview cards. Clicking selects for preview; double-click
 * sends to program.
 */
class InputStripWidget : public QWidget {
    Q_OBJECT

public:
    explicit InputStripWidget(QWidget* parent = nullptr);
    ~InputStripWidget() override = default;

    /// Add a new input to the strip
    void addInput(const InputInfo& info);

    /// Remove an input by ID
    void removeInput(const QString& id);

    /// Update an existing input
    void updateInput(const InputInfo& info);

    /// Clear all inputs
    void clearInputs();

    /// Get the currently selected input ID
    [[nodiscard]] QString selectedInputId() const { return m_selectedId; }

    /// Set which input is on preview / program
    void setPreviewInput(const QString& id);
    void setProgramInput(const QString& id);

    /// Number of inputs
    [[nodiscard]] int inputCount() const { return m_cards.size(); }

signals:
    void inputSelected(const QString& inputId);
    void inputActivated(const QString& inputId);  // double-click
    void inputContextMenu(const QString& inputId);
    void addInputRequested();

private:
    void buildUI();
    InputCardWidget* findCard(const QString& id) const;

    QPointer<QScrollArea> m_scrollArea;
    QPointer<QWidget>     m_containerWidget;
    QPointer<QHBoxLayout> m_containerLayout;

    QList<InputCardWidget*> m_cards;
    QString m_selectedId;
    QString m_previewId;
    QString m_programId;
};

} // namespace ui
