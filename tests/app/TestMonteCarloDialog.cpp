#include "DocumentController.h"
#include "MainWindow.h"
#include "MonteCarloDialog.h"
#include "MonteCarloPlotWidget.h"
#include "NumericSpinBox.h"
#include "ParameterDistributionEditor.h"
#include "SimulationController.h"
#include "SeriesTable.h"

#include <QAction>
#include <QApplication>
#include <QAreaSeries>
#include <QBoxPlotSeries>
#include <QBoxSet>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QHeaderView>
#include <QFileDialog>
#include <QGraphicsTextItem>
#include <QLineSeries>
#include <QListView>
#include <QMessageBox>
#include <QPushButton>
#include <QLabel>
#include <QLayout>
#include <QTimer>
#include <QProgressBar>
#include <QProgressDialog>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <QValueAxis>
#include <QtTest>

#include <cmath>

using namespace qds::core;
using namespace QtCharts;

namespace {

void createModel(DocumentController &document)
{
    const EntityId rate = document.createVariable(ElementKind::Variable, QPointF());
    document.renameElement(rate, "rate");
    document.setEquation(rate, "2");
    QVERIFY(document.setModelParameter(rate, true));
    const EntityId output = document.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document.renameElement(output, "output");
    document.setEquation(output, "rate");
    const EntityId doubled = document.createVariable(ElementKind::Variable, QPointF(400.0, 0.0));
    document.renameElement(doubled, "doubled");
    document.setEquation(doubled, "rate * 2");
    document.setSimulationSettings({0.0, 2.0, 1.0, 1.0});
}

void setDistributionParameters(ParameterDistributionEditor *editor, const QVector<double> &values, bool accept = true)
{
    auto *button = editor->findChild<QToolButton *>(QStringLiteral("editDistributionParameters"));
    QVERIFY(button);
    QTimer::singleShot(0, editor, [values, accept]() {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        for (int index = 0; index < values.size(); ++index) {
            auto *field = dialog->findChild<NumericSpinBox *>(QStringLiteral("distributionParameter%1").arg(index));
            QVERIFY(field);
            field->setValue(values[index]);
        }
        if (accept)
            dialog->accept();
        else
            dialog->reject();
    });
    button->click();
}

class TestMonteCarloDialog : public QObject
{
    Q_OBJECT

private slots:
    void configurationAndResults();
    void zeroParameterInternalRandom();
    void lookupParameterIsNotNumericDistribution();
    void lookupChoiceConfiguration();
    void parameterDialogAcceptAndCancel();
    void tableDistributionSources();
    void plotLabelsAndAxisRanges();
    void multipleTargetsAndHistogramBins();
    void exportResults();
    void settingsUndoAndRoundTrip();
    void wfinvDistributionEditDoesNotRun();
    void wfinvProductionHistogram();
    void invalidDistributionAndRepeatedRun();
    void invalidParameterConfiguration();
    void mixedParameterConfiguration();
    void emptyTargetValidation();
    void cancelDuringRun();
    void controllerDestructionDuringRun();
};

void TestMonteCarloDialog::configurationAndResults()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    createModel(*document);
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    QVERIFY(dialog && dialog->isVisible());
    QVERIFY(dialog->isModal());
    auto *sampleCount = dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"));
    auto *parameters = dialog->findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    auto *target = dialog->findChild<QComboBox *>(QStringLiteral("monteCarloTarget"));
    auto *pages = dialog->findChild<QTabWidget *>(QStringLiteral("monteCarloPages"));
    QVERIFY(sampleCount && parameters && target && pages);
    QCOMPARE(dialog->size(), QSize(760, 520));
    QCOMPARE(pages->count(), 2);
    QCOMPARE(pages->tabText(0), QStringLiteral("Parameters"));
    QCOMPARE(pages->tabText(1), QStringLiteral("Results"));
    for (int page = 0; page < 2; ++page) {
        QCOMPARE(pages->widget(page)->layout()->contentsMargins(), QMargins(6, 6, 6, 6));
        QCOMPARE(pages->widget(page)->layout()->spacing(), 6);
    }
    auto *exportButton = dialog->findChild<QPushButton *>(QStringLiteral("monteCarloExport"));
    QVERIFY(exportButton);
    QCOMPARE(exportButton->parentWidget(), pages->widget(1));
    for (int column = 0; column < 3; ++column)
        QCOMPARE(parameters->horizontalHeader()->sectionResizeMode(column), QHeaderView::Interactive);
    QVERIFY(parameters->horizontalHeader()->stretchLastSection());
    QCOMPARE(dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->text(), QStringLiteral("Start Simulation"));
    QVERIFY(!dialog->findChild<QPushButton *>(QStringLiteral("monteCarloCancel")));
    QCOMPARE(sampleCount->value(), 10000);
    QCOMPARE(parameters->rowCount(), 1);
    QVERIFY(parameters->cellWidget(0, 1));
    QVERIFY(parameters->cellWidget(0, 2));
    QCOMPARE(target->count(), 3);

