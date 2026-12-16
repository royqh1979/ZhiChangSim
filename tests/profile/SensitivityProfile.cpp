#include <core/sensitivity/Sensitivity.h>

#include <QElapsedTimer>
#include <QStringList>
#include <QTextStream>

#include <cmath>

using namespace qds::core;

int main(int argc, char **argv)
{
    const int iterations = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 10;
    const int steps = argc > 2 ? QString::fromLocal8Bit(argv[2]).toInt() : 1000;
    const int literalCount = argc > 3 ? QString::fromLocal8Bit(argv[3]).toInt() : 8;
    const int targetCount = argc > 4 ? QString::fromLocal8Bit(argv[4]).toInt() : 4;
    if (iterations <= 0 || steps <= 0 || literalCount <= 0 || targetCount <= 0)
        return 2;

    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    document.rename(stock, "Stock");
    document.setInitialEquation(stock, "10");
    QVector<EntityId> literals;
    SimulationLiteralValues values;
    QStringList flowTerms;
    for (int index = 0; index < literalCount; ++index) {
        const EntityId literal = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.rename(literal, QStringLiteral("Literal%1").arg(index + 1));
        document.setEquation(literal, "1");
        literals.push_back(literal);
        values.insert(QStringLiteral("literal%1").arg(index + 1), 1.0);
        flowTerms.push_back(QStringLiteral("literal%1").arg(index + 1));
    }
    document.setEquation(flow, flowTerms.join(QStringLiteral(" + ")));
    QStringList targets;
    for (int index = 0; index < targetCount; ++index) {
        const EntityId target = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.rename(target, QStringLiteral("Target%1").arg(index + 1));
        document.setEquation(target, QStringLiteral("stock * %1 + literal%2")
            .arg(index + 1).arg(index % literalCount + 1));
        targets.push_back(QStringLiteral("target%1").arg(index + 1));
    }
    document.setSimulationSettings({0.0, static_cast<double>(steps), 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    if (!compiled.plan) {
        QTextStream(stderr) << "Sensitivity profile compilation failed\n";
        for (const ModelIssue &issue : compiled.issues)
            QTextStream(stderr) << issue.code << ':' << issue.message << '\n';
        return 3;
    }

    const int expectedRuns = 1 + 2 * literalCount;
    double checksum = 0.0;
    QElapsedTimer timer;
    timer.start();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        const SensitivityResult result = evaluateSensitivity(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, targets, values, {});
        if (result.status != SimulationRunStatus::Completed || result.runCount != expectedRuns
            || result.targets.size() != targetCount) {
            QTextStream(stderr) << "Sensitivity profile execution failed at iteration " << iteration << '\n';
            for (const ModelIssue &issue : result.issues)
                QTextStream(stderr) << issue.code << ':' << issue.message << '\n';
            return 4;
        }
        for (const SensitivityTargetResult &target : result.targets) {
            if (target.status != SimulationRunStatus::Completed || target.bars.size() != literalCount)
                return 5;
            for (int index = 0; index < target.bars.size(); ++index) {
                const SensitivityBar &bar = target.bars[index];
                if (index > 0 && target.bars[index - 1].score < bar.score)
                    return 6;
                for (int metric = 0; metric < static_cast<int>(SensitivityMetric::Count); ++metric) {
                    const double lower = bar.lowerValue(static_cast<SensitivityMetric>(metric));
                    const double upper = bar.upperValue(static_cast<SensitivityMetric>(metric));
                    if (!std::isfinite(lower) || !std::isfinite(upper))
                        return 7;
                    checksum += lower + upper;
                }
            }
        }
    }
    const qint64 elapsedNs = timer.nsecsElapsed();
    const qint64 totalRuns = static_cast<qint64>(iterations) * expectedRuns;
    const qint64 metricDirections = static_cast<qint64>(iterations) * targetCount * literalCount * 2;
    QTextStream out(stdout);
    out << "iterations," << iterations << '\n';
    out << "steps," << steps << '\n';
    out << "literal_count," << literalCount << '\n';
    out << "target_count," << targetCount << '\n';
    out << "samples_per_run," << steps + 1 << '\n';
    out << "runs_per_iteration," << expectedRuns << '\n';
    out << "total_simulation_runs," << totalRuns << '\n';
    out << "metric_direction_evaluations," << metricDirections << '\n';
    out << "total_ns," << elapsedNs << '\n';
    out << "ns_per_iteration," << static_cast<double>(elapsedNs) / iterations << '\n';
    out << "inclusive_ns_per_run," << static_cast<double>(elapsedNs) / totalRuns << '\n';
    out << "inclusive_ns_per_target," << static_cast<double>(elapsedNs) / (iterations * targetCount) << '\n';
    out << "checksum," << QString::number(checksum, 'g', 17) << '\n';
    return 0;
}
