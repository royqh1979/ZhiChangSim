#include "VariableComboBox.h"

#include <QCompleter>

VariableComboBox::VariableComboBox(QWidget *parent)
    : QComboBox(parent)
{
    setEditable(true);
    setInsertPolicy(QComboBox::NoInsert);
    completer()->setCompletionMode(QCompleter::PopupCompletion);
    completer()->setFilterMode(Qt::MatchContains);
    completer()->setCaseSensitivity(Qt::CaseInsensitive);
}

std::optional<QString> VariableComboBox::selectedNameKey() const
{
    if (currentIndex() >= 0 && currentData().isValid())
        return currentData().toString();
    const int exact = findText(currentText(), Qt::MatchExactly);
    if (exact >= 0)
        return itemData(exact).toString();
    return std::nullopt;
}
