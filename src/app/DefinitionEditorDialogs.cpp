#include "DefinitionEditorDialogs.h"

#include "DocumentController.h"
#include "EquationEditor.h"
#include "LookupChoicePresentation.h"
#include "NumericSpinBox.h"
#include "SeriesTable.h"

#include <io/MdlFile.h>
#include <core/Identifier.h>

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QTabWidget>
#include <QVBoxLayout>

#include <cmath>
#include <cstdlib>
#include <limits>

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

QString cell(const SeriesTable *table, int row, int column)
{
    const QTableWidgetItem *item = table->item(row, column);
    return item ? item->text().trimmed() : QString();
}

bool numberCell(const SeriesTable *table, int row, int column, double &value)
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

void configureEquation(EquationEditor *editor, DocumentController *controller)
{
    if (!controller)
        return;
    QStringList words;
    for (const ModelElement &entry : controller->document().model().elements())
        words.push_back(entry.displayName());
    for (const MacroDefinition &macro : controller->document().macros())
        words.push_back(macro.displayName());
    editor->setCompletionWords(words);
    editor->setDocument(controller->document());
}

QString typeName(ElementKind kind)
{
    switch (kind) {
    case ElementKind::Stock: return QObject::tr("Stock");
    case ElementKind::Flow: return QObject::tr("Flow");
    case ElementKind::Data: return QObject::tr("Data");
    case ElementKind::Lookup: return QObject::tr("Lookup");
    default: return QObject::tr("Aux");
    }
}

bool fileDataEquation(const QString &source)
{
    const Formula formula = analyzeFormula(source);
    const auto *call = formula.root() && formula.root()->kind() == FormulaNodeKind::Call
        ? static_cast<const CallNode *>(formula.root()) : nullptr;
    return call && call->nameKey() == QStringLiteral("get_direct_data");
}

QString nextLookupChoiceKey(const LookupAlternatives &alternatives)
{
    for (int serial = 1;; ++serial) {
        const QString key = QStringLiteral("choice-%1").arg(serial);
        if (!alternatives.find(key))
            return key;
    }
}

} // namespace