    sampleCount->setValue(10);
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QVERIFY(!dialog->findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress")));
    QCOMPARE(pages->currentIndex(), 1);
    auto *summary = dialog->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"));
    QVERIFY(summary);
    QCOMPARE(summary->rowCount(), 11);
    QCOMPARE(summary->item(0, 1)->text(), QStringLiteral("10"));
    QCOMPARE(summary->item(1, 1)->text(), QStringLiteral("2"));
    QCOMPARE(summary->item(6, 1)->text(), QStringLiteral("2"));
    auto *histogram = dialog->findChild<MonteCarloPlotWidget *>(QStringLiteral("monteCarloHistogram"));
    auto *area = qobject_cast<QAreaSeries *>(histogram->chart()->series().front());
    QVERIFY(area);
    QCOMPARE(area->upperSeries()->count(), 2);
    QCOMPARE(area->upperSeries()->at(0).y(), 10.0);
    auto *box = dialog->findChild<MonteCarloPlotWidget *>(QStringLiteral("monteCarloBoxPlot"));
    const auto *boxSet = qobject_cast<QBoxPlotSeries *>(box->chart()->series().front())->boxSets().front();
    QCOMPARE(boxSet->at(QBoxSet::Median), 2.0);
    QCOMPARE(boxSet->at(QBoxSet::LowerQuartile), 2.0);
    QCOMPARE(boxSet->at(QBoxSet::UpperQuartile), 2.0);
    auto *bands = dialog->findChild<MonteCarloPlotWidget *>(QStringLiteral("monteCarloTimeBands"));
    QCOMPARE(bands->chart()->series().size(), 4);
    QCOMPARE(qobject_cast<QLineSeries *>(bands->chart()->series().back())->count(), 3);

    QCOMPARE(target->count(), 3);
    QCOMPARE(simulation->compilationCount(), quint64(1));
    QVERIFY(simulation->runs().isEmpty());
    QVERIFY(!simulation->lastRun());
    QVERIFY(!dialog->findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text().contains(QStringLiteral("seed"), Qt::CaseInsensitive));
    QTimer::singleShot(0, &window, []() {
        auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(message);
        message->button(QMessageBox::No)->click();
    });
    dialog->close();
    QVERIFY(dialog->isVisible());
    QCOMPARE(summary->rowCount(), 11);
    QCOMPARE(pages->currentIndex(), 1);
    QTimer::singleShot(0, &window, []() {
        auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(message);
        message->button(QMessageBox::Yes)->click();
    });
    dialog->close();
    QCOMPARE(summary->rowCount(), 0);
    QCOMPARE(target->count(), 3);
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    QVERIFY(dialog->isVisible());
    QCOMPARE(sampleCount->value(), 10);
    QCOMPARE(pages->currentIndex(), 0);
}

void TestMonteCarloDialog::zeroParameterInternalRandom()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    const EntityId output = document->createVariable(ElementKind::Variable, QPointF());
    document->renameElement(output, "output");
    document->setEquation(output, "RANDOM UNIFORM(0, 10, 0)");
    document->setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    QVERIFY(document->setNoiseSeed(7));
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    QVERIFY(dialog);
    auto *parameters = dialog->findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    auto *start = dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"));
    QVERIFY(parameters && start);
    QCOMPARE(parameters->rowCount(), 0);
    QVERIFY(start->isEnabled());
    dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(16);
    QSignalSpy progress(simulation, &SimulationController::experimentProgress);
    start->click();
    QCOMPARE(progress.count(), 16);
    QCOMPARE(dialog->findChild<QTabWidget *>(QStringLiteral("monteCarloPages"))->currentIndex(), 1);
    auto *summary = dialog->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"));
    QCOMPARE(summary->item(0, 1)->text(), QStringLiteral("16"));
    QVERIFY(summary->item(2, 1)->text().toDouble() > 0.0);
    QCOMPARE(simulation->compilationCount(), quint64(1));
    QVERIFY(simulation->runs().isEmpty());
    QVERIFY(!simulation->lastRun());
    QCOMPARE(document->document().noiseSeed(), std::optional<quint32>(7));
}

void TestMonteCarloDialog::lookupParameterIsNotNumericDistribution()
{
    DocumentController document;
    const EntityId lookup = document.createLookup(QPointF());
    QVERIFY(document.setModelParameter(lookup, true));
    SimulationController simulation(&document);
    MonteCarloDialog dialog(&document, &simulation);
    auto *parameters = dialog.findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    QVERIFY(parameters);
    QCOMPARE(parameters->rowCount(), 0);
    auto *lookupParameters = dialog.findChild<QTableWidget *>(QStringLiteral("lookupParametersTable"));
    QVERIFY(lookupParameters);
    QCOMPARE(lookupParameters->rowCount(), 1);
    auto *kind = qobject_cast<QComboBox *>(lookupParameters->cellWidget(0, 1));
    QVERIFY(kind);
    QCOMPARE(kind->currentText(), QStringLiteral("Fixed"));
}

