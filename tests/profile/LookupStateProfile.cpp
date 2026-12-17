#include <core/Document.h>
#include <core/simulation/Simulation.h>
#include <core/formula/Evaluation.h>
#include "formula/Binding.h"

#include <QElapsedTimer>
#include <QTextStream>

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <new>

using namespace qds::core;

namespace {

std::atomic<std::size_t> allocationCount {0};
std::atomic<std::size_t> allocationBytes {0};

Document alternativesDocument(int steps, int choiceCount)
{
    Document document;
    const EntityId table = document.createLookup(kDefaultViewId);
    document.rename(table, "Rate Table");
    const double finalTime = steps * 0.01;
    const auto base = LookupDefinition::create({0.0, finalTime}, {0.0, finalTime / 2.0}, LookupKind::Continuous);
    const auto middle = LookupDefinition::create({0.0, finalTime / 2.0, finalTime}, {1.0, 2.0, 2.0}, LookupKind::Discrete);
    const auto high = LookupDefinition::create({0.0, finalTime}, {0.0, finalTime}, LookupKind::Continuous);
    if (!base || !middle || !high)
        std::abort();
    QVector<LookupAlternative> choices;
    if (choiceCount > 1) {
        choices.push_back(LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base));
        choices.push_back(LookupAlternative(QStringLiteral("middle"), QStringLiteral("Middle"), *middle));
    }
    choices.push_back(LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high));
    const auto alternatives = LookupAlternatives::create(std::move(choices), QStringLiteral("high"));
    if (!alternatives || !document.setLookupAlternatives(table, *alternatives))
        std::abort();

    const EntityId input = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(input, "input");
    const auto series = DataSeries::create({0.0, finalTime}, {0.0, finalTime});
    if (!series || !document.setRawSeries(input, *series))
        std::abort();
    const EntityId derived = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(derived, "derived");
    document.setEquation(derived, "\"Rate Table\"(input)");
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(output, "output");
    document.setEquation(output, "\"Rate Table\"(TIME)");
    document.setSimulationSettings({0.0, finalTime, 0.01, 0.01});
    return document;
}

Document scenarioDocument(int scenario, int steps)
{
    Document document;
    const EntityId lookup = document.createLookup(kDefaultViewId);
    document.rename(lookup, "Rate Table");
    document.setLookup(lookup, LookupDefinition::create({0.0, qMax(1, steps) * 0.01}, {0.0, qMax(1, steps) * 0.01}, LookupKind::Continuous));
    if (scenario == 2) {
        const EntityId input = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.rename(input, "input");
        document.setEquation(input, "TIME");
    }
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(output, "output");
    if (scenario == 0)
        document.setEquation(output, "\"Rate Table\"(TIME)");
    else
        document.setEquation(output, scenario == 2 ? "input" : "TIME");
    document.setSimulationSettings({0.0, steps * 0.01, 0.01, 0.01});
    return document;
}

