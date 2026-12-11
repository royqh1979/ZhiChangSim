#pragma once

#include <QComboBox>

#include <optional>

class VariableComboBox : public QComboBox
{
    Q_OBJECT

public:
    explicit VariableComboBox(QWidget *parent = nullptr);

    std::optional<QString> selectedNameKey() const;
};
