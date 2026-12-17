#include "CanvasChartWidget.h"
#include "ChartItem.h"
#include "DiagramScene.h"
#include "DocumentController.h"
#include "MainWindow.h"
#include "SimulationController.h"

#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QSettings>
#include <QTextStream>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <numeric>

using namespace qds::core;

namespace {

struct ModelIds {
    EntityId rate = 0;
    EntityId output = 0;
};

struct DefinitionModelIds {
    EntityId table = 0;
    EntityId input = 0;
    double lookupValue = 2.0;
    double dataValue = 10.0;
};

struct LookupChoiceModelIds {
    EntityId table = 0;
    int steps = 0;
};

struct Counters {
    int started = 0;
    int published = 0;
    int rebuilds = 0;
};

struct Measurement {
    qint64 totalNs = 0;
    QVector<qint64> latenciesNs;
    Counters counters;
    quint64 compilations = 0;
    quint64 dataPreparations = 0;
    quint64 externalAnalyses = 0;
    quint64 externalFileReads = 0;
    double checksum = 0.0;
};

ModelIds createModel(DocumentController &document, int steps)
{
    ModelIds ids;
    ids.rate = document.createVariable(ElementKind::Variable, QPointF());
    document.renameElement(ids.rate, QStringLiteral("rate"));
    document.setEquation(ids.rate, QStringLiteral("2"));
    document.setModelParameter(ids.rate, true);
    ids.output = document.createVariable(ElementKind::Variable, QPointF(200.0, 0.0));
    document.renameElement(ids.output, QStringLiteral("output"));
    document.setEquation(ids.output, QStringLiteral("rate"));
    document.setSimulationSettings({0.0, static_cast<double>(steps), 1.0, 1.0});
    return ids;
}

DefinitionModelIds createDefinitionModel(DocumentController &document, int steps)
{
    DefinitionModelIds ids;
    ids.table = document.createLookup(QPointF());
    document.renameElement(ids.table, QStringLiteral("Definition Table"));
    if (!document.setLookup(ids.table,
            LookupDefinition::create({0.0, 1.0}, {ids.lookupValue, ids.lookupValue}, LookupKind::Continuous)))
        return {};
    ids.input = document.createVariable(ElementKind::Data, QPointF(0.0, 150.0));
    document.renameElement(ids.input, QStringLiteral("input"));
    const auto series = DataSeries::create({0.0, 1.0}, {ids.dataValue, ids.dataValue});
    if (!series || !document.setDataDefinition(ids.input, QString(), DataInterpolationMode::Interpolate, *series))
        return {};
    const EntityId output = document.createVariable(ElementKind::Variable, QPointF(250.0, 0.0));
    document.renameElement(output, QStringLiteral("output"));
    document.setEquation(output, QStringLiteral("\"Definition Table\"(TIME) + input"));
    document.setSimulationSettings({0.0, static_cast<double>(steps), 1.0, 1.0});
    return ids;
}

LookupChoiceModelIds createLookupChoiceModel(DocumentController &document, int steps)
{
    LookupChoiceModelIds ids;
    ids.steps = steps;
    ids.table = document.createLookup(QPointF());
    document.renameElement(ids.table, QStringLiteral("scale"));
    const auto base = LookupDefinition::create({0.0, 1.0}, {2.0, 2.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {3.0, 3.0}, LookupKind::Continuous);
    const auto alternatives = base && high
        ? LookupAlternatives::create({LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
              LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("base"))
        : std::nullopt;
    if (!alternatives || !document.setLookupAlternatives(ids.table, *alternatives)
        || !document.setModelParameter(ids.table, true))
        return {};
    const EntityId input = document.createVariable(ElementKind::Data, QPointF(0.0, 150.0));
    document.renameElement(input, QStringLiteral("input"));
    const auto series = DataSeries::create({0.0, 1.0}, {3.0, 5.0});
    if (!series || !document.setDataDefinition(input, QString(), DataInterpolationMode::Interpolate, *series))
        return {};
    const EntityId scaled = document.createVariable(ElementKind::Data, QPointF(200.0, 150.0));
    document.renameElement(scaled, QStringLiteral("scaled"));
    document.setEquation(scaled, QStringLiteral("input * scale(0)"));
    const EntityId output = document.createVariable(ElementKind::Variable, QPointF(250.0, 0.0));
    document.renameElement(output, QStringLiteral("output"));
    document.setEquation(output, QStringLiteral("scale(0) + GET_DATA_AT_TIME(scaled, 0)"));
    document.setSimulationSettings({0.0, static_cast<double>(steps), 1.0, 1.0});
    return ids;
}

CanvasChartWidget *createChart(MainWindow &window, DocumentController &document)
{
    ChartDefinition::Data data;
    data.variableNameKey = QStringLiteral("output");
    const EntityId id = document.createChart(data, QPointF(0.0, 250.0));
    if (!id)
        return nullptr;
    auto *scene = window.findChild<DiagramScene *>();
    auto *item = scene ? qobject_cast<ChartItem *>(scene->item(id)) : nullptr;
    return item ? item->widget() : nullptr;
}

bool waitForValue(SimulationController &controller, double value, CanvasChartWidget *chart,
    int minimumRebuilds, qint64 timeoutMs = 60000)
{
    QElapsedTimer timeout;
    timeout.start();
    while (timeout.elapsed() < timeoutMs) {
        QApplication::processEvents(QEventLoop::AllEvents, 1);
        const std::shared_ptr<const SimulationRun> run = controller.liveRun();
        const bool current = run && run->status() == SimulationRunStatus::Completed
            && run->literalValue(QStringLiteral("rate")).value_or(0.0) == value;
        const bool drawn = !chart || chart->seriesRebuildCount() >= minimumRebuilds;
        if (current && drawn && !controller.isBusy()) {
            QApplication::processEvents(QEventLoop::AllEvents, 1);
            return true;
        }
        QThread::yieldCurrentThread();
    }
    return false;
}

bool waitForOutputValue(SimulationController &controller, double value, qint64 timeoutMs = 60000)
{
    QElapsedTimer timeout;
    timeout.start();
    while (timeout.elapsed() < timeoutMs) {
        QApplication::processEvents(QEventLoop::AllEvents, 1);
        const std::shared_ptr<const SimulationRun> run = controller.liveRun();
        const QVector<double> output = run ? run->series(QStringLiteral("output")) : QVector<double>();
        if (run && run->status() == SimulationRunStatus::Completed && !output.isEmpty()
            && output.last() == value && !controller.isBusy()) {
            QApplication::processEvents(QEventLoop::AllEvents, 1);
            return true;
        }
        QThread::yieldCurrentThread();
    }
    return false;
}

void connectCounters(SimulationController &controller, Counters &counters, QObject *context)
{
    QObject::connect(&controller, &SimulationController::statusChanged, context,
        [&counters](SimulationSessionStatus status) {
            if (status == SimulationSessionStatus::Running)
                ++counters.started;
        });
    QObject::connect(&controller, &SimulationController::liveRunReady, context,
        [&counters](const std::shared_ptr<const SimulationRun> &run) {
            if (run)
                ++counters.published;
        });
}

double runChecksum(const SimulationController &controller)
{
    const std::shared_ptr<const SimulationRun> run = controller.liveRun();
    if (!run)
        return -1.0;
    const QVector<double> values = run->series(QStringLiteral("output"));
    double checksum = run->literalValue(QStringLiteral("rate")).value_or(-1.0);
    for (int index = 0; index < values.size(); ++index)
        checksum += values[index] * (index + 1);
    return checksum;
}

double definitionChecksum(const SimulationController &controller)
{
    const std::shared_ptr<const SimulationRun> run = controller.liveRun();
    if (!run)
        return -1.0;
    const QVector<double> values = run->series(QStringLiteral("output"));
    double checksum = 0.0;
    for (int index = 0; index < values.size(); ++index)
        checksum += values[index] * (index + 1);
    return checksum;
}

double expectedOutputChecksum(double value, int steps)
{
    const double samples = steps + 1.0;
    return value * samples * (samples + 1.0) / 2.0;
}

double expectedChecksum(double value, int steps)
{
    return value + expectedOutputChecksum(value, steps);
}

void report(QTextStream &out, const char *scenario, int changes, const Measurement &measurement)
{
    QVector<qint64> ordered = measurement.latenciesNs;
    std::sort(ordered.begin(), ordered.end());
    const auto percentile = [&ordered](double fraction) {
        if (ordered.isEmpty())
            return 0.0;
        const int index = qBound(0, static_cast<int>(std::ceil(fraction * ordered.size())) - 1, ordered.size() - 1);
        return ordered[index] / 1e6;
    };
    out << scenario << ',' << changes << ',' << measurement.counters.started << ','
        << measurement.counters.published << ',' << measurement.counters.rebuilds << ','
        << measurement.compilations << ',' << measurement.dataPreparations << ','
        << measurement.externalAnalyses << ',' << measurement.externalFileReads << ','
        << QString::number(measurement.totalNs / 1e6, 'f', 3) << ','
        << QString::number(measurement.totalNs / 1e6 / changes, 'f', 3) << ','
        << QString::number(percentile(0.50), 'f', 3) << ','
        << QString::number(percentile(0.95), 'f', 3) << ','
        << QString::number(ordered.isEmpty() ? 0.0 : ordered.last() / 1e6, 'f', 3) << ','
        << QString::number(measurement.checksum, 'g', 17) << '\n';
}

Measurement measureSerial(DocumentController &document, SimulationController &controller,
    CanvasChartWidget *chart, EntityId rate, int changes)
{
    Measurement measurement;
    Counters counters;
    QObject counterContext;
    connectCounters(controller, counters, &counterContext);
    QElapsedTimer total;
    total.start();
    for (int index = 0; index < changes; ++index) {
        const int rebuilds = chart ? chart->seriesRebuildCount() : 0;
        QElapsedTimer latency;
        latency.start();
        document.setModelParameterValue(rate, index + 3.0);
        if (!waitForValue(controller, index + 3.0, chart, rebuilds + 1))
            return {};
        measurement.latenciesNs.push_back(latency.nsecsElapsed());
    }
    measurement.totalNs = std::accumulate(measurement.latenciesNs.begin(),
        measurement.latenciesNs.end(), qint64(0));
    measurement.counters = counters;
    measurement.counters.rebuilds = chart ? chart->seriesRebuildCount() : 0;
    measurement.compilations = controller.compilationCount();
    measurement.dataPreparations = controller.dataPreparationCount();
    measurement.externalAnalyses = controller.externalDataAnalysisCount();
    measurement.externalFileReads = controller.externalFileReadCount();
    measurement.checksum = runChecksum(controller);
    return measurement;
}

Measurement measureDefinitions(DocumentController &document, SimulationController &controller,
    DefinitionModelIds &ids, int changes)
{
    Measurement measurement;
    Counters counters;
    QObject counterContext;
    connectCounters(controller, counters, &counterContext);
    for (int index = 0; index < changes; ++index) {
        QElapsedTimer latency;
        latency.start();
        const double changedValue = index + 3.0;
        if (index % 2 == 0) {
            ids.lookupValue = changedValue;
            if (!document.setLookup(ids.table, LookupDefinition::create({0.0, 1.0},
                    {ids.lookupValue, ids.lookupValue}, LookupKind::Continuous)))
                return {};
        } else {
            ids.dataValue = changedValue;
            const auto changedSeries = DataSeries::create({0.0, 1.0}, {ids.dataValue, ids.dataValue});
            if (!changedSeries || !document.setDataDefinition(
                    ids.input, QString(), DataInterpolationMode::Interpolate, *changedSeries))
                return {};
        }
        const auto unchangedLookup = LookupDefinition::create({0.0, 1.0},
            {ids.lookupValue, ids.lookupValue}, LookupKind::Continuous);
        const auto unchangedData = DataSeries::create({0.0, 1.0}, {ids.dataValue, ids.dataValue});
        if (!unchangedLookup || !unchangedData || !document.setLookup(ids.table, unchangedLookup)
            || !document.setDataDefinition(ids.input, QString(), DataInterpolationMode::Interpolate, *unchangedData)
            || !waitForOutputValue(controller, ids.lookupValue + ids.dataValue))
            return {};
        measurement.latenciesNs.push_back(latency.nsecsElapsed());
    }
    QApplication::processEvents(QEventLoop::AllEvents, 1);
    measurement.totalNs = std::accumulate(measurement.latenciesNs.begin(),
        measurement.latenciesNs.end(), qint64(0));
    measurement.counters = counters;
    measurement.compilations = controller.compilationCount();
    measurement.dataPreparations = controller.dataPreparationCount();
    measurement.externalAnalyses = controller.externalDataAnalysisCount();
    measurement.externalFileReads = controller.externalFileReadCount();
    measurement.checksum = definitionChecksum(controller);
    return measurement;
}

Measurement measureLookupChoices(DocumentController &document, SimulationController &controller,
    const LookupChoiceModelIds &ids, int changes)
{
    Measurement measurement;
    Counters counters;
    QObject counterContext;
    connectCounters(controller, counters, &counterContext);
    for (int index = 0; index < changes; ++index) {
        QElapsedTimer latency;
        latency.start();
        const bool high = index % 2 == 0;
        if (!document.setModelParameterChoice(ids.table,
                high ? QStringLiteral("high") : QStringLiteral("base"))
            || !waitForOutputValue(controller, high ? 12.0 : 8.0))
            return {};
        measurement.latenciesNs.push_back(latency.nsecsElapsed());
    }
    QApplication::processEvents(QEventLoop::AllEvents, 1);
    measurement.totalNs = std::accumulate(measurement.latenciesNs.begin(),
        measurement.latenciesNs.end(), qint64(0));
    measurement.counters = counters;
    measurement.compilations = controller.compilationCount();
    measurement.dataPreparations = controller.dataPreparationCount();
    measurement.externalAnalyses = controller.externalDataAnalysisCount();
    measurement.externalFileReads = controller.externalFileReadCount();
    measurement.checksum = definitionChecksum(controller);
    return measurement;
}

bool verifyDefinitions(const Measurement &measurement, int changes)
{
    return measurement.counters.started == changes && measurement.counters.published == changes
        && measurement.compilations == 1 && measurement.latenciesNs.size() == changes
        && std::isfinite(measurement.checksum);
}

bool verifyLookupChoices(const Measurement &measurement, int changes, int steps)
{
    const double finalValue = changes % 2 == 0 ? 8.0 : 12.0;
    return measurement.counters.started == changes && measurement.counters.published == changes
        && measurement.compilations == 1 && measurement.dataPreparations == static_cast<quint64>(changes + 1)
        && measurement.externalAnalyses == 1 && measurement.externalFileReads == 0
        && measurement.latenciesNs.size() == changes
        && measurement.checksum == expectedOutputChecksum(finalValue, steps);
}

bool verifySerial(const Measurement &measurement, int changes, bool chart)
{
    return measurement.counters.started == changes && measurement.counters.published == changes
        && measurement.compilations == 1 && measurement.latenciesNs.size() == changes
        && (!chart || measurement.counters.rebuilds == changes) && std::isfinite(measurement.checksum);
}

}

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling, true);
    QCoreApplication::setOrganizationName(QStringLiteral("ZhiChangSimProfiles"));
    QCoreApplication::setApplicationName(QStringLiteral("LiveSimulation"));
    QSettings().clear();
    QSettings().setValue(QStringLiteral("session/autoSaveEnabled"), false);
    QApplication application(argc, argv);
    const int changes = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 30;
    const int steps = argc > 2 ? QString::fromLocal8Bit(argv[2]).toInt() : 2000;
    if (changes <= 0 || steps <= 0)
        return 2;
    QTextStream out(stdout);
    out << "scenario,changes,started_runs,published_runs,chart_rebuilds,compilations,data_preparations,"
           "external_analyses,external_file_reads,total_ms,per_change_ms,p50_ms,p95_ms,max_ms,checksum\n";

