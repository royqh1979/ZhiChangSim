#pragma once

#include "ModelParameterControl.h"

#include <core/ChangeSet.h>

#include <QPointer>

class DocumentController;
class QHBoxLayout;
class QLabel;
class QSlider;

class ModelParameterSlider : public ModelParameterControl
{
    Q_OBJECT

public:
    explicit ModelParameterSlider(DocumentController *controller, QWidget *parent = nullptr);
    ~ModelParameterSlider() override;
    void selectParameter(qds::core::EntityId id) override;
    void setCompactMode(bool compact) override;
    void setReadOnly(bool readOnly) override;
    qds::core::EntityId parameterId() const override { return m_id; }
    int refreshCount() const override { return m_refreshCount; }

private:
    void refresh(const qds::core::ChangeNotification &notification = {});
    void loadParameter();
    void sliderChanged(int position);
    void updateSlider(double value);
    void beginSliderMacro();
    void endSliderMacro();
    void controllerDestroyed();

    QPointer<DocumentController> m_controller;
    QSlider *m_slider;
    QLabel *m_name;
    QLabel *m_compactValue;
    QHBoxLayout *m_compactLayout;
    QHBoxLayout *m_defaultLayout;
    QLabel *m_minimum;
    QLabel *m_maximum;
    QLabel *m_value;
    qds::core::EntityId m_id = 0;
    qds::core::SimulationRange m_range;
    bool m_compact = false;
    bool m_readOnly = false;
    bool m_updating = false;
    bool m_sliderMacro = false;
    int m_refreshCount = 0;
};
