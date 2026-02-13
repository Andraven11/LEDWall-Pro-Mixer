#include "ui/output_config_dialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QVBoxLayout>

#include "display/output_device.h"

namespace ui {

OutputConfigDialog::OutputConfigDialog(QWidget* parent)
    : QDialog(parent)
    , m_customResolutionCheckBox(nullptr)
    , m_widthSpinBox(nullptr)
    , m_heightSpinBox(nullptr)
    , m_refreshSpinBox(nullptr) {
    setWindowTitle(tr("Output Configuration"));
    setModal(true);
    buildUi();
}

void OutputConfigDialog::setOutputDevice(const display::OutputDevice& device) {
    m_customResolutionCheckBox->setChecked(false);
    m_widthSpinBox->setValue(device.width);
    m_heightSpinBox->setValue(device.height);
    m_refreshSpinBox->setValue(static_cast<double>(device.refreshHz));

    updateWidgetsState();
}

bool OutputConfigDialog::useCustomResolution() const {
    return m_customResolutionCheckBox->isChecked();
}

QSize OutputConfigDialog::customResolution() const {
    return QSize(m_widthSpinBox->value(), m_heightSpinBox->value());
}

double OutputConfigDialog::refreshRate() const {
    return m_refreshSpinBox->value();
}

void OutputConfigDialog::buildUi() {
    auto* mainLayout = new QVBoxLayout(this);

    m_customResolutionCheckBox = new QCheckBox(tr("Use custom resolution"), this);
    connect(m_customResolutionCheckBox, &QCheckBox::toggled, this, &OutputConfigDialog::updateWidgetsState);

    m_widthSpinBox = new QSpinBox(this);
    m_widthSpinBox->setRange(320, 7680);
    m_widthSpinBox->setSingleStep(16);

    m_heightSpinBox = new QSpinBox(this);
    m_heightSpinBox->setRange(240, 4320);
    m_heightSpinBox->setSingleStep(8);

    m_refreshSpinBox = new QDoubleSpinBox(this);
    m_refreshSpinBox->setRange(12.0, 240.0);
    m_refreshSpinBox->setDecimals(2);
    m_refreshSpinBox->setSingleStep(1.0);

    auto* formLayout = new QFormLayout();
    formLayout->addRow(tr("Width"), m_widthSpinBox);
    formLayout->addRow(tr("Height"), m_heightSpinBox);
    formLayout->addRow(tr("Refresh (Hz)"), m_refreshSpinBox);

    auto* buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    mainLayout->addWidget(m_customResolutionCheckBox);
    mainLayout->addLayout(formLayout);
    mainLayout->addWidget(buttonBox);

    resize(320, 200);
    updateWidgetsState();
}

void OutputConfigDialog::updateWidgetsState() {
    const bool enabled = m_customResolutionCheckBox->isChecked();
    m_widthSpinBox->setEnabled(enabled);
    m_heightSpinBox->setEnabled(enabled);
    m_refreshSpinBox->setEnabled(enabled);
}

} // namespace ui