void profileAlternatives(int runs, int steps, QTextStream &out)
{
    for (int choiceCount : {1, 3}) {
        const Document document = alternativesDocument(steps, choiceCount);
        const SimulationCompileResult compiled = compileSimulation(document);
        if (!compiled.plan)
            std::abort();
        const QString label = choiceCount == 1 ? QStringLiteral("single") : QStringLiteral("alternatives");
        const double expected = steps * 0.01;

        allocationCount.store(0);
        allocationBytes.store(0);
        QElapsedTimer timer;
        timer.start();
        double prepareChecksum = 0.0;
        for (int run = 0; run < runs; ++run) {
            const auto values = prepareSimulationLookupValues(*compiled.plan, document);
            if (!values || !values->lookup(0))
                std::abort();
            prepareChecksum += values->lookup(0)->evaluate(expected);
        }
        const qint64 prepareElapsed = timer.nsecsElapsed();
        if (std::abs(prepareChecksum / runs - expected) > 1e-9)
            std::abort();
        out << label << "_prepare," << runs << ',' << steps << ','
            << QString::number(prepareElapsed / 1e6, 'f', 6) << ','
            << QString::number(prepareElapsed / double(runs * steps), 'f', 3) << ','
            << QString::number(prepareChecksum / runs, 'g', 17) << ','
            << allocationCount.load() << ',' << allocationBytes.load() << '\n';

        allocationCount.store(0);
        allocationBytes.store(0);
        timer.restart();
        double runChecksum = 0.0;
        for (int run = 0; run < runs; ++run) {
            const auto values = prepareSimulationLookupValues(*compiled.plan, document);
            if (!values)
                std::abort();
            const SimulationRun result = SimulationRunner(*compiled.plan, *compiled.dataSnapshot,
                *compiled.dataOptions, *values).run();
            if (result.status() != SimulationRunStatus::Completed)
                std::abort();
            runChecksum += result.series("output").back() + result.series("derived").back();
        }
        const qint64 runElapsed = timer.nsecsElapsed();
        if (std::abs(runChecksum / runs - 2.0 * expected) > 1e-9)
            std::abort();
        out << label << "_derived_run," << runs << ',' << steps << ','
            << QString::number(runElapsed / 1e6, 'f', 6) << ','
            << QString::number(runElapsed / double(runs * steps), 'f', 3) << ','
            << QString::number(runChecksum / runs, 'g', 17) << ','
            << allocationCount.load() << ',' << allocationBytes.load() << '\n';
    }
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
    if (runs <= 0 || steps < 0)
        return 2;
    const QVector<QString> names {"lookup", "time", "state_read"};
    QTextStream out(stdout);
    out << "scenario,runs,steps,total_ms,ns_per_step,checksum,allocations,allocated_bytes\n";
    const qint64 iterations = qint64(runs) * steps;
    if (steps > 0) {
        const auto report = [&](const QString &name, qint64 elapsed, double checksum) {
            out << name << ',' << runs << ',' << steps << ','
                << QString::number(elapsed / 1e6, 'f', 6) << ','
                << QString::number(elapsed / double(iterations), 'f', 3) << ','
                << QString::number(checksum / runs, 'g', 17) << ',' << allocationCount.load() << ','
                << allocationBytes.load() << '\n';
        };
        const auto lookup = LookupDefinition::create({0.0, steps * 0.01}, {0.0, steps * 0.01}, LookupKind::Continuous);
        QElapsedTimer timer;
        timer.start();
        double directChecksum = 0.0;
        for (qint64 index = 0; index < iterations; ++index)
            directChecksum += lookup->evaluate(index % steps * 0.01);
        report("lookup_definition", timer.nsecsElapsed(), directChecksum / steps);

        const Formula lookupFormula = analyzeFormula("\"Rate Table\"(TIME)");
        EvaluationContext lookupContext;
        lookupContext.time = 10.0;
        lookupContext.readLookup = [&lookup](const QString &, double input) { return lookup->evaluate(input); };
        timer.restart();
        double formulaChecksum = 0.0;
        for (qint64 index = 0; index < iterations; ++index) {
            const EvaluationResult result = evaluateFormula(lookupFormula.root(), lookupContext);
            formulaChecksum += std::get<double>(*result.value);
        }
        report("lookup_formula", timer.nsecsElapsed(), formulaChecksum / steps);

        const Formula timeFormula = analyzeFormula("TIME");
        EvaluationContext timeContext;
        timeContext.time = 10.0;
        timer.restart();
        double timeChecksum = 0.0;
        for (qint64 index = 0; index < iterations; ++index)
            timeChecksum += std::get<double>(*evaluateFormula(timeFormula.root(), timeContext).value);
        report("time_formula", timer.nsecsElapsed(), timeChecksum / steps);

        BoundReferenceNode reference(ReferenceTargetKind::ModelVariable, QStringLiteral("input"), 0, 0, {});
        EvaluationContext stateContext;
        stateContext.readState = [](StateSlot) -> std::optional<Value> { return 10.0; };
        timer.restart();
        double stateChecksum = 0.0;
        for (qint64 index = 0; index < iterations; ++index)
            stateChecksum += std::get<double>(*evaluateFormula(&reference, stateContext).value);
        report("state_reference", timer.nsecsElapsed(), stateChecksum / steps);
    }

    for (int scenario = 0; scenario < names.size(); ++scenario) {
        const Document document = scenarioDocument(scenario, steps);
        const SimulationCompileResult compiled = compileSimulation(document);
        if (!compiled.plan)
            return 3;
        allocationCount.store(0);
        allocationBytes.store(0);
        QElapsedTimer timer;
        timer.start();
        double checksum = 0.0;
        for (int index = 0; index < runs; ++index) {
            const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
            if (run.status() != SimulationRunStatus::Completed)
                return 4;
            checksum += run.series("output").back();
        }
        const qint64 elapsed = timer.nsecsElapsed();
        if (std::abs(checksum / runs - steps * 0.01) > 1e-9)
            return 5;
        out << names[scenario] << ',' << runs << ',' << steps << ','
            << QString::number(elapsed / 1e6, 'f', 6) << ','
            << QString::number(elapsed / double(runs * steps), 'f', 3) << ','
            << QString::number(checksum / runs, 'g', 17) << ',' << allocationCount.load() << ','
            << allocationBytes.load() << '\n';
    }
    profileAlternatives(runs, steps, out);
    return 0;
}
