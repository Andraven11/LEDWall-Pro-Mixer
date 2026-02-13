#pragma once

#include <QWidget>
#include <QPointer>
#include <QString>

class QLabel;
class QProgressBar;
class QHBoxLayout;
class QTimer;

namespace ui {

/**
 * @brief Compact horizontal performance bar showing CPU %, GPU %,
 *        VRAM, RAM, and FPS in real-time.
 *
 * Sits at the top of the mixer page, always visible, with colored
 * progress bars that go green→yellow→red based on load.
 */
class PerformanceBarWidget : public QWidget {
    Q_OBJECT

public:
    explicit PerformanceBarWidget(QWidget* parent = nullptr);
    ~PerformanceBarWidget() override = default;

    void setCpuUsage(int percent);
    void setGpuUsage(int percent);
    void setRamUsage(int usedMB, int totalMB);
    void setVramUsage(int usedMB, int totalMB);
    void setFps(double fps);
    void setGpuName(const QString& name);

public slots:
    void refreshFromSystem();

private:
    void buildUI();
    void updateBarColor(QProgressBar* bar, int value);

    QPointer<QProgressBar> m_cpuBar;
    QPointer<QProgressBar> m_gpuBar;
    QPointer<QLabel> m_cpuLabel;
    QPointer<QLabel> m_gpuLabel;
    QPointer<QLabel> m_ramLabel;
    QPointer<QLabel> m_vramLabel;
    QPointer<QLabel> m_fpsLabel;
    QPointer<QLabel> m_gpuNameLabel;
    QPointer<QTimer> m_refreshTimer;
};

} // namespace ui
