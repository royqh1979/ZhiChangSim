#pragma once

#include "ModelParameterControl.h"

#include <core/ChangeSet.h>

#include <QPointer>

class DocumentController;
class QComboBox;
class QLabel;

class ModelParameterChoice : public ModelParameterControl
{
    Q_OBJECT

public:
    explicit ModelParameterChoice(DocumentController *controller, QWidget *parent = nullptr);

    void selectParameter(qds::core::EntityId id) override;
    void setCompactMode(bool compact) override;
    void setReadOnly(bool readOnly) override;
    qds::core::EntityId parameterId() const override { return m_id; }
    int refreshCount() const override { return m_refreshCount; }

private:
    void refresh(const qds::core::ChangeNotification &notification = {});
    void loadParameter();
    void choiceActivated(int index);
    void controllerDestroyed();

    QPointer<DocumentController> m_controller;
    QComboBox *m_choice;
    QLabel *m_name;
    qds::core::EntityId m_id = 0;
    bool m_compact = false;
    bool m_readOnly = false;
    bool m_updating = false;
    int m_refreshCount = 0;
};
