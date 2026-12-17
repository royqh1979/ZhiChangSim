#include "ModelParameterChoice.h"

#include "DocumentController.h"
#include "LookupChoicePresentation.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>

using namespace qds::core;

ModelParameterChoice::ModelParameterChoice(DocumentController *controller, QWidget *parent)
    : ModelParameterControl(parent)
    , m_controller(controller)
    , m_choice(new QComboBox(this))
    , m_name(new QLabel(this))
{
    setObjectName(QStringLiteral("modelParameterChoiceWidget"));
    m_choice->setObjectName(QStringLiteral("modelParameterChoice"));
    m_name->setObjectName(QStringLiteral("modelParameterName"));
    m_name->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_name->hide();
    m_choice->setEditable(false);
    m_choice->setCursor(Qt::PointingHandCursor);
    m_choice->setMinimumContentsLength(8);
    m_choice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->setSpacing(2);
    layout->addWidget(m_choice, 1);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

    connect(m_choice, QOverload<int>::of(&QComboBox::activated), this, &ModelParameterChoice::choiceActivated);
    if (m_controller) {
        connect(m_controller, &DocumentController::documentChanged, this, &ModelParameterChoice::refresh);
        connect(m_controller, &QObject::destroyed, this, &ModelParameterChoice::controllerDestroyed);
    }
    hide();
}

void ModelParameterChoice::selectParameter(EntityId id)
{
    m_id = id;
    loadParameter();
}

void ModelParameterChoice::setCompactMode(bool compact)
{
    if (m_compact == compact)
        return;
    m_compact = compact;
    auto *layout = qobject_cast<QHBoxLayout *>(this->layout());
    if (m_compact) {
        layout->insertWidget(0, m_name, 1);
        m_name->show();
    } else {
        layout->removeWidget(m_name);
        m_name->hide();
    }
    loadParameter();
}

void ModelParameterChoice::setReadOnly(bool readOnly)
{
    m_readOnly = readOnly;
    const auto *lookup = m_controller
        ? dynamic_cast<const Lookup *>(m_controller->document().find(m_id)) : nullptr;
    m_choice->setEnabled(!m_readOnly && lookup && lookup->isModelParameter());
}

void ModelParameterChoice::controllerDestroyed()
{
    m_id = 0;
    hide();
}

void ModelParameterChoice::refresh(const ChangeNotification &notification)
{
    if (notification.documentReset) {
        m_id = 0;
        loadParameter();
        return;
    }
    if (notification.updated.contains(m_id) || notification.removed.contains(m_id))
        loadParameter();
}

void ModelParameterChoice::loadParameter()
{
    ++m_refreshCount;
    const auto *lookup = m_controller
        ? dynamic_cast<const Lookup *>(m_controller->document().find(m_id)) : nullptr;
    if (lookup) {
        m_name->setText(fontMetrics().elidedText(lookup->displayName(), Qt::ElideRight, 160));
        m_name->setToolTip(lookup->displayName());
    }
    if (!lookup || (!lookup->isModelParameter() && !m_compact)) {
        hide();
        return;
    }

    const QSignalBlocker blocker(m_choice);
    m_choice->clear();
    if (!lookup->isModelParameter()) {
        m_choice->addItem(QStringLiteral("—"));
        m_choice->setEnabled(false);
        m_choice->setToolTip(QString());
        show();
        return;
    }

    const LookupAlternatives &alternatives = lookup->alternatives();
    for (const LookupAlternative &choice : alternatives.choices()) {
        const QString display = lookupChoiceDisplayText(alternatives, choice);
        m_choice->addItem(display, choice.choiceKey());
        const int index = m_choice->count() - 1;
        m_choice->setItemData(index, choice.displayName() + QStringLiteral("\n") + choice.choiceKey(),
            Qt::ToolTipRole);
    }
    const int current = m_choice->findData(alternatives.defaultChoiceKey());
    m_choice->setCurrentIndex(current);
    if (const LookupAlternative *choice = alternatives.defaultAlternative()) {
        m_choice->setToolTip(lookup->displayName() + QStringLiteral("\n") + choice->displayName()
            + QStringLiteral("\n") + choice->choiceKey());
    }
    m_choice->setEnabled(!m_readOnly);
    show();
}

void ModelParameterChoice::choiceActivated(int index)
{
    if (m_updating || m_readOnly || !m_controller || index < 0)
        return;
    const QString choiceKey = m_choice->itemData(index).toString();
    if (choiceKey.isEmpty())
        return;
    m_updating = true;
    m_controller->setModelParameterChoice(m_id, choiceKey);
    m_updating = false;
}