ModelElementEditorDialog::ModelElementEditorDialog(DocumentController *controller, EntityId id, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_id(id)
    , m_name(new QLineEdit(this))
    , m_type(new QComboBox(this))
    , m_editors(new QStackedWidget(this))
    , m_buttons(dialogButtons(this))
    , m_formulaTabs(new QTabWidget(this))
    , m_equation(new EquationEditor(this))
    , m_flows(new QLineEdit(this))
    , m_unit(new QLineEdit(this))
    , m_comment(new QLineEdit(this))
    , m_modelParameter(new QCheckBox(tr("Model parameter"), this))
    , m_boundaryEnabled(new QCheckBox(tr("Enabled"), this))
    , m_boundaryMinimumEnabled(new QCheckBox(tr("Minimum"), this))
    , m_boundaryMaximumEnabled(new QCheckBox(tr("Maximum"), this))
    , m_boundaryMinimum(new NumericSpinBox(this))
    , m_boundaryMaximum(new NumericSpinBox(this))
    , m_minimum(new NumericSpinBox(this))
    , m_maximum(new NumericSpinBox(this))
    , m_step(new NumericSpinBox(this))
    , m_dataMode(new QComboBox(this))
    , m_dataTabs(new QTabWidget(this))
    , m_dataEquation(new EquationEditor(this))
    , m_dataPoints(definitionTable(this, QStringLiteral("dataPoints"), {tr("Time"), tr("Value")}))
    , m_filePath(new QLineEdit(this))
    , m_delimiter(new QComboBox(this))
    , m_timeAxis(new QLineEdit(this))
    , m_firstCell(new QLineEdit(this))
    , m_preview(new SeriesTable(this))
    , m_previewStatus(new QLabel(this))
    , m_lookupAlternative(new QComboBox(this))
    , m_addLookupAlternative(new QPushButton(tr("Add..."), this))
    , m_renameLookupAlternative(new QPushButton(tr("Rename..."), this))
    , m_removeLookupAlternative(new QPushButton(tr("Remove"), this))
    , m_lookupDefaultChoice(new QCheckBox(this))
    , m_lookupKind(new QComboBox(this))
    , m_lookupPoints(definitionTable(this, QStringLiteral("lookupPoints"), {tr("X"), tr("Y")}))
{
    setObjectName(QStringLiteral("modelElementEditorDialog"));
    setWindowTitle(tr("Definition Editor"));
    m_name->setObjectName(QStringLiteral("nameEdit"));
    m_type->setObjectName(QStringLiteral("definitionType"));
    m_editors->setObjectName(QStringLiteral("definitionEditors"));
    m_editors->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_formulaTabs->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_formulaTabs->setObjectName(QStringLiteral("formulaTabs"));
    m_equation->setObjectName(QStringLiteral("equationEdit"));
    m_flows->setObjectName(QStringLiteral("flowsEdit"));
    m_unit->setObjectName(QStringLiteral("unitEdit"));
    m_comment->setObjectName(QStringLiteral("commentEdit"));
    m_modelParameter->setObjectName(QStringLiteral("modelParameter"));
    m_modelParameter->setToolTip(tr("Use this scalar literal as an adjustable input in Live, slider panels, sensitivity analysis, and Monte Carlo simulations."));
    m_boundaryEnabled->setObjectName(QStringLiteral("boundaryCheckEnabled"));
    m_boundaryEnabled->setToolTip(tr("Enable this element's Boundary Check when Assertion Checking is active."));
    m_boundaryMinimumEnabled->setObjectName(QStringLiteral("boundaryMinimumEnabled"));
    m_boundaryMinimumEnabled->setToolTip(tr("Require values to be greater than or equal to this minimum. Clear for negative infinity."));
    m_boundaryMaximumEnabled->setObjectName(QStringLiteral("boundaryMaximumEnabled"));
    m_boundaryMaximumEnabled->setToolTip(tr("Require values to be less than or equal to this maximum. Clear for positive infinity."));
    m_boundaryMinimum->setObjectName(QStringLiteral("boundaryMinimum"));
    m_boundaryMinimum->setToolTip(tr("Inclusive lower boundary. Stock and Flow defaults use zero."));
    m_boundaryMaximum->setObjectName(QStringLiteral("boundaryMaximum"));
    m_boundaryMaximum->setToolTip(tr("Inclusive upper boundary. Stock maximum must be nonnegative; Flow maximum must be positive."));
    m_dataMode->setObjectName(QStringLiteral("dataMode"));
    m_dataTabs->setObjectName(QStringLiteral("dataTabs"));
    m_dataEquation->setObjectName(QStringLiteral("dataEquation"));
    m_lookupAlternative->setObjectName(QStringLiteral("lookupAlternative"));
    m_addLookupAlternative->setObjectName(QStringLiteral("addLookupAlternative"));
    m_renameLookupAlternative->setObjectName(QStringLiteral("renameLookupAlternative"));
    m_removeLookupAlternative->setObjectName(QStringLiteral("removeLookupAlternative"));
    m_lookupDefaultChoice->setObjectName(QStringLiteral("lookupDefaultChoice"));
    m_lookupKind->setObjectName(QStringLiteral("lookupKind"));

    const ModelElement *model = m_controller ? dynamic_cast<const ModelElement *>(m_controller->document().find(id)) : nullptr;
    m_modelParameter->setChecked(model && model->isModelParameter());
    if (model)
        m_originalKind = model->kind();
    const bool switchable = m_originalKind == ElementKind::Variable || m_originalKind == ElementKind::Data
        || m_originalKind == ElementKind::Lookup;
    if (switchable) {
        for (const ElementKind kind : {ElementKind::Variable, ElementKind::Data, ElementKind::Lookup})
            m_type->addItem(typeName(kind), static_cast<int>(kind));
    } else {
        m_type->addItem(typeName(m_originalKind), static_cast<int>(m_originalKind));
        m_type->setEnabled(false);
    }
    m_type->setCurrentIndex(qMax(0, m_type->findData(static_cast<int>(m_originalKind))));
    m_name->setText(model ? model->displayName() : QString());

    const auto *stock = dynamic_cast<const Stock *>(model);
    QLabel *equationLabel = new QLabel(stock ? tr("Initial value") : tr("Equation"), this);
    equationLabel->setObjectName(QStringLiteral("equationLabel"));
    QLabel *flowsLabel = new QLabel(tr("Connected flows"), this);
    m_flows->setReadOnly(true);
    m_flows->setVisible(stock != nullptr);
    flowsLabel->setVisible(stock != nullptr);
    if (stock) {
        QStringList inflows;
        QStringList outflows;
        for (const ModelElement &entry : m_controller->document().model().elements()) {
            if (entry.kind() != ElementKind::Flow)
                continue;
            const auto &flow = static_cast<const Flow &>(entry);
            if (flow.endpoints().to == id)
                inflows.push_back(flow.displayName());
            if (flow.endpoints().from == id)
                outflows.push_back(flow.displayName());
        }
        m_flows->setText(tr("In: %1  Out: %2").arg(inflows.join(", "), outflows.join(", ")));
    }
    const QString initialFormula = stock ? stock->initialEquation() : model ? model->equation() : QString();
    m_equation->setText(initialFormula);
    m_dataEquation->setText(model ? model->equation() : QString());
    m_unit->setText(model ? model->unit() : QString());
    m_comment->setText(model ? model->comment() : QString());
    configureEquation(m_equation, m_controller);
    configureEquation(m_dataEquation, m_controller);

    auto *formulaForm = new QFormLayout;
    formulaForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    formulaForm->addRow(equationLabel, m_equation);
    formulaForm->addRow(flowsLabel, m_flows);
    formulaForm->addRow(tr("Unit"), m_unit);
    formulaForm->addRow(tr("Comment"), m_comment);
    auto *formulaPage = new QWidget(this);
    auto *formulaLayout = new QVBoxLayout(formulaPage);
    formulaLayout->addLayout(formulaForm, 1);
    m_formulaTabs->addTab(formulaPage, tr("Formula"));

    const BoundaryCheck initialBoundary = model && model->boundaryCheck() ? *model->boundaryCheck()
        : BoundaryCheck {m_originalKind == ElementKind::Stock || m_originalKind == ElementKind::Flow,
            0.0, std::numeric_limits<double>::infinity()};
    m_boundaryEnabled->setChecked(initialBoundary.enabled);
    m_boundaryMinimumEnabled->setChecked(std::isfinite(initialBoundary.minimum));
    m_boundaryMaximumEnabled->setChecked(std::isfinite(initialBoundary.maximum));
    for (NumericSpinBox *spin : {m_boundaryMinimum, m_boundaryMaximum}) {
        spin->setDecimals(12);
        spin->setRange(-1.0e12, 1.0e12);
    }
    m_boundaryMinimum->setValue(std::isfinite(initialBoundary.minimum) ? initialBoundary.minimum : 0.0);
    m_boundaryMaximum->setValue(std::isfinite(initialBoundary.maximum) ? initialBoundary.maximum : 100.0);
    auto *boundaryPage = new QWidget(this);
    boundaryPage->setObjectName(QStringLiteral("boundaryCheckTab"));
    auto *boundaryLayout = new QVBoxLayout(boundaryPage);
    boundaryLayout->addWidget(m_boundaryEnabled);
    auto *minimumRow = new QHBoxLayout;
    minimumRow->addWidget(m_boundaryMinimumEnabled);
    minimumRow->addWidget(m_boundaryMinimum, 1);
    auto *maximumRow = new QHBoxLayout;
    maximumRow->addWidget(m_boundaryMaximumEnabled);
    maximumRow->addWidget(m_boundaryMaximum, 1);
    boundaryLayout->addLayout(minimumRow);
    boundaryLayout->addLayout(maximumRow);
    boundaryLayout->addStretch(1);
    m_formulaTabs->addTab(boundaryPage, tr("Boundary Check"));

    const double currentValue = model ? numericLiteralValue(
        stock ? stock->initialFormula() : model->formula()).value_or(0.0) : 0.0;
    const double span = std::max(1.0, std::abs(currentValue));
    const SimulationRange range = model && model->parameterRange() ? *model->parameterRange()
        : SimulationRange {currentValue - span, currentValue + span, span / 100.0};
    for (NumericSpinBox *spin : {m_minimum, m_maximum, m_step}) {
        spin->setDecimals(12);
        spin->setRange(-1.0e12, 1.0e12);
    }
    m_step->setRange(1.0e-9, 1.0e12);
    m_minimum->setObjectName(QStringLiteral("rangeMinimum"));
    m_maximum->setObjectName(QStringLiteral("rangeMaximum"));
    m_step->setObjectName(QStringLiteral("rangeStep"));
    m_minimum->setValue(range.minimum);
    m_maximum->setValue(range.maximum);
    m_step->setValue(range.step);
    auto *rangePage = new QWidget(this);
    rangePage->setObjectName(QStringLiteral("parameterRangeTab"));
    auto *rangeForm = new QFormLayout(rangePage);
    rangeForm->addRow(tr("Minimum"), m_minimum);
    rangeForm->addRow(tr("Maximum"), m_maximum);
    rangeForm->addRow(tr("Step"), m_step);
    m_formulaTabs->addTab(rangePage, tr("Simulation range"));

    m_dataMode->addItem(tr("Interpolate"));
    m_dataMode->addItem(tr("Hold backward"));
    m_dataMode->addItem(tr("Look forward"));
    m_dataMode->addItem(tr("Raw"));
    const auto *data = dynamic_cast<const DataVariable *>(model);
    m_dataMode->setCurrentIndex(data ? static_cast<int>(data->interpolationMode()) : 0);
    auto *dataPage = new QWidget(this);
    dataPage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    auto *dataLayout = new QVBoxLayout(dataPage);
    auto *dataForm = new QFormLayout;
    dataForm->addRow(tr("Interpolation"), m_dataMode);
    dataLayout->addLayout(dataForm);
    dataLayout->addWidget(m_dataTabs, 1);

    auto *derivedPage = new QWidget(this);
    auto *derivedLayout = new QVBoxLayout(derivedPage);
    derivedLayout->addWidget(m_dataEquation);
    auto *rawPage = new QWidget(this);
    auto *rawLayout = new QVBoxLayout(rawPage);
    rawLayout->addWidget(m_dataPoints);
    rawLayout->addLayout(tableFileButtons(this, m_dataPoints));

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
    connect(refreshPreview, &QPushButton::clicked, this, &ModelElementEditorDialog::updateFilePreview);
    m_dataTabs->addTab(derivedPage, tr("Derived equation"));
    m_dataTabs->addTab(rawPage, tr("Raw series"));
    m_dataTabs->addTab(filePage, tr("File"));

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
        m_dataPoints->setRows(points);
        for (int row = 0; row < series.size(); ++row) {
            if (std::holds_alternative<ArrayValue>(series.values()[row]))
                m_dataPoints->item(row, 1)->setFlags(m_dataPoints->item(row, 1)->flags() & ~Qt::ItemIsEditable);
        }
    }
    int initialDataTab = data && data->equation().trimmed().isEmpty() ? 1 : 0;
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
                    initialDataTab = 2;
                }
            }
        }
    }
    m_dataTabs->setCurrentIndex(initialDataTab);

    m_lookupKind->addItem(tr("Continuous"));
    m_lookupKind->addItem(tr("Extrapolate"));
    m_lookupKind->addItem(tr("Discrete"));
    if (const auto *independent = dynamic_cast<const Lookup *>(model)) {
        m_lookupDraft = independent->alternatives();
    } else {
        const auto fallback = LookupDefinition::create({0.0, 1.0}, {0.0, 1.0}, LookupKind::Continuous);
        const LookupDefinition *initial = model && model->lookup() ? model->lookup() : &*fallback;
        m_lookupDraft = LookupAlternatives::create({
            LookupAlternative(QStringLiteral("default"), QStringLiteral("Default"), *initial)},
            QStringLiteral("default"));
    }
    if (!m_lookupDraft)
        std::abort();
    m_lookupChoiceKey = m_lookupDraft->defaultChoiceKey();

    auto *lookupPage = new QWidget(this);
    lookupPage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    auto *lookupLayout = new QVBoxLayout(lookupPage);
    auto *lookupForm = new QFormLayout;
    auto *alternativeRow = new QHBoxLayout;
    alternativeRow->addWidget(m_lookupAlternative, 1);
    alternativeRow->addWidget(m_addLookupAlternative);
    alternativeRow->addWidget(m_renameLookupAlternative);
    alternativeRow->addWidget(m_removeLookupAlternative);
    lookupForm->addRow(tr("Alternative"), alternativeRow);
    lookupForm->addRow(tr("Kind"), m_lookupKind);
    lookupForm->addRow(m_lookupDefaultChoice);
    lookupLayout->addLayout(lookupForm);
    lookupLayout->addWidget(m_lookupPoints, 1);
    lookupLayout->addLayout(tableFileButtons(this, m_lookupPoints));
    refreshLookupAlternatives(m_lookupChoiceKey);

    m_editors->addWidget(m_formulaTabs);
    m_editors->addWidget(dataPage);
    m_editors->addWidget(lookupPage);
    auto *commonForm = new QFormLayout;
    commonForm->addRow(tr("Name"), m_name);
    commonForm->addRow(tr("Type"), m_type);
    commonForm->addRow(m_modelParameter);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(commonForm);
    layout->addWidget(m_editors, 1);
    layout->addWidget(m_buttons);
    resize(600, 360);
    connect(m_type, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ModelElementEditorDialog::changeType);
    connect(m_modelParameter, &QCheckBox::toggled, this, &ModelElementEditorDialog::updateFormulaPageAvailability);
    connect(m_modelParameter, &QCheckBox::toggled, this, &ModelElementEditorDialog::updateLookupAlternativeControls);
    connect(m_lookupAlternative, QOverload<int>::of(&QComboBox::activated),
        this, &ModelElementEditorDialog::switchLookupAlternative);
    connect(m_addLookupAlternative, &QPushButton::clicked, this, &ModelElementEditorDialog::addLookupAlternative);
    connect(m_renameLookupAlternative, &QPushButton::clicked, this, &ModelElementEditorDialog::renameLookupAlternative);
    connect(m_removeLookupAlternative, &QPushButton::clicked, this, &ModelElementEditorDialog::removeLookupAlternative);
    connect(m_lookupDefaultChoice, &QCheckBox::toggled, this, &ModelElementEditorDialog::changeLookupDefaultChoice);
    connect(m_boundaryMinimumEnabled, &QCheckBox::toggled, this, &ModelElementEditorDialog::updateFormulaPageAvailability);
    connect(m_boundaryMaximumEnabled, &QCheckBox::toggled, this, &ModelElementEditorDialog::updateFormulaPageAvailability);
    connect(m_equation, &QPlainTextEdit::textChanged, this, [this]() {
        if (!m_syncingFormula && currentKind() == ElementKind::Variable) {
            m_syncingFormula = true;
            m_dataEquation->setText(m_equation->text());
            m_syncingFormula = false;
        }
        updateFormulaPageAvailability();
    });
    connect(m_dataEquation, &QPlainTextEdit::textChanged, this, [this]() {
        if (!m_syncingFormula && currentKind() == ElementKind::Data && m_dataTabs->currentIndex() == 0) {
            m_syncingFormula = true;
            m_equation->setText(m_dataEquation->text());
            m_syncingFormula = false;
        }
    });
    changeType(m_type->currentIndex());
    updateFilePreview();
}

