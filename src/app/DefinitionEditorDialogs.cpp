#include "DefinitionEditorDialogs.h"

#include "DocumentController.h"
#include "EquationEditor.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>

#include <cmath>

using namespace qds::core;

namespace {

QTableWidget *definitionTable(QWidget *parent, const QString &name, const QStringList &headers)
{
    auto *table = new QTableWidget(parent);
    table->setObjectName(name);
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    return table;
}

QHBoxLayout *tableButtons(QTableWidget *table, const QString &addText, const QString &removeText)
{
    auto *layout = new QHBoxLayout;
    auto *add = new QPushButton(addText, table);
    auto *remove = new QPushButton(removeText, table);
    add->setObjectName(QStringLiteral("addRow"));
    remove->setObjectName(QStringLiteral("removeRow"));
    layout->addWidget(add);
    layout->addWidget(remove);
    layout->addStretch(1);
    QObject::connect(add, &QPushButton::clicked, table, [table]() {
        const int row = table->rowCount();
        table->insertRow(row);
        for (int column = 0; column < table->columnCount(); ++column)
            table->setItem(row, column, new QTableWidgetItem(column == 0 ? QStringLiteral("0") : QStringLiteral("1")));
    });
    QObject::connect(remove, &QPushButton::clicked, table, [table]() {
        const int row = table->currentRow();
        if (row >= 0)
            table->removeRow(row);
    });
    return layout;
}

void setCell(QTableWidget *table, int row, int column, const QString &text)
{
    table->setItem(row, column, new QTableWidgetItem(text));
}

QString cell(const QTableWidget *table, int row, int column)
{
    const QTableWidgetItem *item = table->item(row, column);
    return item ? item->text().trimmed() : QString();
}

bool numberCell(const QTableWidget *table, int row, int column, double &value)
{
    bool valid = false;
    value = cell(table, row, column).toDouble(&valid);
    return valid && std::isfinite(value);
}

QDialogButtonBox *dialogButtons(QDialog *dialog)
{
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

bool validName(DocumentController *controller, EntityId id, const QString &name, QWidget *parent)
{
    if (controller->document().canRename(id, name))
        return true;
    QMessageBox::warning(parent, QObject::tr("Invalid name"), QObject::tr("The name cannot be empty or duplicate another variable."));
    return false;
}

} // namespace

LookupEditorDialog::LookupEditorDialog(DocumentController *controller, EntityId id, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_id(id)
    , m_name(new QLineEdit(this))
    , m_kind(new QComboBox(this))
    , m_points(definitionTable(this, QStringLiteral("lookupPoints"), {tr("X"), tr("Y")}))
{
    setObjectName(QStringLiteral("lookupEditorDialog"));
    setWindowTitle(tr("Lookup Editor"));
    m_name->setObjectName(QStringLiteral("nameEdit"));
    m_kind->setObjectName(QStringLiteral("lookupKind"));
    m_kind->addItem(tr("Continuous"));
    m_kind->addItem(tr("Extrapolate"));
    m_kind->addItem(tr("Discrete"));

    const auto *model = m_controller ? dynamic_cast<const ModelElement *>(m_controller->document().find(id)) : nullptr;
    m_name->setText(model ? model->displayName() : QString());
    LookupKind initialKind = LookupKind::Continuous;
    QVector<double> x {0.0, 1.0};
    QVector<double> y {0.0, 1.0};
    if (model && model->lookup()) {
        initialKind = model->lookup()->kind();
        x = model->lookup()->x();
        y = model->lookup()->y();
    }
    m_kind->setCurrentIndex(initialKind == LookupKind::Extrapolate ? 1 : initialKind == LookupKind::Discrete ? 2 : 0);
    m_points->setRowCount(x.size());
    for (int row = 0; row < x.size(); ++row) {
        setCell(m_points, row, 0, QString::number(x[row], 'g', 15));
        setCell(m_points, row, 1, QString::number(y[row], 'g', 15));
    }

    auto *form = new QFormLayout;
    form->addRow(tr("Name"), m_name);
    form->addRow(tr("Kind"), m_kind);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_points, 1);
    layout->addLayout(tableButtons(m_points, tr("Add point"), tr("Remove point")));
    layout->addWidget(dialogButtons(this));
    resize(520, 480);
}

void LookupEditorDialog::accept()
{
    if (!m_controller || !validName(m_controller, m_id, m_name->text(), this))
        return;
    QVector<double> x;
    QVector<double> y;
    x.reserve(m_points->rowCount());
    y.reserve(m_points->rowCount());
    for (int row = 0; row < m_points->rowCount(); ++row) {
        double xv = 0.0;
        double yv = 0.0;
        if (!numberCell(m_points, row, 0, xv) || !numberCell(m_points, row, 1, yv)) {
            QMessageBox::warning(this, tr("Invalid points"), tr("Every X and Y cell must contain a finite number."));
            return;
        }
        x.push_back(xv);
        y.push_back(yv);
    }
    const LookupKind kind = m_kind->currentIndex() == 1 ? LookupKind::Extrapolate
        : m_kind->currentIndex() == 2 ? LookupKind::Discrete : LookupKind::Continuous;
    const auto definition = LookupDefinition::create(std::move(x), std::move(y), kind);
    if (!definition) {
        QMessageBox::warning(this, tr("Invalid points"), tr("The lookup points are invalid."));
        return;
    }
    m_controller->undoStack().beginMacro(tr("Edit lookup"));
    m_controller->renameElement(m_id, m_name->text());
    m_controller->setLookup(m_id, *definition);
    m_controller->undoStack().endMacro();
    QDialog::accept();
}

DataEditorDialog::DataEditorDialog(DocumentController *controller, EntityId id, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_id(id)
    , m_name(new QLineEdit(this))
    , m_mode(new QComboBox(this))
    , m_tabs(new QTabWidget(this))
    , m_equation(new EquationEditor(this))
    , m_points(definitionTable(this, QStringLiteral("dataPoints"), {tr("Time"), tr("Value")}))
{
    setObjectName(QStringLiteral("dataEditorDialog"));
    setWindowTitle(tr("Data Editor"));
    m_name->setObjectName(QStringLiteral("nameEdit"));
    m_mode->setObjectName(QStringLiteral("dataMode"));
    m_tabs->setObjectName(QStringLiteral("dataTabs"));
    m_equation->setObjectName(QStringLiteral("dataEquation"));
    m_mode->addItem(tr("Interpolate"));
    m_mode->addItem(tr("Hold backward"));
    m_mode->addItem(tr("Look forward"));
    m_mode->addItem(tr("Raw"));

    const auto *data = m_controller ? dynamic_cast<const DataVariable *>(m_controller->document().find(id)) : nullptr;
    m_name->setText(data ? data->displayName() : QString());
    m_mode->setCurrentIndex(data ? static_cast<int>(data->interpolationMode()) : 0);
    m_equation->setText(data ? data->equation() : QString());
    if (m_controller) {
        QStringList words;
        for (const ModelElement &entry : m_controller->document().model().elements())
            words.push_back(entry.displayName());
        for (const MacroDefinition &macro : m_controller->document().macros())
            words.push_back(macro.displayName());
        m_equation->setCompletionWords(words);
    }
    if (data) {
        const DataSeries &series = data->rawSeries();
        m_points->setRowCount(series.size());
        for (int row = 0; row < series.size(); ++row) {
            setCell(m_points, row, 0, QString::number(series.times()[row], 'g', 15));
            if (const double *value = std::get_if<double>(&series.values()[row])) {
                setCell(m_points, row, 1, isMissingValue(*value) ? QStringLiteral(":NA:") : QString::number(*value, 'g', 15));
            } else {
                setCell(m_points, row, 1, tr("<array>"));
                m_points->item(row, 1)->setFlags(m_points->item(row, 1)->flags() & ~Qt::ItemIsEditable);
            }
        }
    }

    auto *form = new QFormLayout;
    form->addRow(tr("Name"), m_name);
    form->addRow(tr("Interpolation"), m_mode);
    auto *formulaPage = new QWidget(this);
    auto *formulaLayout = new QVBoxLayout(formulaPage);
    formulaLayout->addWidget(m_equation);
    auto *rawPage = new QWidget(this);
    auto *rawLayout = new QVBoxLayout(rawPage);
    rawLayout->addWidget(m_points);
    rawLayout->addLayout(tableButtons(m_points, tr("Add point"), tr("Remove point")));
    m_tabs->addTab(formulaPage, tr("Derived equation"));
    m_tabs->addTab(rawPage, tr("Raw series"));
    m_tabs->setCurrentIndex(data && data->equation().trimmed().isEmpty() ? 1 : 0);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_tabs, 1);
    layout->addWidget(dialogButtons(this));
    resize(560, 520);
}

void DataEditorDialog::accept()
{
    if (!m_controller || !validName(m_controller, m_id, m_name->text(), this))
        return;
    const auto *data = dynamic_cast<const DataVariable *>(m_controller->document().find(m_id));
    const bool raw = m_tabs->currentIndex() == 1;
    if (raw && data && !data->dimensions().isEmpty()) {
        QMessageBox::warning(this, tr("Unsupported raw data"), tr("Array raw series cannot be edited in this table."));
        return;
    }
    DataSeries series;
    if (raw) {
        QVector<double> times;
        QVector<Value> values;
        times.reserve(m_points->rowCount());
        values.reserve(m_points->rowCount());
        for (int row = 0; row < m_points->rowCount(); ++row) {
            double time = 0.0;
            if (!numberCell(m_points, row, 0, time)) {
                QMessageBox::warning(this, tr("Invalid series"), tr("Every time cell must contain a finite number."));
                return;
            }
            const QString text = cell(m_points, row, 1);
            if (text.compare(QStringLiteral(":NA:"), Qt::CaseInsensitive) == 0) {
                values.push_back(missingValue());
            } else {
                bool valid = false;
                const double value = text.toDouble(&valid);
                if (!valid || !std::isfinite(value)) {
                    QMessageBox::warning(this, tr("Invalid series"), tr("Every value must be finite or :NA:."));
                    return;
                }
                values.push_back(value);
            }
            times.push_back(time);
        }
        const auto created = DataSeries::create(std::move(times), std::move(values));
        if (!created) {
            QMessageBox::warning(this, tr("Invalid series"), tr("The raw series is invalid."));
            return;
        }
        series = *created;
    }
    const QString equation = raw ? QString() : m_equation->text().trimmed();
    m_controller->undoStack().beginMacro(tr("Edit data"));
    m_controller->renameElement(m_id, m_name->text());
    m_controller->setDataDefinition(m_id, equation, static_cast<DataInterpolationMode>(m_mode->currentIndex()), series);
    m_controller->undoStack().endMacro();
    QDialog::accept();
}

MacroEditorDialog::MacroEditorDialog(DocumentController *controller, const MacroSignature &signature, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_signature(signature)
    , m_name(new QLineEdit(this))
    , m_parameters(definitionTable(this, QStringLiteral("macroParameters"), {tr("Parameter"), tr("Default")}))
    , m_outputs(definitionTable(this, QStringLiteral("macroOutputs"), {tr("Output")}))
    , m_equations(definitionTable(this, QStringLiteral("macroEquations"), {tr("Target"), tr("Equation")}))
{
    setObjectName(QStringLiteral("macroEditorDialog"));
    setWindowTitle(tr("Macro Editor"));
    m_name->setObjectName(QStringLiteral("nameEdit"));
    const MacroDefinition *macro = m_controller
        ? m_controller->document().findMacro(signature.nameKey, signature.parameterCount, signature.outputCount) : nullptr;
    m_name->setText(macro ? macro->displayName() : QStringLiteral("Macro1"));
    if (macro) {
        m_parameters->setRowCount(macro->parameters().size());
        for (int row = 0; row < m_parameters->rowCount(); ++row) {
            setCell(m_parameters, row, 0, macro->parameters()[row].displayName());
            setCell(m_parameters, row, 1, macro->parameters()[row].defaultEquation());
        }
        m_outputs->setRowCount(macro->outputs().size());
        for (int row = 0; row < m_outputs->rowCount(); ++row)
            setCell(m_outputs, row, 0, macro->outputs()[row].displayName());
        m_equations->setRowCount(macro->equations().size());
        for (int row = 0; row < m_equations->rowCount(); ++row) {
            setCell(m_equations, row, 0, macro->equations()[row].displayName());
            setCell(m_equations, row, 1, macro->equations()[row].formula().source());
        }
    } else {
        m_equations->setRowCount(1);
        setCell(m_equations, 0, 0, m_name->text());
        setCell(m_equations, 0, 1, QStringLiteral("0"));
    }

    m_previousName = m_name->text();
    connect(m_name, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (cell(m_equations, 0, 0) == m_previousName)
            setCell(m_equations, 0, 0, text);
        m_previousName = text;
    });

    auto *form = new QFormLayout;
    form->addRow(tr("Name"), m_name);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(new QLabel(tr("Parameters"), this));
    layout->addWidget(m_parameters, 1);
    layout->addLayout(tableButtons(m_parameters, tr("Add parameter"), tr("Remove parameter")));
    layout->addWidget(new QLabel(tr("Outputs"), this));
    layout->addWidget(m_outputs, 1);
    layout->addLayout(tableButtons(m_outputs, tr("Add output"), tr("Remove output")));
    layout->addWidget(new QLabel(tr("Equations"), this));
    layout->addWidget(m_equations, 1);
    layout->addLayout(tableButtons(m_equations, tr("Add equation"), tr("Remove equation")));
    layout->addWidget(dialogButtons(this));
    resize(640, 600);
}

MacroDefinitionData MacroEditorDialog::data() const
{
    MacroDefinitionData data;
    data.displayName = m_name->text();
    for (int row = 0; row < m_parameters->rowCount(); ++row)
        data.parameters.push_back({cell(m_parameters, row, 0), cell(m_parameters, row, 1)});
    for (int row = 0; row < m_outputs->rowCount(); ++row)
        data.outputs.push_back({cell(m_outputs, row, 0)});
    for (int row = 0; row < m_equations->rowCount(); ++row)
        data.equations.push_back({cell(m_equations, row, 0), cell(m_equations, row, 1)});
    return data;
}

void MacroEditorDialog::accept()
{
    if (!m_controller)
        return;
    const MacroDefinitionData definition = data();
    const bool valid = m_signature.nameKey.isEmpty()
        ? m_controller->defineMacro(definition) : m_controller->setMacro(m_signature, definition);
    if (!valid) {
        QMessageBox::warning(this, tr("Invalid macro"), tr("The macro definition is invalid."));
        return;
    }
    QDialog::accept();
}
