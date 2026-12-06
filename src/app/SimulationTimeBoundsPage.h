#pragma once

#include "SettingsDialog.h"

#include <core/SimulationSettings.h>

#include <QPointer>

class DocumentController;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;

class SimulationTimeBoundsPage : public SettingsPage
{
    Q_OBJECT

public:
    explicit SimulationTimeBoundsPage(DocumentController *controller, QWidget *parent = nullptr);

    void load() override;
    bool apply() override;
    qds::core::SimulationSettings settings() const;

private:
    QPointer<DocumentController> m_controller;
    QDoubleSpinBox *m_initialTime;
    QDoubleSpinBox *m_finalTime;
    QDoubleSpinBox *m_timeStep;
    QDoubleSpinBox *m_savePeriod;
    QCheckBox *m_savePerTimeStep;
    QComboBox *m_timeUnit;
    QLabel *m_error;
    double m_previousDt = 0.25;
};