ElementKind ModelElementEditorDialog::currentKind() const
{
    return static_cast<ElementKind>(m_type->currentData().toInt());
}

void ModelElementEditorDialog::changeType(int index)
{
    Q_UNUSED(index)
    switch (currentKind()) {
    case ElementKind::Data:
        m_editors->setCurrentIndex(1);
        break;
    case ElementKind::Lookup:
        m_editors->setCurrentIndex(2);
        break;
    default:
        m_editors->setCurrentIndex(0);
        break;
    }
    const QSize extra = layout()->minimumSize() - m_editors->minimumSizeHint();
    resize(size().expandedTo(m_editors->currentWidget()->minimumSizeHint() + extra));
    updateFormulaPageAvailability();
}

void ModelElementEditorDialog::updateFormulaPageAvailability()
{
    const ModelElement *model = m_controller
        ? dynamic_cast<const ModelElement *>(m_controller->document().find(m_id)) : nullptr;
    const ElementKind kind = currentKind();
    const bool supported = kind == ElementKind::Stock || kind == ElementKind::Variable || kind == ElementKind::Flow;
    const std::optional<double> literal = numericLiteralValue(analyzeFormula(m_equation->text()));
    const bool literalAvailable = supported && model && model->dimensions().isEmpty()
        && literal && std::isfinite(*literal);
    const bool parameter = m_modelParameter->isChecked();
    const bool boundaryAvailable = supported && (kind != ElementKind::Variable || !literalAvailable);
    m_modelParameter->setEnabled(!m_readOnly
        && (parameter || kind == ElementKind::Lookup || (supported && literalAvailable)));
    m_formulaTabs->setTabEnabled(1, boundaryAvailable);
    m_formulaTabs->setTabEnabled(2, literalAvailable && parameter);
    for (NumericSpinBox *spin : {m_minimum, m_maximum, m_step})
        spin->setEnabled(!m_readOnly && literalAvailable && parameter);
    for (QCheckBox *check : {m_boundaryEnabled, m_boundaryMinimumEnabled, m_boundaryMaximumEnabled})
        check->setEnabled(!m_readOnly && boundaryAvailable);
    m_boundaryMinimum->setEnabled(!m_readOnly && boundaryAvailable && m_boundaryMinimumEnabled->isChecked());
    m_boundaryMaximum->setEnabled(!m_readOnly && boundaryAvailable && m_boundaryMaximumEnabled->isChecked());
}

