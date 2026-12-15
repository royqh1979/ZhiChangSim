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

double expectedChecksum(double value, int steps)
{
    const double samples = steps + 1.0;
    return value * (1.0 + samples * (samples + 1.0) / 2.0);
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
        << measurement.compilations << ',' << QString::number(measurement.totalNs / 1e6, 'f', 3) << ','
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
    measurement.checksum = runChecksum(controller);
    return measurement;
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
    out << "scenario,changes,started_runs,published_runs,chart_rebuilds,compilations,total_ms,"
           "per_change_ms,p50_ms,p95_ms,max_ms,checksum\n";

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
