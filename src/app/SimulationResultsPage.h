#pragma once

#include "SettingsDialog.h"

class SimulationController;
class QLineEdit;
class QRadioButton;
class QToolButton;

class SimulationResultsPage : public SettingsPage
{
    Q_OBJECT

public:
    explicit SimulationResultsPage(SimulationController *controller, QWidget *parent = nullptr);
    void load() override;
    bool apply() override;

private:
    SimulationController *m_controller;
    QRadioButton *m_companion;
    QRadioButton *m_custom;
    QLineEdit *m_directory;
    QToolButton *m_browse;
};
