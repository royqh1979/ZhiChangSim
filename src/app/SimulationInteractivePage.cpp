#include "SimulationInteractivePage.h"

#include "DocumentController.h"

#include <QFormLayout>
#include <QSpinBox>
#include <QVBoxLayout>

SimulationInteractivePage::SimulationInteractivePage(DocumentController *controller, QWidget *parent)
    : SettingsPage(tr("Interactive Simulation"), QIcon(QStringLiteral(":/icons/interactive-simulation.svg")), parent)
    , m_controller(controller)
    , m_checkpointInterval(new QSpinBox(this))
{
    setObjectName(QStringLiteral("interactiveSimulationPage"));
    m_checkpointInterval->setObjectName(QStringLiteral("checkpointInterval"));
    m_checkpointInterval->setToolTip(tr("Number of integration steps between interactive-simulation checkpoints. Default: 1024. Set to 0 to disable checkpoints. This affects Back performance and memory use, not simulation results."));
    m_checkpointInterval->setRange(0, static_cast<int>(qds::core::InteractiveSimulationSettings::maximumCheckpointInterval));
    m_checkpointInterval->setSpecialValueText(tr("Disabled"));
    auto *form = new QFormLayout;
    form->addRow(tr("Checkpoint interval (steps)"), m_checkpointInterval);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addStretch(1);
    connect(m_checkpointInterval, QOverload<int>::of(&QSpinBox::valueChanged), this, &SettingsPage::changed);
}

void SimulationInteractivePage::load()
{
    if (!m_controller)
        return;
    m_checkpointInterval->setValue(static_cast<int>(
        m_controller->document().interactiveSimulationSettings().checkpointIntervalSteps()));
}

bool SimulationInteractivePage::apply()
{
    if (!m_controller)
        return false;
    return m_controller->setInteractiveSimulationSettings(
        qds::core::InteractiveSimulationSettings(static_cast<quint64>(m_checkpointInterval->value())));
}
