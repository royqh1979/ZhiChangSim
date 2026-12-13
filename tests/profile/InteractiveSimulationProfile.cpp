#include <core/Document.h>
#include <core/simulation/Simulation.h>

#include <QElapsedTimer>
#include <QTextStream>

#include <atomic>
#include <cstdlib>
#include <new>

using namespace qds::core;

namespace {

std::atomic<std::size_t> allocationCount {0};
std::atomic<std::size_t> allocationBytes {0};

Document profileDocument()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    const EntityId delay = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId random = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(stock, "stock");
    document.rename(flow, "growth");
    document.rename(delay, "delayed");
    document.rename(random, "random_output");
    document.setInitialEquation(stock, "1");
    document.setEquation(flow, "stock * 0.5");
    document.setEquation(delay, "DELAY3(growth, 1, 0)");
    document.setEquation(random, "RANDOM(0, 1)");
    document.setSimulationSettings({0.0, 4.0, 0.25, 0.25, IntegrationMethod::RungeKutta4});
    return document;
}

bool sameRun(const SimulationRun &actual, const SimulationRun &expected)
{
    if (actual.status() != expected.status() || actual.times() != expected.times()
        || actual.endTime() != expected.endTime() || actual.variables().size() != expected.variables().size())
        return false;
    for (const RunVariableInfo &variable : actual.variables()) {
        if (actual.series(variable.nameKey()) != expected.series(variable.nameKey()))
            return false;
    }
    return true;
}

double checksum(const SimulationRun &run)
{
    double result = 0.0;
    for (const RunVariableInfo &variable : run.variables()) {
        const QVector<double> values = run.series(variable.nameKey());
        for (const double value : values)
            result += value;
    }
    return result;
}

void prepareSession(InteractiveSimulationSession &session, SimulationRun &middle)
{
    session.initialize();
    session.advance(4);
    if (session.setCurrentValue(QStringLiteral("stock"), 10.0))
        return;
    session.advance(4);
    if (session.setCurrentValue(QStringLiteral("stock"), 20.0))
        return;
    session.advance(4);
    if (session.setCurrentValue(QStringLiteral("stock"), 15.0))
        return;
    session.advance(3);
    middle = session.currentResult();
    session.advance(1);
}

} // namespace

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

void operator delete(void *memory) noexcept
{
    std::free(memory);
}

void operator delete[](void *memory) noexcept
{
    std::free(memory);
}

void operator delete(void *memory, std::size_t) noexcept
{
    std::free(memory);
}

void operator delete[](void *memory, std::size_t) noexcept
{
    std::free(memory);
}

int main(int argc, char **argv)
{
    const int iterations = argc > 1 ? QString(argv[1]).toInt() : 100;
    if (iterations <= 0)
        return 2;
    const Document document = profileDocument();
    const SimulationCompileResult compiled = compileSimulation(document);
    if (!compiled.plan)
        return 3;
    constexpr quint32 seed = 98432;
    constexpr quint64 replayedSteps = 15;
    QElapsedTimer timer;
    double totalChecksum = 0.0;
    int samples = 0;

    qint64 originalNs = 0;
    qint64 replayNs = 0;
    std::size_t originalAllocations = 0;
    std::size_t originalBytes = 0;
    std::size_t replayAllocations = 0;
    std::size_t replayBytes = 0;
    for (int index = 0; index < iterations; ++index) {
        allocationCount.store(0);
        allocationBytes.store(0);
        timer.start();
        InteractiveSimulationSession session(*compiled.plan, SimulationLiteralValues {},
            QSet<QString> {QStringLiteral("stock")}, seed);
        SimulationRun middle = session.currentResult();
        prepareSession(session, middle);
        originalNs += timer.nsecsElapsed();
        originalAllocations += allocationCount.load();
        originalBytes += allocationBytes.load();
        if (middle.times().isEmpty() || session.currentStepIndex() != 16 || session.editLog().size() != 3)
            return 4;
        samples += middle.times().size();

        allocationCount.store(0);
        allocationBytes.store(0);
        timer.restart();
        const SimulationRun replayed = session.rewind(1);
        replayNs += timer.nsecsElapsed();
        replayAllocations += allocationCount.load();
        replayBytes += allocationBytes.load();
        if (!sameRun(replayed, middle) || session.currentStepIndex() != replayedSteps)
            return 5;
        totalChecksum += checksum(replayed);
    }

    QTextStream out(stdout);
    out << "operation,iterations,steps,total_ms,ns_per_step,allocations,bytes,edits,samples,checksum\n";
    out << "original_with_inputs," << iterations << ",16,"
        << QString::number(originalNs / 1e6, 'f', 6) << ','
        << QString::number(originalNs / double(iterations * 16), 'f', 3) << ','
        << originalAllocations << ',' << originalBytes << ",3," << samples << ",\n";
    out << "full_log_replay," << iterations << ',' << replayedSteps << ','
        << QString::number(replayNs / 1e6, 'f', 6) << ','
        << QString::number(replayNs / double(iterations * replayedSteps), 'f', 3) << ','
        << replayAllocations << ',' << replayBytes << ",3," << samples << ','
        << QString::number(totalChecksum / iterations, 'g', 17) << '\n';
    return 0;
}
