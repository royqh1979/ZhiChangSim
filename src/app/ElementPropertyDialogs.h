#pragma once

#include <core/Document.h>

#include <QDialog>
#include <QPointer>

class DocumentController;
class QDoubleSpinBox;
class QFontComboBox;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;

class DisplayPropertiesDialog : public QDialog
{
    Q_OBJECT

public:
    DisplayPropertiesDialog(DocumentController *controller, qds::core::EntityId id, QWidget *parent = nullptr);
    void accept() override;

private:
    QPointer<DocumentController> m_controller;
    qds::core::EntityId m_id;
    qds::core::ElementKind m_kind = qds::core::ElementKind::Variable;
    QDoubleSpinBox *m_xPosition;
    QDoubleSpinBox *m_yPosition;
    QFontComboBox *m_fontCombo;
    QSpinBox *m_fontSize;
    QLineEdit *m_commentEdit;
    QPlainTextEdit *m_loopNameEdit;
};
