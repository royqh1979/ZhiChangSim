#include "SliderGroupWidget.h"

#include "DocumentController.h"
#include "ModelParameterChoice.h"
#include "ModelParameterControl.h"
#include "ModelParameterSlider.h"

#include <QVBoxLayout>

SliderGroupWidget::SliderGroupWidget(DocumentController *controller, QWidget *parent)
    : QWidget(parent)
    , m_controller(controller)
{
    setObjectName(QStringLiteral("sliderGroupWidget"));
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(2);
    layout->addStretch();
}

void SliderGroupWidget::setDefinition(const qds::core::SliderGroupDefinition::Data &data)
{
    if (m_data.parameterIds == data.parameterIds)
        return;
    m_data = data;
    auto *layout = qobject_cast<QVBoxLayout *>(this->layout());
    delete layout->takeAt(layout->count() - 1);
    for (ModelParameterControl *control : m_controls)
        control->deleteLater();
    m_controls.clear();
    for (const qds::core::EntityId id : m_data.parameterIds) {
        const auto *lookup = m_controller
            ? dynamic_cast<const qds::core::Lookup *>(m_controller->document().find(id)) : nullptr;
        ModelParameterControl *control = lookup
            ? static_cast<ModelParameterControl *>(new ModelParameterChoice(m_controller, this))
            : static_cast<ModelParameterControl *>(new ModelParameterSlider(m_controller, this));
        control->setCompactMode(true);
        control->setReadOnly(m_readOnly);
        control->selectParameter(id);
        layout->addWidget(control);
        m_controls.push_back(control);
    }
    layout->addStretch();
}

void SliderGroupWidget::setReadOnly(bool readOnly)
{
    if (m_readOnly == readOnly)
        return;
    m_readOnly = readOnly;
    for (ModelParameterControl *control : m_controls)
        control->setReadOnly(m_readOnly);
}

int SliderGroupWidget::refreshCount() const
{
    int result = 0;
    for (const ModelParameterControl *control : m_controls)
        result += control->refreshCount();
    return result;
}
