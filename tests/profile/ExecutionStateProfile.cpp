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

struct Scenario {
    const char *name;
    int kind;
    IntegrationMethod method;
};

Document scenarioDocument(const Scenario &scenario, int steps)
{
    Document document;
    const auto add = [&document](const QString &name, const QString &equation) {
        const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.rename(id, name);
        document.setEquation(id, equation);
    };
    if (scenario.kind <= 1) {
        const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
        const EntityId cloud = document.createCloud(kDefaultViewId);
        const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
        document.rename(stock, "stock");
        document.setInitialEquation(stock, "1");
        document.setEquation(flow, "stock");
    } else if (scenario.kind == 2) {
        const EntityId lookup = document.createLookup(kDefaultViewId);
        document.rename(lookup, "Rate Table");
        document.setLookup(lookup,
            LookupDefinition::create({0.0, steps * 0.01}, {0.0, steps * 0.01}, LookupKind::Continuous));
        add("output", "\"Rate Table\"(TIME)");
    } else if (scenario.kind == 3) {
        MacroDefinitionData scale;
        scale.displayName = "Scale";
        scale.parameters = {{"x", {}}, {"factor", "2"}};
        scale.equations = {{"Scale", "x * factor"}};
        document.defineMacro(scale);
        add("output", "Scale(TIME)");
    } else {
        const int variables = scenario.kind == 4 ? 1 : 5;
        for (int index = 0; index < variables; ++index)
            add(QStringLiteral("output%1").arg(index + 1), "1");
    }
    document.setSimulationSettings({0.0, steps * 0.01, 0.01, 0.01, scenario.method});
    return document;
}

double runChecksum(const SimulationRun &run)
{
    double result = 0.0;
    for (const RunVariableInfo &variable : run.variables())
        result += run.series(variable.nameKey()).back();
    return result;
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

void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete[](void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void *memory, std::size_t) noexcept { std::free(memory); }

int main(int argc, char **argv)
{
    const int runs = argc > 1 ? QString(argv[1]).toInt() : 1000;
    const int steps = argc > 2 ? QString(argv[2]).toInt() : 1000;
    if (runs <= 0 || steps <= 0)
        return 2;
    const QVector<Scenario> scenarios {
        {"euler", 0, IntegrationMethod::Euler},
        {"rk4", 1, IntegrationMethod::RungeKutta4},
        {"lookup", 2, IntegrationMethod::Euler},
        {"macro", 3, IntegrationMethod::Euler},
        {"framework_1", 4, IntegrationMethod::Euler},
        {"framework_5", 5, IntegrationMethod::Euler}
    };
    QTextStream out(stdout);
    out << "operation,runs,steps,total_ms,ns_per_step,allocations_per_run,bytes_per_run,checksum\n";
    QElapsedTimer timer;
    for (const Scenario &scenario : scenarios) {
        Document document = scenarioDocument(scenario, steps);
        const SimulationCompileResult compiled = compileSimulation(document);
        if (!compiled.plan)
            return 3;
        allocationCount.store(0);
        allocationBytes.store(0);
        timer.restart();
        double checksum = 0.0;
        for (int index = 0; index < runs; ++index) {
            const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
            if (run.status() != SimulationRunStatus::Completed || run.times().size() != steps + 1)
                return 4;
            checksum += runChecksum(run);
        }
        const qint64 elapsedNs = timer.nsecsElapsed();
        out << scenario.name << ',' << runs << ',' << steps << ','
            << QString::number(elapsedNs / 1e6, 'f', 6) << ','
            << QString::number(elapsedNs / double(runs * steps), 'f', 3) << ','
            << QString::number(allocationCount.load() / double(runs), 'f', 3) << ','
            << QString::number(allocationBytes.load() / double(runs), 'f', 3) << ','
            << QString::number(checksum / runs, 'g', 17) << '\n';
    }
    return 0;
}
