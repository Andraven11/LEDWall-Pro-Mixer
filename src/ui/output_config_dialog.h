#pragma once

#include <QDialog>
#include <QSize>

class QCheckBox;
class QDoubleSpinBox;
class QSpinBox;

namespace display {
struct OutputDevice;
}

namespace ui {

class OutputConfigDialog : public QDialog {
    Q_OBJECT

public:
    explicit OutputConfigDialog(QWidget* parent = nullptr);

    void setOutputDevice(const display::OutputDevice& device);

    bool useCustomResolution() const;
    QSize customResolution() const;
    double refreshRate() const;

private:
    void buildUi();
    void updateWidgetsState();

    QCheckBox* m_customResolutionCheckBox;
    QSpinBox* m_widthSpinBox;
    QSpinBox* m_heightSpinBox;
    QDoubleSpinBox* m_refreshSpinBox;
};

} // namespace ui
