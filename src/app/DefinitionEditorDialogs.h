#pragma once

#include <core/Document.h>

#include <QDialog>
#include <QPointer>

class DocumentController;
class EquationEditor;
class QComboBox;
class QLabel;
class QLineEdit;
class QTableWidget;
class SeriesTable;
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
    SeriesTable *m_points;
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
    SeriesTable *m_points;
    QLineEdit *m_filePath;
    QComboBox *m_delimiter;
    QLineEdit *m_timeAxis;
    QLineEdit *m_firstCell;
    SeriesTable *m_preview;
    QLabel *m_previewStatus;

    QString fileEquation() const;
    void updateFilePreview();
};

class MacroEditorDialog : public QDialog
{
    Q_OBJECT

public:
    MacroEditorDialog(DocumentController *controller, const qds::core::MacroSignature &signature, QWidget *parent = nullptr);
    void accept() override;
    std::optional<qds::core::MacroDefinitionData> data(QString *errorMessage = nullptr) const;

private:
    QPointer<DocumentController> m_controller;
    qds::core::MacroSignature m_signature;
    EquationEditor *m_header;
    EquationEditor *m_body;
};
