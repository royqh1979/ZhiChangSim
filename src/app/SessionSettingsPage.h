#pragma once

#include "SettingsDialog.h"

class QCheckBox;

class SessionSettingsPage : public SettingsPage
{
    Q_OBJECT

public:
    explicit SessionSettingsPage(QWidget *parent = nullptr);

    void load() override;
    bool apply() override;

signals:
    void autoSaveChanged(bool enabled);

private:
    QCheckBox *m_autoSaveEnabled;
};
