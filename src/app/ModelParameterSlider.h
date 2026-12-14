#pragma once

#include <core/ChangeSet.h>
#include <core/Document.h>

#include <QPointer>
#include <QWidget>

class DocumentController;
class QHBoxLayout;
class QLabel;
class QSlider;

class ModelParameterSlider : public QWidget
{
    Q_OBJECT

public:
    explicit ModelParameterSlider(DocumentController *controller, QWidget *parent = nullptr);
    ~ModelParameterSlider() override;
    void selectParameter(qds::core::EntityId id);
    void setCompactMode(bool compact);
    void setReadOnly(bool readOnly);
    qds::core::EntityId parameterId() const { return m_id; }
    int refreshCount() const { return m_refreshCount; }

private:
    void refresh(const qds::core::ChangeNotification &notification = {});
    void loadParameter();
    void sliderChanged(int position);
    void updateSlider(double value);
    void beginSliderMacro();
    void endSliderMacro();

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
