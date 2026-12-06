#include "DefinitionEditorDialogs.h"

#include "DocumentController.h"
#include "EquationEditor.h"
#include "SeriesTable.h"

#include <io/MdlFile.h>

#include <QAbstractItemView>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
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

SeriesTable *definitionTable(QWidget *parent, const QString &name, const QStringList &headers)
{
    auto *table = new SeriesTable(parent);
    table->setObjectName(name);
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setRows({});
    return table;
}

QHBoxLayout *tableFileButtons(QWidget *dialog, SeriesTable *table)
{
    auto *layout = new QHBoxLayout;
    auto *save = new QPushButton(QObject::tr("Save..."), dialog);
    auto *load = new QPushButton(QObject::tr("Load..."), dialog);
    save->setObjectName(QStringLiteral("saveTableButton"));
    load->setObjectName(QStringLiteral("loadTableButton"));
    layout->addWidget(save);
    layout->addWidget(load);
    layout->addStretch(1);
    const QString filter = QObject::tr("Tab-separated values (*.tab *.tsv);;CSV files (*.csv);;All files (*)");
    QObject::connect(save, &QPushButton::clicked, dialog, [dialog, table, filter]() {
        const QString fileName = QFileDialog::getSaveFileName(dialog, QObject::tr("Save table"), QString(), filter);
        if (fileName.isEmpty())
            return;
        QString error;
        if (!table->saveFile(fileName, &error))
            QMessageBox::warning(dialog, QObject::tr("File error"), error);
    });
    QObject::connect(load, &QPushButton::clicked, dialog, [dialog, table, filter]() {
        const QString fileName = QFileDialog::getOpenFileName(dialog, QObject::tr("Load table"), QString(), filter);
        if (fileName.isEmpty())
            return;
        QString error;
        if (!table->loadFile(fileName, &error))
            QMessageBox::warning(dialog, QObject::tr("File error"), error);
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
    QVector<QStringList> points;
    for (int row = 0; row < x.size(); ++row)
        points.push_back({QString::number(x[row], 'g', 15), QString::number(y[row], 'g', 15)});
    m_points->setRows(points);

    auto *form = new QFormLayout;
    form->addRow(tr("Name"), m_name);
    form->addRow(tr("Kind"), m_kind);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_points, 1);
    layout->addLayout(tableFileButtons(this, m_points));
    layout->addWidget(dialogButtons(this));
    resize(520, 480);
}

void LookupEditorDialog::accept()
{
    if (!m_controller || !validName(m_controller, m_id, m_name->text(), this))
        return;
    const QVector<QStringList> points = m_points->rows();
    QVector<double> x;
    QVector<double> y;
    x.reserve(points.size());
    y.reserve(points.size());
    for (int row = 0; row < points.size(); ++row) {
        if (cell(m_points, row, 0).isEmpty() && cell(m_points, row, 1).isEmpty())
            continue;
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
    , m_filePath(new QLineEdit(this))
    , m_delimiter(new QComboBox(this))
    , m_timeAxis(new QLineEdit(this))
    , m_firstCell(new QLineEdit(this))
    , m_preview(new SeriesTable(this))
    , m_previewStatus(new QLabel(this))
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
        m_equation->setDocument(m_controller->document());
    }
    if (data) {
        const DataSeries &series = data->rawSeries();
        QVector<QStringList> points;
        for (int row = 0; row < series.size(); ++row) {
            QString value;
            if (const double *scalar = std::get_if<double>(&series.values()[row]))
                value = isMissingValue(*scalar) ? QStringLiteral(":NA:") : QString::number(*scalar, 'g', 15);
            else
                value = tr("<array>");
            points.push_back({QString::number(series.times()[row], 'g', 15), value});
        }
        m_points->setRows(points);
        for (int row = 0; row < series.size(); ++row) {
            if (std::holds_alternative<ArrayValue>(series.values()[row]))
                m_points->item(row, 1)->setFlags(m_points->item(row, 1)->flags() & ~Qt::ItemIsEditable);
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
    rawLayout->addLayout(tableFileButtons(this, m_points));

    auto *filePage = new QWidget(this);
    auto *fileLayout = new QVBoxLayout(filePage);
    m_filePath->setObjectName(QStringLiteral("dataFilePath"));
    m_delimiter->setObjectName(QStringLiteral("dataDelimiter"));
    m_timeAxis->setObjectName(QStringLiteral("dataTimeAxis"));
    m_firstCell->setObjectName(QStringLiteral("dataFirstCell"));
    m_preview->setObjectName(QStringLiteral("dataFilePreview"));
    m_preview->setAutomaticRowGrowth(false);
    m_preview->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_previewStatus->setObjectName(QStringLiteral("dataFilePreviewStatus"));
    m_previewStatus->setWordWrap(true);
    m_delimiter->addItem(tr("Automatic"), QString());
    m_delimiter->addItem(tr("TAB"), QStringLiteral("\t"));
    m_delimiter->addItem(tr("Comma"), QStringLiteral(","));
    m_delimiter->addItem(tr("Semicolon"), QStringLiteral(";"));
    m_timeAxis->setText(QStringLiteral("A"));
    m_firstCell->setText(QStringLiteral("B2"));
    auto *pathRow = new QHBoxLayout;
    pathRow->addWidget(m_filePath, 1);
    auto *browse = new QPushButton(tr("Browse..."), this);
    browse->setObjectName(QStringLiteral("browseDataFile"));
    pathRow->addWidget(browse);
    auto *fileForm = new QFormLayout;
    fileForm->addRow(tr("File path"), pathRow);
    fileForm->addRow(tr("Delimiter"), m_delimiter);
    fileForm->addRow(tr("Time row or column"), m_timeAxis);
    fileForm->addRow(tr("First data cell"), m_firstCell);
    fileLayout->addLayout(fileForm);
    fileLayout->addWidget(m_previewStatus);
    fileLayout->addWidget(m_preview, 1);
    auto *refreshPreview = new QPushButton(tr("Refresh preview"), this);
    refreshPreview->setObjectName(QStringLiteral("refreshDataPreview"));
    fileLayout->addWidget(refreshPreview);
    connect(browse, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(this, tr("Open data file"), QString(),
            tr("Delimited text (*.csv *.tab *.tsv *.txt);;All files (*)"));
        if (!path.isEmpty()) {
            m_filePath->setText(path);
            updateFilePreview();
        }
    });
    connect(refreshPreview, &QPushButton::clicked, this, &DataEditorDialog::updateFilePreview);

    m_tabs->addTab(formulaPage, tr("Derived equation"));
    m_tabs->addTab(rawPage, tr("Raw series"));
    m_tabs->addTab(filePage, tr("File"));
    int initialTab = data && data->equation().trimmed().isEmpty() ? 1 : 0;
    if (data) {
        const Formula formula = analyzeFormula(data->equation());
        if (const auto *call = formula.root() && formula.root()->kind() == FormulaNodeKind::Call
            ? static_cast<const CallNode *>(formula.root()) : nullptr) {
            if (call->nameKey() == QStringLiteral("get_direct_data") && call->argumentCount() == 4) {
                const auto *path = dynamic_cast<const StringLiteralNode *>(call->argument(0));
                const auto *delimiter = dynamic_cast<const StringLiteralNode *>(call->argument(1));
                const auto *axis = dynamic_cast<const StringLiteralNode *>(call->argument(2));
                const auto *cellNode = dynamic_cast<const StringLiteralNode *>(call->argument(3));
                if (path && delimiter && axis && cellNode) {
                    m_filePath->setText(path->value());
                    const int delimiterIndex = m_delimiter->findData(delimiter->value());
                    m_delimiter->setCurrentIndex(delimiterIndex >= 0 ? delimiterIndex : 0);
                    m_timeAxis->setText(axis->value());
                    m_firstCell->setText(cellNode->value());
                    initialTab = 2;
                }
            }
        }
    }
    m_tabs->setCurrentIndex(initialTab);
    updateFilePreview();
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_tabs, 1);
    layout->addWidget(dialogButtons(this));
    resize(560, 520);
}

QString DataEditorDialog::fileEquation() const
{
    QStringList arguments {m_filePath->text(), m_delimiter->currentData().toString(),
        m_timeAxis->text().trimmed(), m_firstCell->text().trimmed()};
    for (QString &argument : arguments) {
        argument.replace(QChar('\\'), QStringLiteral("\\\\"));
        argument.replace(QChar('\''), QStringLiteral("\\'"));
        argument = QChar('\'') + argument + QChar('\'');
    }
    return QStringLiteral("GET DIRECT DATA(%1)").arg(arguments.join(QChar(',')));
}

void DataEditorDialog::updateFilePreview()
{
    m_preview->setColumnCount(0);
    m_preview->setRowCount(0);
    m_previewStatus->clear();
    const QString path = m_filePath->text().trimmed();
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_previewStatus->setText(tr("Cannot read file: %1").arg(file.errorString()));
        return;
    }
    const QByteArray bytes = file.read(256 * 1024);
    bool truncated = false;
    QString error;
    if (!m_preview->setDelimitedText(QString::fromUtf8(bytes), m_delimiter->currentData().toString(),
            &error, 64, &truncated)) {
        m_previewStatus->setText(error);
        return;
    }
    if (truncated || !file.atEnd())
        m_previewStatus->setText(tr("Preview limited to the first 64 rows and 256 KiB."));
}

