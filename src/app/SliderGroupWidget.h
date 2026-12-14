#pragma once

#include <core/Document.h>

#include <QPointer>
#include <QWidget>

class DocumentController;
class ModelParameterSlider;

class SliderGroupWidget : public QWidget
{
    Q_OBJECT

public:
    explicit SliderGroupWidget(DocumentController *controller, QWidget *parent = nullptr);

    void setDefinition(const qds::core::SliderGroupDefinition::Data &data);
    void setReadOnly(bool readOnly);
    int rowCount() const { return m_sliders.size(); }
    ModelParameterSlider *sliderAt(int index) const { return m_sliders.value(index); }
    int refreshCount() const;

private:
    QPointer<DocumentController> m_controller;
    qds::core::SliderGroupDefinition::Data m_data;
    QVector<ModelParameterSlider *> m_sliders;
    bool m_readOnly = false;
};
