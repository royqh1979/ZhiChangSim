#include "DocumentController.h"
#include "MainWindow.h"
#include "MonteCarloDialog.h"
#include "MonteCarloPlotWidget.h"
#include "NumericSpinBox.h"
#include "ParameterDistributionEditor.h"
#include "SimulationController.h"

#include <QAction>
#include <QApplication>
#include <QAreaSeries>
#include <QBarCategoryAxis>
#include <QBarSeries>
#include <QBarSet>
#include <QBoxPlotSeries>
#include <QBoxSet>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QHeaderView>
#include <QFileDialog>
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

using namespace qds::core;
using namespace QtCharts;

namespace {

void createModel(DocumentController &document)
{
    const EntityId rate = document.createVariable(ElementKind::Variable, QPointF());
    document.renameElement(rate, "rate");
    document.setEquation(rate, "2");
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
    void parameterDialogAcceptAndCancel();
    void plotLabelsAndAxisRanges();
    void multipleTargetsAndHistogramBins();
    void exportResults();
    void wfinvDistributionEditDoesNotRun();
    void invalidDistributionAndRepeatedRun();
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
    QCOMPARE(sampleCount->value(), 50000);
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
    auto *bars = histogram->chart()->series().front();
    QCOMPARE(qobject_cast<QBarSeries *>(bars)->count(), 1);
    QCOMPARE(qobject_cast<QBarSeries *>(bars)->barSets().front()->count(), 1);
    QCOMPARE(qobject_cast<QBarSeries *>(bars)->barSets().front()->at(0), 10);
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
    dialog->close();
    QCOMPARE(summary->rowCount(), 0);
    QCOMPARE(target->count(), 3);
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    QVERIFY(dialog->isVisible());
    QCOMPARE(sampleCount->value(), 10);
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

void TestMonteCarloDialog::plotLabelsAndAxisRanges()
{
    TargetDistribution distribution;
    for (int index = 0; index < 20; ++index)
        distribution.finalValues.push_back(index * 5.0);
    distribution.finalStatistics = {20, 50.0, 1.0, 0.5, 0.0, 10.0, 45.0, 50.0, 55.0, 60.0, 95.0};
    MonteCarloPlotWidget histogram(MonteCarloPlotWidget::Kind::Histogram);
    histogram.setDistribution(distribution);
    auto *bars = qobject_cast<QBarSeries *>(histogram.chart()->series().front());
    auto *categories = qobject_cast<QBarCategoryAxis *>(histogram.chart()->axes(Qt::Horizontal).front());
    QVERIFY(bars && categories);
    QCOMPARE(bars->barWidth(), 1.0);
    QCOMPARE(categories->count(), 20);
    int visibleLabels = 0;
    for (const QString &label : categories->categories())
        visibleLabels += !label.trimmed().isEmpty() ? 1 : 0;
    QVERIFY(visibleLabels <= 6);
    QCOMPARE(categories->labelsAngle(), -45);
    QCOMPARE(categories->categories().front(), QStringLiteral("[0, 4.75)"));
    auto *set = bars->barSets().front();
    QMetaObject::invokeMethod(set, "hovered", Q_ARG(bool, true), Q_ARG(int, 0));
    QCOMPARE(histogram.toolTip(), QStringLiteral("[0, 4.75)\nCount: 1"));
    QMetaObject::invokeMethod(set, "hovered", Q_ARG(bool, false), Q_ARG(int, 0));
    QVERIFY(histogram.toolTip().isEmpty());

    MonteCarloPlotWidget box(MonteCarloPlotWidget::Kind::BoxPlot);
    box.setDistribution(distribution);
    auto *axis = qobject_cast<QValueAxis *>(box.chart()->axes(Qt::Vertical).front());
    QVERIFY(axis);
    QVERIFY(axis->min() < distribution.finalStatistics.p05);
    QVERIFY(axis->max() > distribution.finalStatistics.p95);
    QVERIFY(axis->min() > distribution.finalStatistics.minimum);
    QVERIFY(axis->max() < distribution.finalStatistics.maximum);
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
    auto *bars = qobject_cast<QBarSeries *>(histogram->chart()->series().front());
    QVERIFY(bars->barSets().front()->count() > 1);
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
    dialog->close();
    QVERIFY(!exportButton->isEnabled());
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