void TestMonteCarloDialog::lookupChoiceConfiguration()
{
    DocumentController document;
    SimulationController simulation(&document);
    createModel(document);
    const EntityId scale = document.createLookup(QPointF());
    document.renameElement(scale, "Scale");
    const auto low = LookupDefinition::create({0.0, 1.0}, {1.0, 1.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {3.0, 3.0}, LookupKind::Continuous);
    QVERIFY(low && high);
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("low"), QStringLiteral("Low"), *low),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("low"));
    QVERIFY(alternatives);
    QVERIFY(document.setLookupAlternatives(scale, *alternatives));
    QVERIFY(document.setModelParameter(scale, true));
    const ModelElement *output = document.document().findByName("output");
    QVERIFY(output);
    document.setEquation(output->id(), "\"Scale\"(TIME) * rate");

    MonteCarloDialog dialog(&document, &simulation);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    auto *lookupParameters = dialog.findChild<QTableWidget *>(QStringLiteral("lookupParametersTable"));
    QVERIFY(lookupParameters);
    QCOMPARE(lookupParameters->rowCount(), 1);
    auto *kind = qobject_cast<QComboBox *>(lookupParameters->cellWidget(0, 1));
    auto *editor = lookupParameters->cellWidget(0, 2);
    QVERIFY(kind && editor);
    kind->setCurrentIndex(1);
    auto *button = editor->findChild<QToolButton *>(QStringLiteral("editLookupChoiceParameters"));
    QVERIFY(button);
    QTimer::singleShot(0, editor, []() {
        auto *choiceDialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(choiceDialog);
        auto *lowWeight = choiceDialog->findChild<NumericSpinBox *>(QStringLiteral("lookupChoiceWeight0"));
        auto *highWeight = choiceDialog->findChild<NumericSpinBox *>(QStringLiteral("lookupChoiceWeight1"));
        QVERIFY(lowWeight && highWeight);
        lowWeight->setValue(1.0);
        highWeight->setValue(3.0);
        choiceDialog->accept();
    });
    button->click();
    LookupChoiceDistributionSpec configured = document.document().monteCarloSettings().lookupParameters.value(QStringLiteral("scale"));
    const auto *weights = std::get_if<WeightedLookupChoices>(&configured.source);
    QVERIFY(weights && weights->size() == 2);
    QCOMPARE((*weights)[0].weight, 1.0);
    QCOMPARE((*weights)[1].weight, 3.0);

    document.undoStack().undo();
    configured = document.document().monteCarloSettings().lookupParameters.value(QStringLiteral("scale"));
    weights = std::get_if<WeightedLookupChoices>(&configured.source);
    QVERIFY(weights && (*weights)[0].weight == 1.0 && (*weights)[1].weight == 1.0);
    document.undoStack().undo();
    configured = document.document().monteCarloSettings().lookupParameters.value(QStringLiteral("scale"));
    QVERIFY(std::holds_alternative<FixedLookupChoice>(configured.source));
    document.undoStack().redo();
    document.undoStack().redo();
    configured = document.document().monteCarloSettings().lookupParameters.value(QStringLiteral("scale"));
    weights = std::get_if<WeightedLookupChoices>(&configured.source);
    QVERIFY(weights && (*weights)[1].weight == 3.0);

    QTimer::singleShot(0, editor, []() {
        auto *choiceDialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(choiceDialog);
        choiceDialog->findChild<NumericSpinBox *>(QStringLiteral("lookupChoiceWeight1"))->setValue(1.0);
        choiceDialog->reject();
    });
    button->click();
    configured = document.document().monteCarloSettings().lookupParameters.value(QStringLiteral("scale"));
    weights = std::get_if<WeightedLookupChoices>(&configured.source);
    QVERIFY(weights && (*weights)[1].weight == 3.0);

    dialog.findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(32);
    dialog.findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QCOMPARE(simulation.status(), SimulationSessionStatus::Completed);
    auto *summary = dialog.findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"));
    QVERIFY(summary && summary->rowCount() == 11);
    dialog.findChild<QComboBox *>(QStringLiteral("monteCarloTarget"))->setCurrentText(QStringLiteral("output"));
    const double mean = summary->item(1, 1)->text().toDouble();
    QVERIFY(mean >= 2.0 && mean <= 6.0);
    QVERIFY(mean > 2.0);
}

void TestMonteCarloDialog::parameterDialogAcceptAndCancel()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    createModel(*document);
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    auto *parameters = dialog->findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    auto *kind = qobject_cast<QComboBox *>(parameters->cellWidget(0, 1));
    auto *editor = qobject_cast<ParameterDistributionEditor *>(parameters->cellWidget(0, 2));
    kind->setCurrentIndex(static_cast<int>(DistributionKind::Normal));
    setDistributionParameters(editor, {3.0, 0.0}, false);
    QCOMPARE(editor->spec().parameters, (QVector<double> {2.0, 0.2}));
    setDistributionParameters(editor, {3.0, 0.0});
    QCOMPARE(editor->spec().parameters, (QVector<double> {3.0, 0.0}));
    QVERIFY(editor->findChild<QLabel *>(QStringLiteral("distributionSummary"))->toolTip().contains(QStringLiteral("Mean=3")));

    auto *button = editor->findChild<QToolButton *>(QStringLiteral("editDistributionParameters"));
    QTimer::singleShot(0, editor, []() {
        auto *parameterDialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(parameterDialog);
        auto *truncate = parameterDialog->findChild<QCheckBox *>();
        QVERIFY(truncate);
        truncate->setChecked(true);
        parameterDialog->findChild<NumericSpinBox *>(QStringLiteral("truncateMinimum"))->setValue(0.0);
        parameterDialog->findChild<NumericSpinBox *>(QStringLiteral("truncateMaximum"))->setValue(4.0);
        parameterDialog->accept();
    });
    button->click();
    QCOMPARE(editor->spec().truncateMinimum, std::optional<double>(0.0));
    QCOMPARE(editor->spec().truncateMaximum, std::optional<double>(4.0));
    QVERIFY(editor->findChild<QLabel *>(QStringLiteral("distributionSummary"))->toolTip().contains(QStringLiteral("Truncated")));
}

