#pragma once

#include <core/Document.h>

#include <QDialog>

class DocumentController;
class QListWidget;

class SliderGroupSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    SliderGroupSettingsDialog(DocumentController *controller, const qds::core::SliderGroupDefinition::Data &data,
        QWidget *parent = nullptr);

    qds::core::SliderGroupDefinition::Data data() const;

private:
    QListWidget *m_parameters;
    qds::core::SliderGroupDefinition::Data m_data;
};
