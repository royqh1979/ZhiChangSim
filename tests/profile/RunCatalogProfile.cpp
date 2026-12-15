#include "DocumentController.h"
#include "RunManagerDialog.h"
#include "SimulationController.h"
#include <core/simulation/Simulation.h>
#include <io/RunFile.h>

#include <QApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeWidget>

#include <atomic>
#include <cstdlib>
#include <new>

using namespace qds::core;

namespace {

std::atomic<std::size_t> allocationCount {0};
std::atomic<std::size_t> allocationBytes {0};

struct Measurement {
    qint64 elapsedNs = 0;
    std::size_t allocations = 0;
    std::size_t bytes = 0;
    int notifications = 0;
};

Measurement startMeasurement(int notifications)
{
    return {0, allocationCount.load(), allocationBytes.load(), notifications};
}

void report(const char *operation, int operations, const QElapsedTimer &timer, const Measurement &start,
    int notifications, int entries, int rows, qint64 fileBytes, quint64 checksum)
{
    const qint64 elapsedNs = timer.nsecsElapsed();
    QTextStream output(stdout);
    output << operation << ',' << operations << ',' << QString::number(elapsedNs / 1e6, 'f', 3) << ','
           << QString::number(operations > 0 ? elapsedNs / 1000.0 / operations : 0.0, 'f', 3) << ','
           << allocationCount.load() - start.allocations << ',' << allocationBytes.load() - start.bytes << ','
           << notifications - start.notifications << ',' << entries << ',' << rows << ',' << fileBytes << ','
           << checksum << '\n';
}

std::optional<SimulationRun> makeRun(int samples, double offset)
{
    SimulationRunData data;
    data.name = QStringLiteral("Run");
    data.modelDefinitionRevision = 1;
    data.status = SimulationRunStatus::Completed;
    data.settings = {0.0, static_cast<double>(samples), 1.0, 1.0};
    data.endTime = static_cast<double>(samples);
    data.times.reserve(samples + 1);
    SimulationRunVariableData scalar;
    scalar.displayName = QStringLiteral("Scalar");
    scalar.nameKey = QStringLiteral("scalar");
    scalar.kind = ElementKind::Variable;
    scalar.scalar.reserve(samples + 1);
    SimulationRunVariableData array;
    array.displayName = QStringLiteral("Array");
    array.nameKey = QStringLiteral("array");
    array.kind = ElementKind::Variable;
    array.array = true;
    array.arrayValues.reserve(samples + 1);
    for (int sample = 0; sample <= samples; ++sample) {
        const double value = sample + offset;
        data.times.push_back(sample);
        scalar.scalar.push_back(value * 2.0);
        array.arrayValues.push_back(ArrayValue({QStringLiteral("N")}, {4},
            {value, value + 1.0, value + 2.0, value + 3.0}));
    }
    data.variables = {std::move(scalar), std::move(array)};
    const auto run = SimulationRun::fromData(std::move(data));
    if (!run)
        return std::nullopt;
    return *run;
}

quint64 mix(quint64 state, const QByteArray &bytes)
{
    for (char byte : bytes) {
        state ^= static_cast<unsigned char>(byte);
        state *= 1099511628211ULL;
    }
    return state;
}

}

void *operator new(std::size_t size)
{
    if (void *memory = std::malloc(size)) {
        allocationCount.fetch_add(1, std::memory_order_relaxed);
        allocationBytes.fetch_add(size, std::memory_order_relaxed);
        return memory;
    }
    throw std::bad_alloc();
}

void *operator new[](std::size_t size)
{
    if (void *memory = std::malloc(size)) {
        allocationCount.fetch_add(1, std::memory_order_relaxed);
        allocationBytes.fetch_add(size, std::memory_order_relaxed);
        return memory;
    }
    throw std::bad_alloc();
}