void ModelElementEditorDialog::setReadOnly(bool readOnly)
{
    m_readOnly = readOnly;
    m_name->setReadOnly(readOnly);
    m_equation->setReadOnly(readOnly);
    m_dataEquation->setReadOnly(readOnly);
    m_unit->setReadOnly(readOnly);
    m_comment->setReadOnly(readOnly);
    m_filePath->setReadOnly(readOnly);
    m_timeAxis->setReadOnly(readOnly);
    m_firstCell->setReadOnly(readOnly);
    m_type->setEnabled(!readOnly && (m_originalKind == ElementKind::Variable || m_originalKind == ElementKind::Data
        || m_originalKind == ElementKind::Lookup));
    m_dataMode->setEnabled(!readOnly);
    m_delimiter->setEnabled(!readOnly);
    m_lookupKind->setEnabled(!readOnly);
    for (SeriesTable *table : {m_dataPoints, m_lookupPoints}) {
        table->setEditTriggers(readOnly ? QAbstractItemView::NoEditTriggers
            : QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed);
    }
    for (QPushButton *button : findChildren<QPushButton *>()) {
        if (button->objectName() == QStringLiteral("loadTableButton")
            || button->objectName() == QStringLiteral("browseDataFile"))
            button->setEnabled(!readOnly);
    }
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(!readOnly);
    updateFormulaPageAvailability();
    updateLookupAlternativeControls();
}