void TestMonteCarloDialog::tableDistributionSources()
{
    DocumentController document;
    SimulationController simulation(&document);
    createModel(document);
    const EntityId pdf = document.createVariable(ElementKind::Variable, QPointF());
    document.renameElement(pdf, "Frequency source");
    document.setEquation(pdf, "0");
    const auto definition = LookupDefinition::create({0.0, 1.0, 2.0}, {1.0, 1.0, 1.0}, LookupKind::Discrete);
    QVERIFY(definition);
    QVERIFY(document.setLookup(pdf, definition));
    MonteCarloDialog dialog(&document, &simulation);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    auto *parameters = dialog.findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    auto *kind = qobject_cast<QComboBox *>(parameters->cellWidget(0, 1));
    auto *editor = qobject_cast<ParameterDistributionEditor *>(parameters->cellWidget(0, 2));
    QVERIFY(kind && editor);
    QCOMPARE(kind->count(), 17);
    QVERIFY(kind->findText(QStringLiteral("Lookup (custom)")) < 0);
    kind->setCurrentIndex(static_cast<int>(DistributionKind::FrequencyTable));

    auto *button = editor->findChild<QToolButton *>(QStringLiteral("editDistributionParameters"));
    QTimer::singleShot(0, editor, []() {
        auto *parameterDialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(parameterDialog);
        auto *source = parameterDialog->findChild<QComboBox *>(QStringLiteral("distributionTableSource"));
        auto *table = parameterDialog->findChild<SeriesTable *>(QStringLiteral("distributionTable"));
        QVERIFY(source && table && source->count() == 2 && table->isVisible());
        table->setRows({{QStringLiteral("1"), QStringLiteral("2")}, {QStringLiteral("2"), QStringLiteral("3")}});
        parameterDialog->accept();
    });
    button->click();
    const DistributionSpec inlineSpec = editor->spec();
    const auto *inlineTable = std::get_if<DistributionTable>(&*inlineSpec.table);
    QVERIFY(inlineTable);
    QCOMPARE(inlineTable->x, (QVector<double> {1.0, 2.0}));
    QCOMPARE(inlineTable->y, (QVector<double> {2.0, 3.0}));

    QTimer::singleShot(0, editor, []() {
        auto *parameterDialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(parameterDialog);
        auto *source = parameterDialog->findChild<QComboBox *>(QStringLiteral("distributionTableSource"));
        source->setCurrentIndex(1);
        auto *lookup = parameterDialog->findChild<QComboBox *>(QStringLiteral("lookupDistributionCombo"));
        QVERIFY(lookup && lookup->isVisible());
        const int selected = lookup->findData(QStringLiteral("frequency_source"));
        QVERIFY(selected >= 0);
        lookup->setCurrentIndex(selected);
        parameterDialog->accept();
    });
    button->click();
    const DistributionSpec referenceSpec = editor->spec();
    const auto *reference = std::get_if<DistributionLookupReference>(&*referenceSpec.table);
    QVERIFY(reference);
    QCOMPARE(reference->nameKey, QStringLiteral("frequency_source"));
    QVERIFY(editor->findChild<QLabel *>(QStringLiteral("distributionSummary"))->toolTip().contains(
        QStringLiteral("Frequency source")));

    QTimer::singleShot(0, editor, []() {
        auto *parameterDialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(parameterDialog);
        parameterDialog->findChild<QComboBox *>(QStringLiteral("distributionTableSource"))->setCurrentIndex(0);
        parameterDialog->reject();
    });
    button->click();
    const DistributionSpec cancelledSpec = editor->spec();
    QVERIFY(std::holds_alternative<DistributionLookupReference>(*cancelledSpec.table));

    dialog.findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(16);
    dialog.findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QVERIFY2(simulation.status() == SimulationSessionStatus::Completed,
        qPrintable(dialog.findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text()));
    auto *summary = dialog.findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"));
    QVERIFY(summary);
    QVERIFY2(summary->rowCount() == 11,
        qPrintable(dialog.findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text()));
    QVERIFY(summary->item(0, 1));
    QVERIFY(summary->item(1, 1));
    QCOMPARE(summary->item(0, 1)->text(), QStringLiteral("16"));
    dialog.findChild<QComboBox *>(QStringLiteral("monteCarloTarget"))->setCurrentText(QStringLiteral("rate"));
    const double mean = summary->item(1, 1)->text().toDouble();
    QVERIFY(mean >= 0.0 && mean <= 2.0);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(document.document().monteCarloSettings().parameters.value(QStringLiteral("rate")), editor->spec());
    QVERIFY(document.renameElement(pdf, "Renamed source"));
    DistributionSpec renamed = document.document().monteCarloSettings().parameters.value(QStringLiteral("rate"));
    QCOMPARE(std::get<DistributionLookupReference>(*renamed.table).nameKey, QStringLiteral("renamed_source"));
    document.undoStack().undo();
    renamed = document.document().monteCarloSettings().parameters.value(QStringLiteral("rate"));
    QCOMPARE(std::get<DistributionLookupReference>(*renamed.table).nameKey, QStringLiteral("frequency_source"));
    document.undoStack().redo();
    renamed = document.document().monteCarloSettings().parameters.value(QStringLiteral("rate"));
    QCOMPARE(std::get<DistributionLookupReference>(*renamed.table).nameKey, QStringLiteral("renamed_source"));
}

