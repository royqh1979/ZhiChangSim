#pragma once

#include "SettingsDialog.h"

class QComboBox;

class EditingSettingsPage : public SettingsPage
{
    Q_OBJECT

public:
    explicit EditingSettingsPage(QWidget *parent = nullptr);

    void load() override;
    bool apply() override;

private:
    QComboBox *m_canvasDeleteAction;
};