void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete[](void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void *memory, std::size_t) noexcept { std::free(memory); }

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling, true);
    QApplication application(argc, argv);
    const int fileCount = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 200;
    const int samples = argc > 2 ? QString::fromLocal8Bit(argv[2]).toInt() : 1000;
    if (fileCount < 200 || samples <= 0)
        return 2;
    QTemporaryDir directory;
    if (!directory.isValid())
        return 3;
    const QString runDirectory = directory.filePath(QStringLiteral("runs"));
    if (!QDir().mkpath(runDirectory))
        return 4;
    const auto run = makeRun(samples, 0.0);
    if (!run || run->status() != SimulationRunStatus::Completed)
        return 5;

    DocumentController document;
    SimulationController simulation(&document);
    int notifications = 0;
    QObject::connect(&simulation, &SimulationController::namedRunsChanged, &application,
        [&notifications]() { ++notifications; });
    QString error;
    if (!simulation.setResultsDirectory(true, runDirectory, &error))
        return 6;

    QTextStream(stdout) << "operation,operations,total_ms,per_operation_us,allocations,allocation_bytes,"
                           "catalog_notifications,catalog_entries,manager_rows,file_bytes,checksum\n";
    QElapsedTimer timer;
    timer.start();
    Measurement start = startMeasurement(notifications);
    qint64 fileBytes = 0;
    for (int index = 0; index < fileCount; ++index) {
        const QString path = QDir(runDirectory).filePath(qds::io::RunFile::encodedFileName(
            QStringLiteral("Run%1").arg(index, 3, 10, QChar('0'))));
        if (!qds::io::RunFile::write(path, *run, &error)) {
            QTextStream(stderr) << error << '\n';
            return 7;
        }
        fileBytes += QFileInfo(path).size();
    }
    report("write", fileCount, timer, start, notifications, 0, 0, fileBytes, fileCount);

    timer.restart();
    start = startMeasurement(notifications);
    const QVector<qds::io::RunFileDiscovery> discovered = qds::io::RunFile::scan(runDirectory, &error);
    quint64 checksum = 1469598103934665603ULL;
    for (const qds::io::RunFileDiscovery &entry : discovered)
        checksum = mix(checksum, entry.contentHash);
    if (discovered.size() != fileCount || !error.isEmpty())
        return 8;
    report("scan_sha256", fileCount, timer, start, notifications, 0, 0, fileBytes, checksum);

    timer.restart();
    start = startMeasurement(notifications);
    simulation.refreshRuns();
    if (simulation.runEntries().size() != fileCount)
        return 9;
    report("catalog_refresh", fileCount, timer, start, notifications,
        simulation.runEntries().size(), 0, fileBytes, checksum);

    timer.restart();
    start = startMeasurement(notifications);
    {
        RunManagerDialog manager(&simulation);
        const auto *table = manager.findChild<QTreeWidget *>(QStringLiteral("runManagerTable"));
        if (!table || table->topLevelItemCount() != fileCount)
            return 10;
        report("manager_list", fileCount, timer, start, notifications,
            simulation.runEntries().size(), table->topLevelItemCount(), fileBytes, checksum);
    }

    const RunId id = simulation.runEntries().front().id;
    timer.restart();
    start = startMeasurement(notifications);
    if (!simulation.setRunLoaded(id, true, &error))
        return 11;
    const SimulationRun loaded = simulation.runs().front();
    if (loaded.times().size() != samples + 1 || loaded.arraySeries(QStringLiteral("array")).size() != samples + 1)
        return 12;
    checksum = mix(checksum, QByteArray::number(loaded.series(QStringLiteral("scalar")).back()));
    report("load_one", 1, timer, start, notifications, simulation.runEntries().size(), 0, fileBytes, checksum);

    const QString changedPath = simulation.runEntries().front().filePath;
    const auto changed = makeRun(samples, 1.0);
    if (!changed || !qds::io::RunFile::write(changedPath, *changed, &error))
        return 13;
    fileBytes += QFileInfo(changedPath).size();
    const auto oldRun = simulation.runEntries().front().run;
    timer.restart();
    start = startMeasurement(notifications);
    simulation.refreshRuns();
    if (simulation.runEntries().front().run != oldRun
        || simulation.runEntries().front().diagnostic != QStringLiteral("External change")) {
        return 14;
    }
    report("refresh_external", fileCount, timer, start, notifications,
        simulation.runEntries().size(), 0, fileBytes, checksum);

    timer.restart();
    start = startMeasurement(notifications);
    if (!simulation.reloadRun(id, &error) || simulation.runEntries().front().run == oldRun)
        return 15;
    checksum = mix(checksum, QByteArray::number(simulation.runs().front().series(QStringLiteral("scalar")).back()));
    report("reload_one", 1, timer, start, notifications, simulation.runEntries().size(), 0, fileBytes, checksum);
    return 0;
}
