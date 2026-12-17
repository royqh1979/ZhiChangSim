#pragma once

#include <core/Document.h>

#include <QPointer>
#include <QWidget>

class DocumentController;
class ModelParameterControl;

class SliderGroupWidget : public QWidget
{
    Q_OBJECT

public:
    explicit SliderGroupWidget(DocumentController *controller, QWidget *parent = nullptr);

    void setDefinition(const qds::core::SliderGroupDefinition::Data &data);
    void setReadOnly(bool readOnly);
    int rowCount() const { return m_controls.size(); }
    ModelParameterControl *controlAt(int index) const { return m_controls.value(index); }
    int refreshCount() const;

private:
    QPointer<DocumentController> m_controller;
    qds::core::SliderGroupDefinition::Data m_data;
    QVector<ModelParameterControl *> m_controls;
    bool m_readOnly = false;
};