void DataEditorDialog::accept()
{
    if (!m_controller || !validName(m_controller, m_id, m_name->text(), this))
        return;
    const auto *data = dynamic_cast<const DataVariable *>(m_controller->document().find(m_id));
    const int sourceTab = m_tabs->currentIndex();
    const bool raw = sourceTab == 1;
    if (sourceTab == 2) {
        const QFileInfo file(m_filePath->text().trimmed());
        if (!file.isFile() || !file.isReadable() || m_timeAxis->text().trimmed().isEmpty() || m_firstCell->text().trimmed().isEmpty()) {
            QMessageBox::warning(this, tr("Invalid file source"),
                tr("Select a readable file and specify the time axis and first data cell."));
            return;
        }
    }
    if (raw && data && !data->dimensions().isEmpty()) {
        QMessageBox::warning(this, tr("Unsupported raw data"), tr("Array raw series cannot be edited in this table."));
        return;
    }
    DataSeries series;
    if (raw) {
        const QVector<QStringList> points = m_points->rows();
        QVector<double> times;
        QVector<Value> values;
        times.reserve(points.size());
        values.reserve(points.size());
        for (int row = 0; row < points.size(); ++row) {
            if (cell(m_points, row, 0).isEmpty() && cell(m_points, row, 1).isEmpty())
                continue;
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
    const QString equation = raw ? QString() : sourceTab == 2 ? fileEquation() : m_equation->text().trimmed();
    m_controller->undoStack().beginMacro(tr("Edit data"));
    m_controller->renameElement(m_id, m_name->text());
    m_controller->setDataDefinition(m_id, equation, static_cast<DataInterpolationMode>(m_mode->currentIndex()), series);
    m_controller->undoStack().endMacro();
    QDialog::accept();
}

QString macroDeclaration(const MacroDefinition &macro)
{
    QStringList parameters;
    for (const MacroParameter &parameter : macro.parameters()) {
        QString value = parameter.displayName();
        if (!parameter.defaultEquation().isEmpty())
            value += QStringLiteral(" = ") + parameter.defaultEquation();
        parameters.push_back(value);
    }
    QStringList outputs;
    for (const MacroOutput &output : macro.outputs())
        outputs.push_back(output.displayName());
    QString text = macro.displayName() + QChar('(') + parameters.join(QStringLiteral(", "));
    if (!outputs.isEmpty())
        text += QStringLiteral(" : ") + outputs.join(QStringLiteral(", "));
    return text + QChar(')');
}

QString macroBody(const MacroDefinition &macro)
{
    QString text;
    for (const MacroEquation &equation : macro.equations())
        text += equation.displayName() + QStringLiteral(" = ") + equation.formula().source() + QChar('\n');
    return text;
}

QString macroBodyRecords(const QString &body)
{
    QString result;
    const QStringList lines = body.split(QChar('\n'));
    for (const QString &line : lines) {
        if (!line.trimmed().isEmpty())
            result += line + QStringLiteral("~~|\n");
    }
    return result;
}

MacroEditorDialog::MacroEditorDialog(DocumentController *controller, const MacroSignature &signature, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_signature(signature)
    , m_header(new EquationEditor(this))
    , m_body(new EquationEditor(this))
{
    setObjectName(QStringLiteral("macroEditorDialog"));
    setWindowTitle(tr("Macro Editor"));
    m_header->setObjectName(QStringLiteral("macroHeader"));
    m_body->setObjectName(QStringLiteral("macroBody"));
    m_body->setLineNumbersVisible(true);
    m_body->setReturnInsertsNewline(true);
    const MacroDefinition *macro = m_controller
        ? m_controller->document().findMacroByNameKey(signature.nameKey, signature.parameterCount, signature.outputCount) : nullptr;
    m_header->setText(macro ? macroDeclaration(*macro) : QStringLiteral("Macro1()"));
    m_body->setText(macro ? macroBody(*macro) : QStringLiteral("Macro1 = 0\n"));
    if (m_controller) {
        QStringList words;
        for (const ModelElement &entry : m_controller->document().model().elements())
            words.push_back(entry.displayName());
        for (const MacroDefinition &entry : m_controller->document().macros())
            words.push_back(entry.displayName());
        for (EquationEditor *editor : {m_header, m_body}) {
            editor->setCompletionWords(words);
            editor->setDocument(m_controller->document());
        }
    }
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel(tr("Declaration"), this));
    layout->addWidget(m_header);
    layout->addWidget(new QLabel(tr("Equations"), this));
    layout->addWidget(m_body, 1);
    layout->addWidget(dialogButtons(this));
    resize(640, 480);
}

std::optional<MacroDefinitionData> MacroEditorDialog::data(QString *errorMessage) const
{
    Document document;
    QVector<ModelIssue> warnings;
    const QString source = QStringLiteral(":MACRO: %1\n%2:END OF MACRO:\n")
        .arg(m_header->text().trimmed(), macroBodyRecords(m_body->text()));
    if (!qds::io::MdlFile::importText(source, document, errorMessage, &warnings) || document.macros().size() != 1) {
        if (errorMessage && errorMessage->isEmpty())
            *errorMessage = tr("The text must contain exactly one complete macro definition.");
        return std::nullopt;
    }
    return document.macros().begin()->data();
}

void MacroEditorDialog::accept()
{
    if (!m_controller)
        return;
    QString error;
    const auto definition = data(&error);
    const bool valid = definition && (m_signature.nameKey.isEmpty()
        ? m_controller->defineMacro(*definition) : m_controller->setMacro(m_signature, *definition));
    if (!valid) {
        QMessageBox::warning(this, tr("Invalid macro"), error.isEmpty() ? tr("The macro definition is invalid.") : error);
        return;
    }
    QDialog::accept();
}