    DocumentController controllerDocument;
    const ModelIds controllerIds = createModel(controllerDocument, steps);
    SimulationController controllerOnly(&controllerDocument);
    if (!controllerOnly.setLiveSimulationEnabled(true)
        || !waitForValue(controllerOnly, 2.0, nullptr, 0))
        return 3;
    const Measurement controllerMeasurement = measureSerial(controllerDocument, controllerOnly,
        nullptr, controllerIds.rate, changes);
    if (!verifySerial(controllerMeasurement, changes, false)
        || controllerMeasurement.checksum != expectedChecksum(changes + 2.0, steps))
        return 4;
    report(out, "serial_controller", changes, controllerMeasurement);
    out.flush();

    DocumentController definitionDocument;
    DefinitionModelIds definitionIds = createDefinitionModel(definitionDocument, steps);
    SimulationController definitionOnly(&definitionDocument);
    if (!definitionIds.table || !definitionIds.input || !definitionOnly.setLiveSimulationEnabled(true)
        || !waitForOutputValue(definitionOnly, 12.0))
        return 12;
    const Measurement definitionMeasurement = measureDefinitions(
        definitionDocument, definitionOnly, definitionIds, changes);
    if (!verifyDefinitions(definitionMeasurement, changes)
        || definitionMeasurement.checksum
            != expectedOutputChecksum(definitionIds.lookupValue + definitionIds.dataValue, steps))
        return 13;
    report(out, "definition_controller", changes, definitionMeasurement);
    out.flush();
    if (!definitionOnly.setLiveSimulationEnabled(false))
        return 14;

