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
#include <QBarSeries>
#include <QBarSet>
#include <QBoxPlotSeries>
#include <QBoxSet>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QLineSeries>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QLabel>
#include <QTimer>
#include <QProgressDialog>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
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

class TestMonteCarloDialog : public QObject
{
    Q_OBJECT

private slots:
    void configurationAndResults();
    void multipleTargetsAndHistogramBins();
    void exportResults();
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
    auto *targets = dialog->findChild<QListWidget *>(QStringLiteral("targetsList"));
    QVERIFY(sampleCount && parameters && targets);
    QCOMPARE(sampleCount->value(), 50000);
    QCOMPARE(parameters->rowCount(), 1);
    QVERIFY(parameters->cellWidget(0, 1));
    QVERIFY(parameters->cellWidget(0, 2));
    QCOMPARE(targets->count(), 3);

    sampleCount->setValue(10);
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    auto *progress = dialog->findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress"));
    QVERIFY(progress && progress->isHidden());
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

    auto *target = dialog->findChild<QComboBox *>(QStringLiteral("monteCarloTarget"));
    QCOMPARE(target->count(), 1);
    QCOMPARE(simulation->compilationCount(), quint64(1));
    QVERIFY(simulation->runs().isEmpty());
    QVERIFY(!simulation->lastRun());
    QVERIFY(!dialog->findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text().contains(QStringLiteral("seed"), Qt::CaseInsensitive));
    dialog->close();
    QCOMPARE(summary->rowCount(), 0);
    QCOMPARE(target->count(), 0);
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    QVERIFY(dialog->isVisible());
    QCOMPARE(sampleCount->value(), 10);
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
    auto *targets = dialog->findChild<QListWidget *>(QStringLiteral("targetsList"));
    for (int row = 0; row < targets->count(); ++row) {
        if (targets->item(row)->text() == QStringLiteral("doubled"))
            targets->item(row)->setCheckState(Qt::Checked);
    }
    dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(64);
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();

    auto *target = dialog->findChild<QComboBox *>(QStringLiteral("monteCarloTarget"));
    auto *summary = dialog->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"));
    QCOMPARE(target->count(), 2);
    QCOMPARE(target->currentText(), QStringLiteral("doubled"));
    QCOMPARE(summary->item(1, 1)->text(), QStringLiteral("4"));
    target->setCurrentIndex(1);
    QCOMPARE(target->currentText(), QStringLiteral("rate"));
    QCOMPARE(summary->item(1, 1)->text(), QStringLiteral("2"));
    QCOMPARE(simulation->compilationCount(), quint64(1));

    auto *parameters = dialog->findChild<QTableWidget *>(QStringLiteral("parametersTable"));
    auto *kind = qobject_cast<QComboBox *>(parameters->cellWidget(0, 1));
    QVERIFY(kind);
    kind->setCurrentIndex(static_cast<int>(DistributionKind::Uniform));
    auto *editor = qobject_cast<ParameterDistributionEditor *>(parameters->cellWidget(0, 2));
    QVERIFY(editor);
    editor->findChild<NumericSpinBox *>(QStringLiteral("distributionParameter0"))->setValue(0.0);
    editor->findChild<NumericSpinBox *>(QStringLiteral("distributionParameter1"))->setValue(2.0);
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
    auto *targets = dialog->findChild<QListWidget *>(QStringLiteral("targetsList"));
    for (int row = 0; row < targets->count(); ++row)
        targets->item(row)->setCheckState(Qt::Unchecked);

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
    for (const QString &suffix : {QStringLiteral("cases"), QStringLiteral("summary"), QStringLiteral("time-bands")}) {
        QFile file(directory.filePath(QStringLiteral("result-%1.csv").arg(suffix)));
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
        const QByteArray contents = file.readAll();
        QVERIFY(contents.contains("target:rate") || !contents.contains("target:"));
        QVERIFY(!contents.contains("target:doubled"));
    }
    dialog->close();
    QVERIFY(!exportButton->isEnabled());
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
    auto *progress = dialog->findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress"));
    kind->setCurrentIndex(static_cast<int>(DistributionKind::Normal));
    editor->findChild<NumericSpinBox *>(QStringLiteral("distributionParameter1"))->setValue(-1.0);
    dialog->findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(8);
    start->click();
    QCOMPARE(summary->rowCount(), 0);
    QVERIFY(progress->isHidden());
    QVERIFY(dialog->findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text().contains(
        QStringLiteral("nonnegative standard deviation")));

    editor->findChild<NumericSpinBox *>(QStringLiteral("distributionParameter1"))->setValue(0.0);
    QSignalSpy progressSpy(simulation, &SimulationController::experimentProgress);
    QSignalSpy terminatedSpy(simulation, &SimulationController::experimentTerminated);
    connect(simulation, &SimulationController::experimentProgress, start, [start](int completed, int) {
        if (completed == 1)
            start->click();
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
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    createModel(*document);
    window.findChild<QAction *>(QStringLiteral("monteCarloAction"))->trigger();
    auto *dialog = window.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    auto *targets = dialog->findChild<QListWidget *>(QStringLiteral("targetsList"));
    for (int row = 0; row < targets->count(); ++row)
        targets->item(row)->setCheckState(Qt::Unchecked);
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
    auto *progress = dialog->findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress"));
    QVERIFY(progress && progress->isHidden());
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
    QVERIFY(progress->isHidden());
    QCOMPARE(dialog->findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text(), QStringLiteral("No experiment result."));

    disconnect(simulation, &SimulationController::experimentProgress, &window, nullptr);
    connect(simulation, &SimulationController::experimentProgress, dialog, [dialog](int completed, int) {
        if (completed == 1)
            dialog->close();
    });
    dialog->findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QVERIFY(dialog->isHidden());
    QVERIFY(progress->isHidden());
    QCOMPARE(dialog->findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"))->rowCount(), 0);
    QCOMPARE(dialog->findChild<QComboBox *>(QStringLiteral("monteCarloTarget"))->count(), 0);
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
    connect(simulation, &SimulationController::experimentProgress,
        &dialog, &MonteCarloDialog::updateProgress);
    connect(simulation, &SimulationController::experimentProgress, &dialog,
        [simulation](int completed, int) {
            if (completed == 1)
                delete simulation;
        });
    dialog.findChild<QSpinBox *>(QStringLiteral("sampleCount"))->setValue(8);
    dialog.findChild<QPushButton *>(QStringLiteral("monteCarloStart"))->click();
    QCOMPARE(dialog.findChild<QTableWidget *>(QStringLiteral("monteCarloSummary"))->rowCount(), 0);
    QCOMPARE(dialog.findChild<QLabel *>(QStringLiteral("monteCarloStatus"))->text(), QStringLiteral("No experiment result."));
    QVERIFY(dialog.findChild<QProgressDialog *>(QStringLiteral("monteCarloProgress"))->isHidden());
}

} // namespace

QObject *createTestMonteCarloDialog()
{
    return new TestMonteCarloDialog;
}

#include "TestMonteCarloDialog.moc"
