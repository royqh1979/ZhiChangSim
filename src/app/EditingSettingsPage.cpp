#include "EditingSettingsPage.h"

#include "AppSettings.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

EditingSettingsPage::EditingSettingsPage(QWidget *parent)
    : SettingsPage(tr("Editing"), QIcon(QStringLiteral(":/icons/settings.svg")), parent)
    , m_canvasDeleteAction(new QComboBox(this))
{
    setObjectName(QStringLiteral("editingSettingsPage"));
    m_canvasDeleteAction->setObjectName(QStringLiteral("canvasDeleteAction"));
    m_canvasDeleteAction->setToolTip(tr("Action for Delete or Backspace on the canvas. Default: Ask every time. Removing from View deletes only the current projection; deleting from Model removes the element from every View."));
    m_canvasDeleteAction->addItem(tr("Ask every time"), QStringLiteral("ask"));
    m_canvasDeleteAction->addItem(tr("Always remove from View"), QStringLiteral("remove-from-view"));
    m_canvasDeleteAction->addItem(tr("Always delete from Model"), QStringLiteral("delete-from-model"));
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    form->addRow(tr("When pressing Delete on the canvas:"), m_canvasDeleteAction);
    layout->addLayout(form);
    auto *warning = new QLabel(tr("Deleting from the model removes the element from every view."), this);
    warning->setWordWrap(true);
    layout->addWidget(warning);
    layout->addStretch(1);
    connect(m_canvasDeleteAction, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SettingsPage::changed);
}

void EditingSettingsPage::load()
{
    QString value = QStringLiteral("ask");
    const CanvasDeleteAction action = loadCanvasDeleteAction();
    if (action == CanvasDeleteAction::RemoveFromView)
        value = QStringLiteral("remove-from-view");
    else if (action == CanvasDeleteAction::DeleteFromModel)
        value = QStringLiteral("delete-from-model");
    const int index = m_canvasDeleteAction->findData(value);
    m_canvasDeleteAction->setCurrentIndex(index >= 0 ? index : 0);
}

bool EditingSettingsPage::apply()
{
    const QString value = m_canvasDeleteAction->currentData().toString();
    CanvasDeleteAction action = CanvasDeleteAction::Ask;
    if (value == QStringLiteral("remove-from-view"))
        action = CanvasDeleteAction::RemoveFromView;
    else if (value == QStringLiteral("delete-from-model"))
        action = CanvasDeleteAction::DeleteFromModel;
    saveCanvasDeleteAction(action);
    return true;
}
