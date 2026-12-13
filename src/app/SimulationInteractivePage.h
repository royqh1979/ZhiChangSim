#pragma once

#include "SettingsDialog.h"

#include <QPointer>

class DocumentController;
class QSpinBox;

class SimulationInteractivePage : public SettingsPage
{
    Q_OBJECT

public:
    explicit SimulationInteractivePage(DocumentController *controller, QWidget *parent = nullptr);

    void load() override;
    bool apply() override;

private:
    QPointer<DocumentController> m_controller;
    QSpinBox *m_checkpointInterval;
};