    DocumentController lookupDocument;
    const LookupChoiceModelIds lookupIds = createLookupChoiceModel(lookupDocument, steps);
    SimulationController lookupController(&lookupDocument);
    if (!lookupIds.table || !lookupController.setLiveSimulationEnabled(true)
        || !waitForOutputValue(lookupController, 8.0))
        return 15;
    const Measurement lookupMeasurement = measureLookupChoices(lookupDocument, lookupController, lookupIds, changes);
    if (!verifyLookupChoices(lookupMeasurement, changes, steps))
        return 16;
    report(out, "lookup_choice_controller", changes, lookupMeasurement);
    out.flush();
    if (!lookupController.setLiveSimulationEnabled(false))
        return 17;

    MainWindow window;
    window.show();
    auto *document = window.findChild<DocumentController *>();
    auto *simulation = window.findChild<SimulationController *>();
    if (!document || !simulation)
        return 5;
    const ModelIds ids = createModel(*document, steps);
    CanvasChartWidget *chart = createChart(window, *document);
    if (!chart)
        return 6;
    const int initialRebuilds = chart->seriesRebuildCount();
    auto *liveAction = window.findChild<QAction *>(QStringLiteral("liveSimulationAction"));
    if (!liveAction)
        return 7;
    liveAction->trigger();
    if (!waitForValue(*simulation, 2.0, chart, initialRebuilds + 1))
        return 8;
    const int rebuildsBeforeSerial = chart->seriesRebuildCount();
    Measurement chartMeasurement = measureSerial(*document, *simulation, chart, ids.rate, changes);
    chartMeasurement.counters.rebuilds = chart->seriesRebuildCount() - rebuildsBeforeSerial;
    if (!verifySerial(chartMeasurement, changes, true)
        || chartMeasurement.checksum != expectedChecksum(changes + 2.0, steps))
        return 9;
    report(out, "serial_single_chart", changes, chartMeasurement);
    out.flush();

