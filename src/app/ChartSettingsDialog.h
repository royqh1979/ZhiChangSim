#pragma once

#include <core/Diagram.h>

#include <QDialog>

class QComboBox;
class VariableComboBox;
class DocumentController;

class ChartSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    ChartSettingsDialog(DocumentController *controller, const qds::core::ChartDefinition::Data &data,
        QWidget *parent = nullptr);

    qds::core::ChartDefinition::Data data() const;
    void accept() override;

private:
    qds::core::ChartDefinition::Data m_data;
    QComboBox *m_type;
    VariableComboBox *m_variable;
    QComboBox *m_seriesStyle;
};