void TestMonteCarloDialog::plotLabelsAndAxisRanges()
{
    TargetDistribution distribution;
    for (int index = 0; index < 20; ++index)
        distribution.finalValues.push_back(index * 5.0);
    distribution.finalStatistics = {20, 50.0, 1.0, 0.5, 0.0, 10.0, 45.0, 50.0, 55.0, 60.0, 95.0};
    MonteCarloPlotWidget histogram(MonteCarloPlotWidget::Kind::Histogram);
    histogram.setDistribution(distribution);
    histogram.resize(1000, 360);
    histogram.show();
    QVERIFY(QTest::qWaitForWindowExposed(&histogram));
    QVERIFY(!histogram.grab().isNull());
    QCOMPARE(histogram.chart()->series().size(), 1);
    QCOMPARE(histogram.chart()->axes(Qt::Vertical).size(), 1);
    auto *valueAxis = qobject_cast<QValueAxis *>(histogram.chart()->axes(Qt::Horizontal).front());
    QVERIFY(valueAxis);
    QCOMPARE(valueAxis->min(), 0.0);
    QCOMPARE(valueAxis->max(), 95.0);
    QCOMPARE(valueAxis->labelFormat(), QStringLiteral("%.2f"));
    auto *area = qobject_cast<QAreaSeries *>(histogram.chart()->series().front());
    QVERIFY(area);
    QCOMPARE(area->upperSeries()->count(), 40);
    for (QGraphicsItem *item : histogram.scene()->items()) {
        if (auto *text = dynamic_cast<QGraphicsTextItem *>(item)) {
            QVERIFY(text->toPlainText() != QStringLiteral("..."));
            QVERIFY(text->toPlainText() != QStringLiteral("C..."));
        }
    }
    QMetaObject::invokeMethod(area, "hovered", Q_ARG(QPointF, QPointF()), Q_ARG(bool, true));
    QCOMPARE(histogram.toolTip(), QStringLiteral("[0, 4.75)\nCount: 1"));
    QMetaObject::invokeMethod(area, "hovered", Q_ARG(QPointF, QPointF()), Q_ARG(bool, false));
    QVERIFY(histogram.toolTip().isEmpty());

    TargetDistribution precise;
    precise.finalValues = {1.234567};
    precise.finalStatistics = {1, 1.234567, 0.0, 0.0, 1.234567, 1.234567, 1.234567,
        1.234567, 1.234567, 1.234567, 1.234567};
    MonteCarloPlotWidget single(MonteCarloPlotWidget::Kind::Histogram);
    single.setDistribution(precise);
    auto *singleAxis = qobject_cast<QValueAxis *>(single.chart()->axes(Qt::Horizontal).front());
    QCOMPARE(singleAxis->labelFormat(), QStringLiteral("%.2f"));

    MonteCarloPlotWidget box(MonteCarloPlotWidget::Kind::BoxPlot);
    box.setDistribution(distribution);
    auto *axis = qobject_cast<QValueAxis *>(box.chart()->axes(Qt::Vertical).front());
    QVERIFY(axis);
    QVERIFY(axis->min() < distribution.finalStatistics.p05);
    QVERIFY(axis->max() > distribution.finalStatistics.p95);
    QVERIFY(axis->min() > distribution.finalStatistics.minimum);
    QVERIFY(axis->max() < distribution.finalStatistics.maximum);

    distribution.unit = QStringLiteral("Widget");
    distribution.timePoints = {{0.0, 20, 50.0, 10.0, 45.0, 50.0, 55.0, 60.0},
        {1.0, 20, 51.0, 11.0, 46.0, 51.0, 56.0, 61.0}};
    MonteCarloPlotWidget bands(MonteCarloPlotWidget::Kind::TimeBands);
    bands.setTimeUnit(QStringLiteral("Month"));
    bands.setDistribution(distribution);
    auto *timeAxis = qobject_cast<QValueAxis *>(bands.chart()->axes(Qt::Horizontal).front());
    auto *bandValueAxis = qobject_cast<QValueAxis *>(bands.chart()->axes(Qt::Vertical).front());
    QCOMPARE(timeAxis->titleText(), QStringLiteral("Time: month"));
    QCOMPARE(bandValueAxis->titleText(), QStringLiteral("Widget"));
}

void TestMonteCarloDialog::multipleTargetsAndHistogramBins()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    createModel(*document);
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    QVERIFY(dialog);
    dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(64);
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();

    auto *target = dialog->findChild<QComboBox *>(QStringLiteral("monteCarloTarget"));
    auto *summary = dialog->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"));
    QCOMPARE(target->count(), 3);
    target->setCurrentText(QStringLiteral("doubled"));
    QCOMPARE(summary->item(1, 1)->text(), QStringLiteral("4"));
    target->setCurrentText(QStringLiteral("rate"));
    QCOMPARE(summary->item(1, 1)->text(), QStringLiteral("2"));
    QCOMPARE(simulation->compilationCount(), quint64(1));

    auto *parameters = dialog->findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    auto *kind = qobject_cast<QComboBox *>(parameters->cellWidget(0, 1));
    QVERIFY(kind);
    kind->setCurrentIndex(static_cast<int>(DistributionKind::Uniform));
    auto *editor = qobject_cast<ParameterDistributionEditor *>(parameters->cellWidget(0, 2));
    QVERIFY(editor);
    setDistributionParameters(editor, {0.0, 2.0});
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    auto *histogram = dialog->findChild<MonteCarloPlotWidget *>(QStringLiteral("monteCarloHistogram"));
    QCOMPARE(histogram->chart()->series().size(), 1);
    QCOMPARE(qobject_cast<QAreaSeries *>(histogram->chart()->series().front())->upperSeries()->count(), 40);
    QCOMPARE(summary->item(0, 1)->text(), QStringLiteral("64"));
    const auto *box = dialog->findChild<MonteCarloPlotWidget *>(QStringLiteral("monteCarloBoxPlot"));
    const auto *boxSet = qobject_cast<QBoxPlotSeries *>(box->chart()->series().front())->boxSets().front();
    QVERIFY(boxSet->at(QBoxSet::LowerExtreme) <= boxSet->at(QBoxSet::LowerQuartile));
    QVERIFY(boxSet->at(QBoxSet::LowerQuartile) <= boxSet->at(QBoxSet::Median));
    QVERIFY(boxSet->at(QBoxSet::Median) <= boxSet->at(QBoxSet::UpperQuartile));
    QVERIFY(boxSet->at(QBoxSet::UpperQuartile) <= boxSet->at(QBoxSet::UpperExtreme));
}

