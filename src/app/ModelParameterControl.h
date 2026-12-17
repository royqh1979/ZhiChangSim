#pragma once

#include <core/Document.h>

#include <QWidget>

class ModelParameterControl : public QWidget
{
    Q_OBJECT

public:
    explicit ModelParameterControl(QWidget *parent = nullptr)
        : QWidget(parent)
    {
    }
    ~ModelParameterControl() override = default;

    virtual void selectParameter(qds::core::EntityId id) = 0;
    virtual void setCompactMode(bool compact) = 0;
    virtual void setReadOnly(bool readOnly) = 0;
    virtual qds::core::EntityId parameterId() const = 0;
    virtual int refreshCount() const = 0;
};