    Counters burstCounters;
    QObject burstCounterContext;
    connectCounters(*simulation, burstCounters, &burstCounterContext);
    const int rebuildsBeforeBurst = chart->seriesRebuildCount();
    QElapsedTimer burst;
    burst.start();
    for (int index = 0; index < changes; ++index)
        document->setModelParameterValue(ids.rate, changes + index + 3.0);
    if (!waitForValue(*simulation, changes * 2 + 2.0, chart, rebuildsBeforeBurst + 1))
        return 10;
    Measurement burstMeasurement;
    burstMeasurement.totalNs = burst.nsecsElapsed();
    burstMeasurement.latenciesNs = {burstMeasurement.totalNs};
    burstMeasurement.counters = burstCounters;
    burstMeasurement.counters.rebuilds = chart->seriesRebuildCount() - rebuildsBeforeBurst;
    burstMeasurement.compilations = simulation->compilationCount();
    burstMeasurement.dataPreparations = simulation->dataPreparationCount();
    burstMeasurement.externalAnalyses = simulation->externalDataAnalysisCount();
    burstMeasurement.externalFileReads = simulation->externalFileReadCount();
    burstMeasurement.checksum = runChecksum(*simulation);
    report(out, "burst_single_chart", changes, burstMeasurement);
    out.flush();
    if (burstMeasurement.counters.started > changes || burstMeasurement.counters.published > changes
        || burstMeasurement.counters.rebuilds != burstMeasurement.counters.published
        || burstMeasurement.compilations != 1 || burstMeasurement.checksum != expectedChecksum(changes * 2 + 2.0, steps))
        return 11;
    liveAction->trigger();
    return 0;
}