void TestMonteCarloDialog::exportResults()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    createModel(*document);
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    auto *exportButton = dialog->findChild<QPushButton *>(QStringLiteral("monteCarloExport"));
    QVERIFY(exportButton && !exportButton->isEnabled());
    dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(3);
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QVERIFY(exportButton->isEnabled());
    dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(99);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString base = directory.filePath(QStringLiteral("result.csv"));
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    QTimer::singleShot(0, &window, [base]() {
        auto *fileDialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        QVERIFY(fileDialog);
        fileDialog->selectFile(base);
        static_cast<QDialog *>(fileDialog)->accept();
    });
    exportButton->click();
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false);
    QFile cases(directory.filePath(QStringLiteral("result-cases.csv")));
    QVERIFY(cases.open(QIODevice::ReadOnly));
    const QByteArray caseContents = cases.readAll();
    QVERIFY(caseContents.contains("target:rate"));
    QVERIFY(caseContents.contains("target:doubled"));
    QCOMPARE(caseContents.count("\r\n"), 4);
    for (const QString &suffix : {QStringLiteral("summary"), QStringLiteral("time-bands")}) {
        QFile file(directory.filePath(QStringLiteral("result-%1.csv").arg(suffix)));
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
        const QByteArray contents = file.readAll();
        QVERIFY(contents.contains("rate"));
        QVERIFY(contents.contains("doubled"));
    }
    QTimer::singleShot(0, &window, []() {
        auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(message);
        message->button(QMessageBox::Yes)->click();
    });
    dialog->close();
    QVERIFY(!exportButton->isEnabled());
}

void TestMonteCarloDialog::settingsUndoAndRoundTrip()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    createModel(*document);
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    auto *parameters = dialog->findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    auto *kind = qobject_cast<QComboBox *>(parameters->cellWidget(0, 1));
    auto *editor = qobject_cast<ParameterDistributionEditor *>(parameters->cellWidget(0, 2));
    auto *sampleCount = dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"));
    kind->setCurrentIndex(static_cast<int>(DistributionKind::Uniform));
    setDistributionParameters(editor, {0.0, 2.0});
    sampleCount->setValue(12);
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QCOMPARE(simulation->compilationCount(), quint64(1));
    const quint64 definitionRevision = document->definitionRevision();
    const quint64 planRevision = document->planRevision();
    QCOMPARE(document->document().monteCarloSettings().sampleCount, 12);
    QCOMPARE(document->document().monteCarloSettings().parameters.value(QStringLiteral("rate")).kind,
        DistributionKind::Uniform);

    auto &undo = document->undoStack();
    undo.undo();
    QCOMPARE(document->document().monteCarloSettings().sampleCount, 10000);
    undo.undo();
    undo.undo();
    QCOMPARE(document->document().monteCarloSettings().parameters.value(QStringLiteral("rate")).kind,
        DistributionKind::Fixed);
    undo.redo();
    undo.redo();
    undo.redo();
    QCOMPARE(document->document().monteCarloSettings().sampleCount, 12);
    QCOMPARE(document->document().monteCarloSettings().parameters.value(QStringLiteral("rate")).kind,
        DistributionKind::Uniform);
    QCOMPARE(document->definitionRevision(), definitionRevision);
    QCOMPARE(document->planRevision(), planRevision);
    QCOMPARE(simulation->compilationCount(), quint64(1));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("monte-carlo.qds"));
    QVERIFY(window.saveFile(path));
    MainWindow reopened;
    QVERIFY(reopened.openFile(path));
    reopened.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *loadedDialog = reopened.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    QCOMPARE(loadedDialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->value(), 12);
    auto *loadedParameters = loadedDialog->findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    auto *loadedKind = qobject_cast<QComboBox *>(loadedParameters->cellWidget(0, 1));
    auto *loadedEditor = qobject_cast<ParameterDistributionEditor *>(loadedParameters->cellWidget(0, 2));
    QCOMPARE(loadedKind->currentIndex(), static_cast<int>(DistributionKind::Uniform));
    QCOMPARE(loadedEditor->spec().parameters, (QVector<double> {0.0, 2.0}));
    QCOMPARE(loadedDialog->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"))->rowCount(), 0);
    QVERIFY(reopened.findChild<SimulationController *>()->runs().isEmpty());
}

