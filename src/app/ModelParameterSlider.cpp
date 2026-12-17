#include "ModelParameterSlider.h"

#include "DocumentController.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using namespace qds::core;

namespace {

QString displayNumber(double value)
{
    return QString::number(value, 'g', 12);
}

} // namespace

ModelParameterSlider::ModelParameterSlider(DocumentController *controller, QWidget *parent)
    : ModelParameterControl(parent)
    , m_controller(controller)
    , m_slider(new QSlider(Qt::Horizontal, this))
    , m_name(new QLabel(this))
    , m_compactValue(new QLabel(this))
    , m_compactLayout(new QHBoxLayout)
    , m_minimum(new QLabel(this))
    , m_maximum(new QLabel(this))
    , m_value(new QLabel(this))
{
    setObjectName(QStringLiteral("modelParameterSliderWidget"));
    m_slider->setObjectName(QStringLiteral("modelParameterSlider"));
    m_name->setObjectName(QStringLiteral("modelParameterName"));
    m_compactValue->setObjectName(QStringLiteral("modelParameterCompactValue"));
    m_minimum->setObjectName(QStringLiteral("modelParameterMinimum"));
    m_maximum->setObjectName(QStringLiteral("modelParameterMaximum"));
    m_value->setObjectName(QStringLiteral("modelParameterValue"));
    m_name->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_compactValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_minimum->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_maximum->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_value->setAlignment(Qt::AlignCenter);
    m_name->hide();
    m_compactValue->hide();
    m_slider->setRange(0, 10000);
    m_slider->setMinimumHeight(0);
    m_slider->setCursor(Qt::SizeHorCursor);
    m_slider->setStyleSheet(QStringLiteral(
        "QSlider::groove:horizontal { height: 4px; } QSlider::handle:horizontal { width: 24px; }"));

    m_compactLayout->setContentsMargins(0, 0, 0, 0);
    m_compactLayout->addWidget(m_name, 1);
    m_compactLayout->addWidget(m_compactValue);
    m_defaultLayout = new QHBoxLayout;
    m_defaultLayout->addWidget(m_minimum);
    m_defaultLayout->addWidget(m_value, 1);
    m_defaultLayout->addWidget(m_maximum);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->setSpacing(2);
    layout->addWidget(m_slider);
    layout->addLayout(m_defaultLayout);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

    connect(m_slider, &QSlider::valueChanged, this, &ModelParameterSlider::sliderChanged);
    connect(m_slider, &QSlider::sliderPressed, this, &ModelParameterSlider::beginSliderMacro);
    connect(m_slider, &QSlider::sliderReleased, this, &ModelParameterSlider::endSliderMacro);
    if (m_controller) {
        connect(m_controller, &DocumentController::documentChanged, this, &ModelParameterSlider::refresh);
        connect(m_controller, &QObject::destroyed, this, &ModelParameterSlider::controllerDestroyed);
    }
    hide();
}

ModelParameterSlider::~ModelParameterSlider()
{
    endSliderMacro();
}

void ModelParameterSlider::selectParameter(EntityId id)
{
    m_id = id;
    loadParameter();
}

void ModelParameterSlider::setCompactMode(bool compact)
{
    if (m_compact == compact)
        return;
    m_compact = compact;
    QVBoxLayout *layout = qobject_cast<QVBoxLayout *>(this->layout());
    if (m_compact) {
        layout->removeItem(m_defaultLayout);
        layout->insertLayout(0, m_compactLayout);
        m_minimum->hide();
        m_value->hide();
        m_maximum->hide();
        m_name->show();
        m_compactValue->show();
    } else {
        layout->removeItem(m_compactLayout);
        layout->addLayout(m_defaultLayout);
        m_name->hide();
        m_compactValue->hide();
        m_minimum->show();
        m_value->show();
        m_maximum->show();
    }
    loadParameter();
}

void ModelParameterSlider::setReadOnly(bool readOnly)
{
    m_readOnly = readOnly;
    const bool available = m_controller && m_controller->document().isModelParameter(m_id)
        && m_controller->document().scalarLiteralTargetValue(m_id).has_value();
    m_slider->setEnabled(!m_readOnly && available);
}

void ModelParameterSlider::controllerDestroyed()
{
    m_id = 0;
    m_sliderMacro = false;
    hide();
}

void ModelParameterSlider::refresh(const ChangeNotification &notification)
{
    if (notification.documentReset) {
        m_id = 0;
        loadParameter();
        return;
    }
    if (notification.updated.contains(m_id) || notification.removed.contains(m_id))
        loadParameter();
}

void ModelParameterSlider::loadParameter()
{
    ++m_refreshCount;
    const auto *element = m_controller
        ? dynamic_cast<const ModelElement *>(m_controller->document().find(m_id)) : nullptr;
    const std::optional<double> parameterValue = element && m_controller->document().isModelParameter(m_id)
        ? m_controller->document().scalarLiteralTargetValue(m_id) : std::nullopt;
    if (element) {
        m_name->setText(fontMetrics().elidedText(element->displayName(), Qt::ElideRight, 160));
        m_name->setToolTip(element->displayName());
    }
    if (!parameterValue) {
        if (m_compact && element) {
            m_compactValue->setText(QStringLiteral("—"));
            m_slider->setEnabled(false);
            show();
        } else {
            hide();
        }
        return;
    }
    if (!m_slider->isSliderDown())
        m_range = element->parameterRange().value_or(defaultSimulationRange(*parameterValue));
    m_minimum->setText(displayNumber(m_range.minimum));
    m_maximum->setText(displayNumber(m_range.maximum));
    m_value->setText(displayNumber(*parameterValue));
    m_compactValue->setText(displayNumber(*parameterValue));
    m_compactValue->setToolTip(displayNumber(*parameterValue));
    updateSlider(*parameterValue);
    m_slider->setEnabled(!m_readOnly);
    show();
}

void ModelParameterSlider::sliderChanged(int position)
{
    if (m_updating || !m_controller || m_readOnly)
        return;
    const double raw = m_range.minimum + (m_range.maximum - m_range.minimum) * position / 10000.0;
    const double stepped = m_range.minimum + std::round((raw - m_range.minimum) / m_range.step) * m_range.step;
    const double value = std::clamp(stepped, m_range.minimum, m_range.maximum);
    m_updating = true;
    m_value->setText(displayNumber(value));
    m_compactValue->setText(displayNumber(value));
    m_updating = false;
    m_controller->setModelParameterValue(m_id, value);
}

void ModelParameterSlider::updateSlider(double value)
{
    if (m_slider->isSliderDown())
        return;
    const double fraction = m_range.maximum > m_range.minimum
        ? (value - m_range.minimum) / (m_range.maximum - m_range.minimum) : 0.0;
    const QSignalBlocker blocker(m_slider);
    m_slider->setValue(static_cast<int>(std::round(std::clamp(fraction, 0.0, 1.0) * 10000.0)));
}

void ModelParameterSlider::beginSliderMacro()
{
    if (m_sliderMacro || !m_controller || m_id == 0 || m_readOnly)
        return;
    m_controller->undoStack().beginMacro(tr("Adjust model parameter"));
    m_sliderMacro = true;
}

void ModelParameterSlider::endSliderMacro()
{
    if (!m_sliderMacro)
        return;
    if (m_controller)
        m_controller->undoStack().endMacro();
    m_sliderMacro = false;
}
