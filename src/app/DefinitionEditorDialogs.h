#pragma once

#include <core/Document.h>

#include <QDialog>
#include <QPointer>

class DocumentController;
class EquationEditor;
class NumericSpinBox;
class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class SeriesTable;
class QStackedWidget;
class QTabWidget;

class ModelElementEditorDialog : public QDialog
{
    Q_OBJECT

public:
    ModelElementEditorDialog(DocumentController *controller, qds::core::EntityId id, QWidget *parent = nullptr);
    void setReadOnly(bool readOnly);
    void accept() override;

private:
    qds::core::ElementKind currentKind() const;
    void changeType(int index);
    void updateFormulaPageAvailability();
    QString fileEquation() const;
    void updateFilePreview();
    bool storeLookupAlternative();
    void refreshLookupAlternatives(const QString &choiceKey);
    void switchLookupAlternative(int index);
    void addLookupAlternative();
    void renameLookupAlternative();
    void removeLookupAlternative();
    void changeLookupDefaultChoice(bool checked);
    void updateLookupAlternativeControls();
    bool discardsOriginalContent(const qds::core::ElementSnapshot &target) const;

    QPointer<DocumentController> m_controller;
    qds::core::EntityId m_id;
    qds::core::ElementKind m_originalKind = qds::core::ElementKind::Variable;
    QLineEdit *m_name;
    QComboBox *m_type;
    QStackedWidget *m_editors;
    QDialogButtonBox *m_buttons;

    QTabWidget *m_formulaTabs;
    EquationEditor *m_equation;
    QLineEdit *m_flows;
    QLineEdit *m_unit;
    QLineEdit *m_comment;
    QCheckBox *m_modelParameter;
    QCheckBox *m_boundaryEnabled;
    QCheckBox *m_boundaryMinimumEnabled;
    QCheckBox *m_boundaryMaximumEnabled;
    NumericSpinBox *m_boundaryMinimum;
    NumericSpinBox *m_boundaryMaximum;
    NumericSpinBox *m_minimum;
    NumericSpinBox *m_maximum;
    NumericSpinBox *m_step;

    QComboBox *m_dataMode;
    QTabWidget *m_dataTabs;
    EquationEditor *m_dataEquation;
    SeriesTable *m_dataPoints;
    QLineEdit *m_filePath;
    QComboBox *m_delimiter;
    QLineEdit *m_timeAxis;
    QLineEdit *m_firstCell;
    SeriesTable *m_preview;
    QLabel *m_previewStatus;

    QComboBox *m_lookupAlternative;
    QPushButton *m_addLookupAlternative;
    QPushButton *m_renameLookupAlternative;
    QPushButton *m_removeLookupAlternative;
    QCheckBox *m_lookupDefaultChoice;
    QComboBox *m_lookupKind;
    SeriesTable *m_lookupPoints;
    std::optional<qds::core::LookupAlternatives> m_lookupDraft;
    QString m_lookupChoiceKey;
    bool m_updatingLookup = false;
    bool m_readOnly = false;
    bool m_syncingFormula = false;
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

class AssertionEditorDialog : public QDialog
{
    Q_OBJECT

public:
    AssertionEditorDialog(DocumentController *controller, const QString &nameKey, QWidget *parent = nullptr);
    void setReadOnly(bool readOnly);
    void accept() override;

private:
    qds::core::ConditionalAssertionData data() const;
    void selectConsequence(int row);

    QPointer<DocumentController> m_controller;
    QString m_nameKey;
    QLineEdit *m_name;
    QCheckBox *m_enabled;
    EquationEditor *m_precondition;
    QListWidget *m_consequences;
    EquationEditor *m_consequence;
    QPushButton *m_addConsequence;
    QPushButton *m_removeConsequence;
    QDialogButtonBox *m_buttons;
    bool m_syncingConsequence = false;
};
