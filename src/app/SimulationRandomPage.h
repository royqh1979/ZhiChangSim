#pragma once

#include "SettingsDialog.h"

class DocumentController;
class QCheckBox;
class QSpinBox;

class SimulationRandomPage : public SettingsPage
{
    Q_OBJECT

public:
    explicit SimulationRandomPage(DocumentController *controller, QWidget *parent = nullptr);
    void load() override;
    bool apply() override;

private:
    DocumentController *m_controller;
    QCheckBox *m_fixedSeed;
    QSpinBox *m_noiseSeed;
};
