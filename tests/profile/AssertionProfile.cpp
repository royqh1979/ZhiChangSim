#include <core/Document.h>
#include <core/simulation/Simulation.h>

#include "AssertionProfile.h"

#include <QElapsedTimer>
#include <QTextStream>

#include <cmath>

using namespace qds::core;

namespace {

enum class Scenario {
    Disabled,
    Empty,
    Boundaries,
    PreconditionFalse,
    PreconditionTrue,
    Violation
};

QString scenarioName(Scenario scenario)
{
    switch (scenario) {
    case Scenario::Disabled: return QStringLiteral("disabled");
    case Scenario::Empty: return QStringLiteral("empty");
    case Scenario::Boundaries: return QStringLiteral("boundaries");
    case Scenario::PreconditionFalse: return QStringLiteral("precondition_false");
    case Scenario::PreconditionTrue: return QStringLiteral("precondition_true");
    case Scenario::Violation: return QStringLiteral("violation");
    }
    return {};
}

Document assertionDocument(Scenario scenario, IntegrationMethod method, int steps)
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    document.rename(stock, "Stock");
    document.rename(flow, "Flow");
    document.setInitialEquation(stock, "1");
    document.setEquation(flow, scenario == Scenario::Violation ? QStringLiteral("-1.9") : QStringLiteral("Stock * 0.01"));
    document.setSimulationSettings({0.0, steps * 0.01, 0.01, 0.01, method});

    const bool boundaries = scenario == Scenario::Disabled || scenario == Scenario::Boundaries
        || scenario == Scenario::Violation;
    for (const QString &name : {QStringLiteral("Stock"), QStringLiteral("Flow")}) {
        const ModelElement *element = document.findByName(name);
        BoundaryCheck boundary = *element->boundaryCheck();
        boundary.enabled = boundaries && !(scenario == Scenario::Violation && name == QStringLiteral("Flow"));
        document.setBoundaryCheck(element->id(), boundary);
    }
    if (scenario == Scenario::PreconditionFalse || scenario == Scenario::PreconditionTrue) {
        ConditionalAssertionData assertion;
        assertion.displayName = "Profile assertion";
        assertion.precondition = scenario == Scenario::PreconditionFalse ? QStringLiteral("0") : QStringLiteral("Stock > 0");
        assertion.consequences = {QStringLiteral("Stock < 1e100")};
        document.defineAssertion(assertion);
    }
    return document;
}

} // namespace

int main(int argc, char **argv)
{
    const int runs = argc > 1 ? QString(argv[1]).toInt() : 1000;
    const int steps = argc > 2 ? QString(argv[2]).toInt() : 1000;
    if (runs <= 0 || steps <= 0)
        return 2;
    QTextStream output(stdout);
    output << "method,scenario,runs,steps,plan_compilations,checks,boundary_comparisons,precondition_evaluations,"
              "consequence_evaluations,total_ms,ns_per_run,ns_per_step,checksum\n";
    for (const IntegrationMethod method : {IntegrationMethod::Euler, IntegrationMethod::RungeKutta4}) {
        for (const Scenario scenario : {Scenario::Disabled, Scenario::Empty, Scenario::Boundaries,
                 Scenario::PreconditionFalse, Scenario::PreconditionTrue, Scenario::Violation}) {
            Document document = assertionDocument(scenario, method, steps);
            SimulationCompileResult compiled = compileSimulation(document, 0, nullptr, scenario != Scenario::Disabled);
            if (!compiled.plan)
                return 3;
            qds_assertion_profile::reset();
            QElapsedTimer timer;
            timer.start();
            double checksum = 0.0;
            for (int runIndex = 0; runIndex < runs; ++runIndex) {
                const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
                const SimulationRunStatus expected = scenario == Scenario::Violation
                    ? SimulationRunStatus::Failed : SimulationRunStatus::Completed;
                if (run.status() != expected)
                    return 4;
                if (expected == SimulationRunStatus::Completed) {
                    if (run.times().size() != steps + 1)
                        return 5;
                    checksum += run.series("stock").back();
                } else {
                    if (!run.endTime() || std::abs(*run.endTime() - 0.53) > 1e-12 || run.times().size() != 53
                        || run.issues().isEmpty()) {
                        QTextStream(stderr) << "Unexpected violation result: endTime="
                                            << (run.endTime() ? *run.endTime() : -1.0)
                                            << " samples=" << run.times().size() << " issues=" << run.issues().size() << '\n';
                        return 6;
                    }
                    checksum += *run.endTime() + run.issues().size();
                }
            }
            const qint64 elapsed = timer.nsecsElapsed();
            output << (method == IntegrationMethod::Euler ? QStringLiteral("euler") : QStringLiteral("rk4"))
                   << ',' << scenarioName(scenario) << ',' << runs << ',' << steps << ",1,"
                   << qds_assertion_profile::checks << ',' << qds_assertion_profile::boundaryComparisons << ','
                   << qds_assertion_profile::preconditionEvaluations << ',' << qds_assertion_profile::consequenceEvaluations
                   << ',' << QString::number(elapsed / 1e6, 'f', 6) << ','
                   << QString::number(elapsed / double(runs), 'f', 3) << ','
                   << QString::number(elapsed / double(runs * steps), 'f', 3) << ','
                   << QString::number(checksum, 'g', 17) << '\n';
        }
    }
    return 0;
}
