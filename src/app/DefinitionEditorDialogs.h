#pragma once

#include <core/Document.h>

#include <QDialog>
#include <QPointer>

class DocumentController;
class EquationEditor;
class QComboBox;
class QLineEdit;
class QTableWidget;
class QTabWidget;

class LookupEditorDialog : public QDialog
{
    Q_OBJECT

public:
    LookupEditorDialog(DocumentController *controller, qds::core::EntityId id, QWidget *parent = nullptr);
    void accept() override;

private:
    QPointer<DocumentController> m_controller;
    qds::core::EntityId m_id;
    QLineEdit *m_name;
    QComboBox *m_kind;
    QTableWidget *m_points;
};

class DataEditorDialog : public QDialog
{
    Q_OBJECT

public:
    DataEditorDialog(DocumentController *controller, qds::core::EntityId id, QWidget *parent = nullptr);
    void accept() override;

private:
    QPointer<DocumentController> m_controller;
    qds::core::EntityId m_id;
    QLineEdit *m_name;
    QComboBox *m_mode;
    QTabWidget *m_tabs;
    EquationEditor *m_equation;
    QTableWidget *m_points;
};

class MacroEditorDialog : public QDialog
{
    Q_OBJECT

public:
    MacroEditorDialog(DocumentController *controller, const qds::core::MacroSignature &signature, QWidget *parent = nullptr);
    void accept() override;
    qds::core::MacroDefinitionData data() const;

private:
    QPointer<DocumentController> m_controller;
    qds::core::MacroSignature m_signature;
    QLineEdit *m_name;
    QTableWidget *m_parameters;
    QTableWidget *m_outputs;
    QTableWidget *m_equations;
    QString m_previousName;
};
