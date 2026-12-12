#include "SliderGroupWidget.h"

#include "DocumentController.h"
#include "ScalarLiteralSlider.h"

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
    if (m_data.literalIds == data.literalIds)
        return;
    m_data = data;
    auto *layout = qobject_cast<QVBoxLayout *>(this->layout());
    delete layout->takeAt(layout->count() - 1);
    for (ScalarLiteralSlider *slider : m_sliders)
        slider->deleteLater();
    m_sliders.clear();
    for (const qds::core::EntityId id : m_data.literalIds) {
        auto *slider = new ScalarLiteralSlider(m_controller, this);
        slider->setCompactMode(true);
        slider->setReadOnly(m_readOnly);
        slider->selectVariable(id);
        layout->addWidget(slider);
        m_sliders.push_back(slider);
    }
    layout->addStretch();
}

void SliderGroupWidget::setReadOnly(bool readOnly)
{
    if (m_readOnly == readOnly)
        return;
    m_readOnly = readOnly;
    for (ScalarLiteralSlider *slider : m_sliders)
        slider->setReadOnly(m_readOnly);
}

int SliderGroupWidget::refreshCount() const
{
    int result = 0;
    for (const ScalarLiteralSlider *slider : m_sliders)
        result += slider->refreshCount();
    return result;
}