QString ModelElementEditorDialog::fileEquation() const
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

void ModelElementEditorDialog::updateFilePreview()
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

bool ModelElementEditorDialog::storeLookupAlternative()
{
    if (!m_lookupDraft)
        return false;
    const LookupAlternative *current = m_lookupDraft->find(m_lookupChoiceKey);
    if (!current)
        return false;
    const QVector<QStringList> points = m_lookupPoints->rows();
    QVector<double> x;
    QVector<double> y;
    x.reserve(points.size());
    y.reserve(points.size());
    for (int row = 0; row < points.size(); ++row) {
        if (cell(m_lookupPoints, row, 0).isEmpty() && cell(m_lookupPoints, row, 1).isEmpty())
            continue;
        double xv = 0.0;
        double yv = 0.0;
        if (!numberCell(m_lookupPoints, row, 0, xv) || !numberCell(m_lookupPoints, row, 1, yv)) {
            QMessageBox::warning(this, tr("Invalid points"), tr("Every X and Y cell must contain a finite number."));
            return false;
        }
        x.push_back(xv);
        y.push_back(yv);
    }
    const LookupKind kind = m_lookupKind->currentIndex() == 1 ? LookupKind::Extrapolate
        : m_lookupKind->currentIndex() == 2 ? LookupKind::Discrete : LookupKind::Continuous;
    const auto definition = LookupDefinition::create(std::move(x), std::move(y), kind);
    if (!definition) {
        QMessageBox::warning(this, tr("Invalid points"), tr("The lookup points are invalid."));
        return false;
    }
    QVector<LookupAlternative> choices = m_lookupDraft->choices();
    for (LookupAlternative &choice : choices) {
        if (choice.choiceKey() == m_lookupChoiceKey) {
            choice = LookupAlternative(choice.choiceKey(), choice.displayName(), *definition);
            break;
        }
    }
    auto updated = LookupAlternatives::create(std::move(choices), m_lookupDraft->defaultChoiceKey());
    if (!updated)
        return false;
    m_lookupDraft = std::move(*updated);
    return true;
}

void ModelElementEditorDialog::refreshLookupAlternatives(const QString &choiceKey)
{
    if (!m_lookupDraft)
        return;
    m_updatingLookup = true;
    m_lookupAlternative->clear();
    for (const LookupAlternative &choice : m_lookupDraft->choices())
        m_lookupAlternative->addItem(lookupChoiceDisplayText(*m_lookupDraft, choice), choice.choiceKey());
    const QString selected = m_lookupDraft->find(choiceKey) ? choiceKey : m_lookupDraft->defaultChoiceKey();
    m_lookupChoiceKey = selected;
    m_lookupAlternative->setCurrentIndex(m_lookupAlternative->findData(selected));
    const LookupAlternative *choice = m_lookupDraft->find(selected);
    m_lookupKind->setCurrentIndex(choice->definition().kind() == LookupKind::Extrapolate ? 1
        : choice->definition().kind() == LookupKind::Discrete ? 2 : 0);
    QVector<QStringList> points;
    const QVector<double> &x = choice->definition().x();
    const QVector<double> &y = choice->definition().y();
    for (int row = 0; row < x.size(); ++row)
        points.push_back({QString::number(x[row], 'g', 15), QString::number(y[row], 'g', 15)});
    m_lookupPoints->setRows(points);
    m_lookupDefaultChoice->setChecked(selected == m_lookupDraft->defaultChoiceKey());
    m_updatingLookup = false;
    updateLookupAlternativeControls();
}

void ModelElementEditorDialog::switchLookupAlternative(int index)
{
    if (m_updatingLookup || !m_lookupDraft || index < 0)
        return;
    const QString next = m_lookupAlternative->itemData(index).toString();
    if (next == m_lookupChoiceKey)
        return;
    if (!storeLookupAlternative()) {
        m_updatingLookup = true;
        m_lookupAlternative->setCurrentIndex(m_lookupAlternative->findData(m_lookupChoiceKey));
        m_updatingLookup = false;
        return;
    }
    refreshLookupAlternatives(next);
}

void ModelElementEditorDialog::addLookupAlternative()
{
    if (!storeLookupAlternative())
        return;
    const LookupAlternative *current = m_lookupDraft->find(m_lookupChoiceKey);
    bool accepted = false;
    const QString name = QInputDialog::getText(this, tr("Add alternative"), tr("Alternative name:"),
        QLineEdit::Normal, current->displayName() + tr(" Copy"), &accepted).trimmed();
    if (!accepted)
        return;
    if (name.isEmpty()) {
        QMessageBox::warning(this, tr("Invalid alternative"), tr("The alternative name cannot be empty."));
        return;
    }
    const QString key = nextLookupChoiceKey(*m_lookupDraft);
    QVector<LookupAlternative> choices = m_lookupDraft->choices();
    choices.push_back(LookupAlternative(key, name, current->definition()));
    auto updated = LookupAlternatives::create(std::move(choices), m_lookupDraft->defaultChoiceKey());
    if (!updated)
        return;
    m_lookupDraft = std::move(*updated);
    refreshLookupAlternatives(key);
}

