#pragma once

#include "SettingsDialog.h"

#include <core/Model.h>

class DocumentController;
class QComboBox;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

class SimulationParametersPage : public SettingsPage
{
    Q_OBJECT

public:
    explicit SimulationParametersPage(DocumentController *controller, QWidget *parent = nullptr);
    void load() override;
    bool apply() override;

private:
    void updateVisibility();
    static QString kindTitle(qds::core::ScalarLiteralTargetKind kind);

    DocumentController *m_controller;
    QLineEdit *m_filter;
    QComboBox *m_kindFilter;
    QTreeWidget *m_parameters;
    bool m_loading = false;
};