void TestMonteCarloDialog::wfinvDistributionEditDoesNotRun()
{
    MainWindow window;
    QVERIFY(window.openFile(QStringLiteral(QDS_WFINV_MDL_PATH)));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *simulation = window.findChild<SimulationController *>();
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    QVERIFY(QTest::qWaitForWindowExposed(dialog));
    auto *parameters = dialog->findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    int productivityRow = -1;
    for (int row = 0; row < parameters->rowCount(); ++row) {
        if (parameters->item(row, 0)->text() == QStringLiteral("productivity"))
            productivityRow = row;
    }
    QVERIFY(productivityRow >= 0);
    parameters->scrollToItem(parameters->item(productivityRow, 0));
    auto *kind = qobject_cast<QComboBox *>(parameters->cellWidget(productivityRow, 1));
    QVERIFY(kind);
    QTRY_VERIFY(kind->isVisible());
    QTest::mouseClick(kind, Qt::LeftButton);
    auto *view = qobject_cast<QListView *>(kind->view());
    QVERIFY(view);
    QTRY_VERIFY(view->window()->isVisible());
    const QModelIndex normal = view->model()->index(static_cast<int>(DistributionKind::Normal), 0);
    const QRect itemRect = view->visualRect(normal);
    QVERIFY(itemRect.isValid());
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, itemRect.center());
    QTest::qWait(100);
    QCOMPARE(simulation->compilationCount(), quint64(0));
    QVERIFY(!simulation->isBusy());
    QVERIFY(!dialog->findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress")));

    kind->setFocus(Qt::OtherFocusReason);
    QTest::keyClick(kind, Qt::Key_Down);
    QTest::keyClick(kind, Qt::Key_Return);
    QTest::qWait(100);
    QCOMPARE(simulation->compilationCount(), quint64(0));
    QVERIFY(!simulation->isBusy());
    QVERIFY(!dialog->findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress")));
}

void TestMonteCarloDialog::wfinvProductionHistogram()
{
    MainWindow window;
    QVERIFY(window.openFile(QStringLiteral(QDS_WFINV_MDL_PATH)));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(1000);
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    auto *target = dialog->findChild<QComboBox *>(QStringLiteral("monteCarloTarget"));
    target->setCurrentText(QStringLiteral("production"));
    auto *histogram = dialog->findChild<MonteCarloPlotWidget *>(QStringLiteral("monteCarloHistogram"));
    QVERIFY(!histogram->chart()->series().isEmpty());
    auto *valueAxis = qobject_cast<QValueAxis *>(histogram->chart()->axes(Qt::Horizontal).front());
    QVERIFY(valueAxis && std::isfinite(valueAxis->min()) && std::isfinite(valueAxis->max()));
    QVERIFY(valueAxis->min() < valueAxis->max());
    bool visibleBar = false;
    for (QAbstractSeries *series : histogram->chart()->series()) {
        const auto *area = qobject_cast<QAreaSeries *>(series);
        QVERIFY(area && area->upperSeries()->count() == 2);
        visibleBar = visibleBar || area->upperSeries()->at(0).y() > 0.0;
        QVERIFY2(area->upperSeries()->at(0).x() < area->upperSeries()->at(1).x(),
            qPrintable(QStringLiteral("%1 %2").arg(area->upperSeries()->at(0).x(), 0, 'g', 17)
                .arg(area->upperSeries()->at(1).x(), 0, 'g', 17)));
    }
    QVERIFY(visibleBar);
}

void TestMonteCarloDialog::invalidDistributionAndRepeatedRun()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    createModel(*document);
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    auto *parameters = dialog->findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    auto *kind = qobject_cast<QComboBox *>(parameters->cellWidget(0, 1));
    auto *editor = qobject_cast<ParameterDistributionEditor *>(parameters->cellWidget(0, 2));
    auto *start = dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"));
    auto *summary = dialog->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"));
    kind->setCurrentIndex(static_cast<int>(DistributionKind::Normal));
    setDistributionParameters(editor, {2.0, -1.0});
    dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(8);
    start->click();
    QCOMPARE(summary->rowCount(), 0);
    QVERIFY(!dialog->findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress")));
    QVERIFY(dialog->findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text().contains(
        QStringLiteral("nonnegative standard deviation")));

    setDistributionParameters(editor, {2.0, 0.0});
    QSignalSpy progressSpy(simulation, &SimulationController::experimentProgress);
    QSignalSpy terminatedSpy(simulation, &SimulationController::experimentTerminated);
    connect(simulation, &SimulationController::experimentProgress, start, [](int completed, int) {
        if (completed == 1) {
            auto *progress = qobject_cast<QProgressDialog *>(QApplication::activeModalWidget());
            QVERIFY(progress);
            QCOMPARE(progress->objectName(), QStringLiteral("monteCarloProgress"));
            auto *bar = progress->findChild<QProgressBar *>();
            QVERIFY(bar);
            QCOMPARE(bar->format(), QStringLiteral("%p%"));
            QCOMPARE(bar->alignment(), Qt::AlignCenter);
            QVERIFY(bar->isTextVisible());
        }
    });
    start->click();
    QCOMPARE(progressSpy.count(), 8);
    QCOMPARE(progressSpy.back().at(0).toInt(), 8);
    QCOMPARE(progressSpy.back().at(1).toInt(), 8);
    QCOMPARE(terminatedSpy.count(), 0);
    QCOMPARE(summary->item(0, 1)->text(), QStringLiteral("8"));
    QCOMPARE(summary->item(1, 1)->text(), QStringLiteral("2"));
    QCOMPARE(simulation->compilationCount(), quint64(1));
    start->click();
    QCOMPARE(progressSpy.count(), 16);
    QCOMPARE(simulation->compilationCount(), quint64(1));
    QVERIFY(simulation->runs().isEmpty());
    QVERIFY(!simulation->lastRun());
}

void TestMonteCarloDialog::invalidParameterConfiguration()
{
    DocumentController document;
    SimulationController simulation(&document);
    createModel(document);
    const EntityId rate = document.document().findByName("rate")->id();
    MonteCarloDialog initial(&document, &simulation);
    initial.findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(10);
    initial.findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QVERIFY(document.document().monteCarloSettings().parameters.contains(QStringLiteral("rate")));
    QVERIFY(document.setModelParameter(rate, false));
    const quint64 compilationCount = simulation.compilationCount();

    MonteCarloDialog dialog(&document, &simulation);
    auto *parameters = dialog.findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    auto *remove = dialog.findChild<QPushButton *>(QStringLiteral("removeInvalidMonteCarloParameter"));
    QVERIFY(parameters && remove);
    QCOMPARE(parameters->rowCount(), 1);
    QVERIFY(parameters->item(0, 0)->text().contains(QStringLiteral("unavailable")));
    parameters->setCurrentCell(0, 0);
    QVERIFY(remove->isEnabled());

    QTimer::singleShot(0, &dialog, []() {
        if (auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            warning->accept();
    });
    dialog.findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QCOMPARE(simulation.compilationCount(), compilationCount);
    QVERIFY(document.document().monteCarloSettings().parameters.contains(QStringLiteral("rate")));

    remove->click();
    QVERIFY(document.document().monteCarloSettings().parameters.isEmpty());
    QCOMPARE(parameters->rowCount(), 0);
    QVERIFY(document.setModelParameter(rate, true));
    MonteCarloDialog restored(&document, &simulation);
    QCOMPARE(restored.findChild<QTableWidget *>(QStringLiteral("parametersTable"))->rowCount(), 1);
}

void TestMonteCarloDialog::mixedParameterConfiguration()
{
    DocumentController document;
    SimulationController simulation(&document);
    const EntityId stock = document.createVariable(ElementKind::Stock, QPointF());
    const EntityId cloud = document.createCloud(QPointF(-100.0, 0.0));
    const EntityId flow = document.createFlow(cloud, stock);
    document.renameElement(stock, "Stock");
    document.renameElement(flow, "Supply");
    document.setInitialEquation(stock, "10");
    document.setEquation(flow, "2");
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    QVERIFY(document.setModelParameter(stock, true));
    QVERIFY(document.setModelParameter(flow, true));

    MonteCarloDialog dialog(&document, &simulation);
    auto *parameters = dialog.findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    QVERIFY(parameters);
    QCOMPARE(parameters->rowCount(), 2);
    dialog.findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(10);
    dialog.findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QCOMPARE(simulation.status(), SimulationSessionStatus::Completed);
    QCOMPARE(simulation.compilationCount(), quint64(1));
    QCOMPARE(document.document().monteCarloSettings().parameters.size(), 2);
}

void TestMonteCarloDialog::emptyTargetValidation()
{
    MainWindow window;
    auto *simulation = window.findChild<SimulationController *>();
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    QCOMPARE(dialog->findChild<QComboBox *>(QStringLiteral("monteCarloTarget"))->count(), 0);
    QTimer::singleShot(0, &window, []() {
        if (auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            message->accept();
    });
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QCOMPARE(simulation->compilationCount(), quint64(0));
    QCOMPARE(dialog->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"))->rowCount(), 0);
}

void TestMonteCarloDialog::cancelDuringRun()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    createModel(*document);
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    QVERIFY(dialog);
    dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(10000);
    connect(simulation, &SimulationController::experimentProgress, &window,
        [simulation](int completed, int) {
            if (completed == 1)
                simulation->cancel();
        });
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QVERIFY(!dialog->findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress")));
    QCOMPARE(dialog->findChild<QTabWidget *>(QStringLiteral("monteCarloPages"))->currentIndex(), 0);
    QCOMPARE(dialog->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"))->rowCount(), 0);
    const QString cancelStatus = dialog->findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text();
    QVERIFY2(cancelStatus.contains(QStringLiteral("cancelled"), Qt::CaseInsensitive), qPrintable(cancelStatus));

    disconnect(simulation, &SimulationController::experimentProgress, &window, nullptr);
    connect(simulation, &SimulationController::experimentProgress, &window,
        [simulation](int completed, int) {
            if (completed == 1)
                simulation->reset();
        });
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QVERIFY(!dialog->findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress")));
    QCOMPARE(dialog->findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text(), QStringLiteral("No experiment result."));

    disconnect(simulation, &SimulationController::experimentProgress, &window, nullptr);
    connect(simulation, &SimulationController::experimentProgress, dialog, [dialog](int completed, int) {
        if (completed == 1)
            dialog->close();
    });
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QVERIFY(dialog->isHidden());
    QVERIFY(!dialog->findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress")));
    QCOMPARE(dialog->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"))->rowCount(), 0);
    QCOMPARE(dialog->findChild<QComboBox *>(QStringLiteral("monteCarloTarget"))->count(), 3);
    QCOMPARE(dialog->findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text(),
        QStringLiteral("Configure the experiment and start."));
    QCOMPARE(dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->value(), 10000);
}

void TestMonteCarloDialog::controllerDestructionDuringRun()
{
    DocumentController document;
    createModel(document);
    auto *simulation = new SimulationController(&document);
    MonteCarloDialog dialog(&document, simulation);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    connect(simulation, &SimulationController::experimentProgress, &dialog,
        [simulation](int completed, int) {
            if (completed == 1)
                delete simulation;
        });
    dialog.findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(8);
    dialog.findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QCOMPARE(dialog.findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"))->rowCount(), 0);
    QCOMPARE(dialog.findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text(), QStringLiteral("No experiment result."));
    QVERIFY(!dialog.findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress")));
}

} // namespace

QObject *createTestMonteCarloDialog()
{
    return new TestMonteCarloDialog;
}

#include "TestMonteCarloDialog.moc"