void ModelElementEditorDialog::renameLookupAlternative()
{
    if (!storeLookupAlternative())
        return;
    const LookupAlternative *current = m_lookupDraft->find(m_lookupChoiceKey);
    bool accepted = false;
    const QString name = QInputDialog::getText(this, tr("Rename alternative"), tr("Alternative name:"),
        QLineEdit::Normal, current->displayName(), &accepted).trimmed();
    if (!accepted)
        return;
    if (name.isEmpty()) {
        QMessageBox::warning(this, tr("Invalid alternative"), tr("The alternative name cannot be empty."));
        return;
    }
    QVector<LookupAlternative> choices = m_lookupDraft->choices();
    for (LookupAlternative &choice : choices) {
        if (choice.choiceKey() == m_lookupChoiceKey) {
            choice = LookupAlternative(choice.choiceKey(), name, choice.definition());
            break;
        }
    }
    auto updated = LookupAlternatives::create(std::move(choices), m_lookupDraft->defaultChoiceKey());
    if (!updated)
        return;
    m_lookupDraft = std::move(*updated);
    refreshLookupAlternatives(m_lookupChoiceKey);
}

void ModelElementEditorDialog::removeLookupAlternative()
{
    if (!m_lookupDraft || m_lookupDraft->choices().size() <= 1)
        return;
    if (m_lookupChoiceKey == m_lookupDraft->defaultChoiceKey()) {
        QMessageBox::warning(this, tr("Remove alternative"),
            tr("Select another Default or Current choice before removing this alternative."));
        return;
    }
    if (!storeLookupAlternative())
        return;
    QVector<LookupAlternative> choices;
    for (const LookupAlternative &choice : m_lookupDraft->choices()) {
        if (choice.choiceKey() != m_lookupChoiceKey)
            choices.push_back(choice);
    }
    auto updated = LookupAlternatives::create(std::move(choices), m_lookupDraft->defaultChoiceKey());
    if (!updated)
        return;
    m_lookupDraft = std::move(*updated);
    refreshLookupAlternatives(m_lookupDraft->defaultChoiceKey());
}

void ModelElementEditorDialog::changeLookupDefaultChoice(bool checked)
{
    if (!checked || m_updatingLookup || !m_lookupDraft)
        return;
    auto updated = m_lookupDraft->withDefaultChoice(m_lookupChoiceKey);
    if (!updated)
        return;
    m_lookupDraft = std::move(*updated);
    updateLookupAlternativeControls();
}

void ModelElementEditorDialog::updateLookupAlternativeControls()
{
    if (!m_lookupDraft)
        return;
    const bool current = m_lookupChoiceKey == m_lookupDraft->defaultChoiceKey();
    m_lookupDefaultChoice->setText(m_modelParameter->isChecked() ? tr("Current choice") : tr("Default choice"));
    m_lookupDefaultChoice->setEnabled(!m_readOnly && !current);
    m_addLookupAlternative->setEnabled(!m_readOnly);
    m_renameLookupAlternative->setEnabled(!m_readOnly);
    m_removeLookupAlternative->setEnabled(!m_readOnly && m_lookupDraft->choices().size() > 1);
}

bool ModelElementEditorDialog::discardsOriginalContent(const ElementSnapshot &target) const
{
    if (!m_controller)
        return false;
    const ModelElement *model = dynamic_cast<const ModelElement *>(m_controller->document().find(m_id));
    if (!model)
        return false;
    const ElementSnapshot original = *m_controller->document().capture(m_id);
    if (original.kind == target.kind)
        return false;
    if ((original.lookup || original.lookupAlternatives) && target.kind != ElementKind::Lookup)
        return true;
    if (!original.rawSeries.isEmpty() && target.kind != ElementKind::Data)
        return true;
    if (original.kind == ElementKind::Lookup)
        return false;
    if (original.kind == ElementKind::Variable && target.kind == ElementKind::Data
        && original.equation == target.equation && target.rawSeries.isEmpty())
        return false;
    if (original.kind == ElementKind::Data && target.kind == ElementKind::Variable
        && !fileDataEquation(original.equation) && original.equation == target.equation)
        return false;
    return !original.equation.trimmed().isEmpty();
}

void ModelElementEditorDialog::accept()
{
    if (m_readOnly) {
        QDialog::reject();
        return;
    }
    if (!m_controller || !validName(m_controller, m_id, m_name->text(), this))
        return;
    const ModelElement *model = dynamic_cast<const ModelElement *>(m_controller->document().find(m_id));
    if (!model)
        return;
    ElementSnapshot target = *m_controller->document().capture(m_id);
    target.displayName = m_name->text();
    target.kind = currentKind();
    target.unit = m_unit->text();
    target.comment = m_comment->text();
    target.modelParameter = m_modelParameter->isChecked();

    if (target.kind == ElementKind::Variable || target.kind == ElementKind::Stock || target.kind == ElementKind::Flow) {
        if (target.kind == ElementKind::Stock) {
            target.initialEquation = m_equation->text();
            target.equation.clear();
        } else {
            target.equation = m_equation->text();
        }
        if (target.kind != ElementKind::Variable || m_originalKind != target.kind) {
            target.lookup.reset();
            target.lookupAlternatives.reset();
            target.rawSeries = {};
            target.dataInterpolation = DataInterpolationMode::Interpolate;
        }
        const bool parameterKind = target.kind == ElementKind::Stock || target.kind == ElementKind::Variable
            || target.kind == ElementKind::Flow;
        const QString parameterSource = target.kind == ElementKind::Stock ? target.initialEquation : target.equation;
        const std::optional<double> literal = numericLiteralValue(analyzeFormula(parameterSource));
        if (target.modelParameter
            && (!parameterKind || !target.dimensions.isEmpty() || !literal || !std::isfinite(*literal))) {
            QMessageBox::warning(this, tr("Invalid model parameter"),
                tr("Model parameters must use a scalar numeric literal equation. Clear Model parameter first."));
            return;
        }
        if (target.modelParameter) {
            if (m_minimum->value() > m_maximum->value()) {
                QMessageBox::warning(this, tr("Invalid range"), tr("The minimum cannot exceed the maximum."));
                return;
            }
            target.parameterRange = SimulationRange {m_minimum->value(), m_maximum->value(), m_step->value()};
        } else {
            target.parameterRange.reset();
        }
        if (target.kind == ElementKind::Variable && literal) {
            target.boundaryCheck.reset();
        } else {
            const double minimum = m_boundaryMinimumEnabled->isChecked()
                ? m_boundaryMinimum->value() : -std::numeric_limits<double>::infinity();
            const double maximum = m_boundaryMaximumEnabled->isChecked()
                ? m_boundaryMaximum->value() : std::numeric_limits<double>::infinity();
            if (minimum >= maximum || (target.kind == ElementKind::Stock && maximum < 0.0)
                || (target.kind == ElementKind::Flow && maximum <= 0.0)) {
                QMessageBox::warning(this, tr("Invalid boundary"),
                    tr("The boundary is invalid. Require minimum < maximum, Stock maximum >= 0, and Flow maximum > 0."));
                return;
            }
            target.boundaryCheck = BoundaryCheck {m_boundaryEnabled->isChecked(), minimum, maximum};
        }
    } else if (target.kind == ElementKind::Lookup) {
        if (!storeLookupAlternative())
            return;
        target.lookupAlternatives = *m_lookupDraft;
        target.lookup.reset();
        target.equation.clear();
        target.rawSeries = {};
        target.dataInterpolation = DataInterpolationMode::Interpolate;
        target.parameterRange.reset();
        target.boundaryCheck.reset();
    } else {
        const int sourceTab = m_dataTabs->currentIndex();
        const bool raw = sourceTab == 1;
        if (sourceTab == 2) {
            const QFileInfo file(m_filePath->text().trimmed());
            if (!file.isFile() || !file.isReadable() || m_timeAxis->text().trimmed().isEmpty()
                || m_firstCell->text().trimmed().isEmpty()) {
                QMessageBox::warning(this, tr("Invalid file source"),
                    tr("Select a readable file and specify the time axis and first data cell."));
                return;
            }
        }
        if (raw && !model->dimensions().isEmpty()) {
            QMessageBox::warning(this, tr("Unsupported raw data"), tr("Array raw series cannot be edited in this table."));
            return;
        }
        DataSeries series;
        if (raw) {
            const QVector<QStringList> points = m_dataPoints->rows();
            QVector<double> times;
            QVector<Value> values;
            times.reserve(points.size());
            values.reserve(points.size());
            for (int row = 0; row < points.size(); ++row) {
                if (cell(m_dataPoints, row, 0).isEmpty() && cell(m_dataPoints, row, 1).isEmpty())
                    continue;
                double time = 0.0;
                if (!numberCell(m_dataPoints, row, 0, time)) {
                    QMessageBox::warning(this, tr("Invalid series"), tr("Every time cell must contain a finite number."));
                    return;
                }
                const QString text = cell(m_dataPoints, row, 1);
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
        target.equation = raw ? QString() : sourceTab == 2 ? fileEquation() : m_dataEquation->text().trimmed();
        target.rawSeries = series;
        target.dataInterpolation = static_cast<DataInterpolationMode>(m_dataMode->currentIndex());
        target.lookup.reset();
        target.lookupAlternatives.reset();
        target.parameterRange.reset();
        target.boundaryCheck.reset();
    }

    if (discardsOriginalContent(target)) {
        QMessageBox prompt(QMessageBox::Warning, tr("Discard original content?"),
            tr("The new type cannot preserve all original content. Switch and discard it?"), QMessageBox::NoButton, this);
        QPushButton *discard = prompt.addButton(tr("Switch and discard"), QMessageBox::AcceptRole);
        prompt.addButton(QMessageBox::Cancel);
        prompt.exec();
        if (prompt.clickedButton() != discard)
            return;
    }
    if (!m_controller->applyDefinition(target)) {
        QMessageBox::warning(this, tr("Invalid definition"), tr("The definition cannot be applied."));
        return;
    }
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
        configureEquation(m_header, m_controller);
        configureEquation(m_body, m_controller);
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

AssertionEditorDialog::AssertionEditorDialog(DocumentController *controller, const QString &nameKey, QWidget *parent)
    : QDialog(parent)
    , m_controller(controller)
    , m_nameKey(nameKey)
    , m_name(new QLineEdit(this))
    , m_enabled(new QCheckBox(tr("Enabled"), this))
    , m_precondition(new EquationEditor(this))
    , m_consequences(new QListWidget(this))
    , m_consequence(new EquationEditor(this))
    , m_addConsequence(new QPushButton(tr("Add"), this))
    , m_removeConsequence(new QPushButton(tr("Remove"), this))
    , m_buttons(dialogButtons(this))
{
    setObjectName(QStringLiteral("assertionEditorDialog"));
    setWindowTitle(tr("Assertion Editor"));
    m_name->setObjectName(QStringLiteral("assertionName"));
    m_enabled->setObjectName(QStringLiteral("assertionEnabled"));
    m_precondition->setObjectName(QStringLiteral("assertionPrecondition"));
    m_consequences->setObjectName(QStringLiteral("assertionConsequences"));
    m_consequence->setObjectName(QStringLiteral("assertionConsequenceEdit"));
    m_addConsequence->setObjectName(QStringLiteral("addConsequenceButton"));
    m_removeConsequence->setObjectName(QStringLiteral("removeConsequenceButton"));
    m_name->setToolTip(tr("Unique name within the assertion collection."));
    m_enabled->setToolTip(tr("Enable this assertion when Assertion Checking is active."));
    m_precondition->setToolTip(tr("Optional scalar condition. Leave empty to check all consequents at every integration point."));
    m_consequences->setToolTip(tr("All consequents must evaluate to nonzero when the precondition holds."));
    m_consequence->setToolTip(tr("Scalar expression that must be nonzero when the precondition holds."));
    m_addConsequence->setToolTip(tr("Add a consequent."));
    m_removeConsequence->setToolTip(tr("Remove the selected consequent. At least one consequent must remain."));

    const ConditionalAssertion *stored = m_controller ? m_controller->document().findAssertion(nameKey) : nullptr;
    const ConditionalAssertionData initial = stored ? stored->data() : ConditionalAssertionData {};
    m_name->setText(stored ? initial.displayName : QString());
    if (!stored && m_controller) {
        for (int suffix = 1; m_name->text().isEmpty(); ++suffix) {
            const QString candidate = tr("Assertion%1").arg(suffix);
            if (!m_controller->document().findAssertion(normalizeIdentifier(candidate)))
                m_name->setText(candidate);
        }
    }
    m_enabled->setChecked(initial.enabled);
    m_precondition->setText(initial.precondition);
    if (initial.consequences.isEmpty())
        m_consequences->addItem(QStringLiteral("1"));
    else {
        for (const QString &source : initial.consequences)
            m_consequences->addItem(source);
    }
    configureEquation(m_precondition, m_controller);
    configureEquation(m_consequence, m_controller);

    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    form->addRow(tr("Name"), m_name);
    form->addRow(m_enabled);
    layout->addLayout(form);
    layout->addWidget(new QLabel(tr("Precondition"), this));
    layout->addWidget(m_precondition);
    layout->addWidget(new QLabel(tr("Consequents"), this));
    layout->addWidget(m_consequences, 1);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_addConsequence);
    buttons->addWidget(m_removeConsequence);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    layout->addWidget(m_consequence);
    layout->addWidget(m_buttons);
    resize(600, 520);

    connect(m_consequences, &QListWidget::currentRowChanged, this, &AssertionEditorDialog::selectConsequence);
    connect(m_consequence, &QPlainTextEdit::textChanged, this, [this]() {
        if (m_syncingConsequence)
            return;
        if (QListWidgetItem *item = m_consequences->currentItem())
            item->setText(m_consequence->text());
    });
    connect(m_addConsequence, &QPushButton::clicked, this, [this]() {
        m_consequences->addItem(QStringLiteral("1"));
        m_consequences->setCurrentRow(m_consequences->count() - 1);
    });
    connect(m_removeConsequence, &QPushButton::clicked, this, [this]() {
        if (m_consequences->count() <= 1)
            return;
        delete m_consequences->takeItem(m_consequences->currentRow());
        m_consequences->setCurrentRow(qMax(0, m_consequences->currentRow()));
    });
    m_consequences->setCurrentRow(0);
}

ConditionalAssertionData AssertionEditorDialog::data() const
{
    ConditionalAssertionData result;
    result.displayName = m_name->text().trimmed();
    result.enabled = m_enabled->isChecked();
    result.precondition = m_precondition->text();
    for (int row = 0; row < m_consequences->count(); ++row)
        result.consequences.push_back(m_consequences->item(row)->text());
    return result;
}

void AssertionEditorDialog::selectConsequence(int row)
{
    m_syncingConsequence = true;
    m_consequence->setText(row >= 0 && m_consequences->item(row)
        ? m_consequences->item(row)->text() : QString());
    m_syncingConsequence = false;
    m_removeConsequence->setEnabled(m_consequences->count() > 1);
}

void AssertionEditorDialog::setReadOnly(bool readOnly)
{
    m_name->setReadOnly(readOnly);
    m_enabled->setDisabled(readOnly);
    m_precondition->setReadOnly(readOnly);
    m_consequences->setDisabled(readOnly);
    m_consequence->setReadOnly(readOnly);
    m_addConsequence->setDisabled(readOnly);
    m_removeConsequence->setDisabled(readOnly || m_consequences->count() <= 1);
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(!readOnly);
}

void AssertionEditorDialog::accept()
{
    if (!m_controller)
        return;
    const ConditionalAssertionData assertion = data();
    if (assertion.displayName.isEmpty() || assertion.consequences.isEmpty()
        || std::any_of(assertion.consequences.begin(), assertion.consequences.end(),
            [](const QString &source) { return source.trimmed().isEmpty(); })) {
        QMessageBox::warning(this, tr("Invalid assertion"),
            tr("Enter a name and at least one nonempty consequent."));
        return;
    }
    const bool applied = m_nameKey.isEmpty() ? m_controller->defineAssertion(assertion)
        : m_controller->setAssertion(m_nameKey, assertion);
    if (!applied) {
        QMessageBox::warning(this, tr("Invalid assertion"),
            tr("The assertion name is duplicate or the definition cannot be applied."));
        return;
    }
    QDialog::accept();
}
