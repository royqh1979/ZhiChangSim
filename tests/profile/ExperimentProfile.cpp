#include <core/experiment/Experiment.h>

#include <QElapsedTimer>
#include <QTextStream>

#include <algorithm>

using namespace qds::core;

struct ModelFixture {
    Document document;
    SimulationCompileResult compiled;
    SimulationLiteralValues values;
};

ModelFixture createModel(int literalCount, int targetCount, int steps)
{
    ModelFixture fixture;
    const EntityId stock = fixture.document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = fixture.document.createCloud(kDefaultViewId);
    const EntityId flow = fixture.document.createFlow(kDefaultViewId, cloud, stock);
    fixture.document.rename(stock, "Stock");
    fixture.document.setInitialEquation(stock, "10");
    QStringList flowTerms;
    for (int index = 0; index < literalCount; ++index) {
        const EntityId literal = fixture.document.createVariable(kDefaultViewId, ElementKind::Variable);
        const QString name = QStringLiteral("Literal%1").arg(index + 1);
        fixture.document.rename(literal, name);
        fixture.document.setEquation(literal, "1");
        fixture.values.insert(QStringLiteral("literal%1").arg(index + 1), 1.0);
        flowTerms.push_back(QStringLiteral("literal%1").arg(index + 1));
    }
    fixture.document.setEquation(flow, flowTerms.join(QStringLiteral(" + ")));
    for (int index = 0; index < targetCount; ++index) {
        const EntityId target = fixture.document.createVariable(kDefaultViewId, ElementKind::Variable);
        fixture.document.rename(target, QStringLiteral("Target%1").arg(index + 1));
        fixture.document.setEquation(target, QStringLiteral("stock * %1 + literal%2")
            .arg(index + 1).arg(index % literalCount + 1));
    }
    fixture.document.setSimulationSettings({0.0, static_cast<double>(steps), 1.0, 1.0});
    fixture.compiled = compileSimulation(fixture.document);
    return fixture;
}

ExperimentSpec makeSpec(ExperimentMode mode, int literalCount, int targetCount)
{
    ExperimentSpec spec;
    spec.mode = mode;
    for (int index = 0; index < literalCount; ++index) {
        const QString nameKey = QStringLiteral("literal%1").arg(index + 1);
        const QString displayName = QStringLiteral("Literal%1").arg(index + 1);
        if (mode == ExperimentMode::MonteCarlo || mode == ExperimentMode::LatinHypercube)
            spec.parameters.push_back({nameKey, displayName, SimulationRange {1.0, 1.2, 0.1}});
        else
            spec.parameters.push_back({nameKey, displayName, ParameterValues {1.0, 1.2}});
    }
    for (int index = 0; index < targetCount; ++index)
        spec.targets.push_back(QStringLiteral("target%1").arg(index + 1));
    if (mode == ExperimentMode::MonteCarlo || mode == ExperimentMode::LatinHypercube) {
        spec.sampleCount = std::max(4, literalCount * 2);
        spec.designSeed = 42;
    }
    return spec;
}

int expectedCases(ExperimentMode mode, int literalCount)
{
    if (mode == ExperimentMode::Independent)
        return literalCount * 2;
    if (mode == ExperimentMode::Cartesian)
        return 1 << literalCount;
    return std::max(4, literalCount * 2);
}

const char *modeName(ExperimentMode mode)
{
    switch (mode) {
    case ExperimentMode::Independent: return "independent";
    case ExperimentMode::Cartesian: return "cartesian";
    case ExperimentMode::MonteCarlo: return "monte_carlo";
    case ExperimentMode::LatinHypercube: return "latin_hypercube";
    }
    return "unknown";
}

int main(int argc, char **argv)
{
    const int iterations = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 10;
    const int steps = argc > 2 ? QString::fromLocal8Bit(argv[2]).toInt() : 1000;
    const int literalCount = argc > 3 ? QString::fromLocal8Bit(argv[3]).toInt() : 8;
    const int targetCount = argc > 4 ? QString::fromLocal8Bit(argv[4]).toInt() : 4;
    if (iterations <= 0 || steps <= 0 || literalCount <= 0 || literalCount > 10 || targetCount <= 0)
        return 2;
    ModelFixture fixture = createModel(literalCount, targetCount, steps);
    if (!fixture.compiled.plan)
        return 3;
    QTextStream out(stdout);
    out << "mode,iterations,steps,literals,targets,cases,runs_per_iteration,matrix_ns_per_iteration,"
        << "total_inclusive_ns_per_iteration,baseline_ns_per_iteration,cases_ns_per_iteration,summary_ns_per_iteration,"
        << "matrix_checksum,result_checksum\n";
    for (const ExperimentMode mode : {ExperimentMode::Independent, ExperimentMode::Cartesian,
             ExperimentMode::MonteCarlo, ExperimentMode::LatinHypercube}) {
        const ExperimentSpec spec = makeSpec(mode, literalCount, targetCount);
        const int caseCount = expectedCases(mode, literalCount);
        double matrixChecksum = 0.0;
        QElapsedTimer timer;
        timer.start();
        for (int iteration = 0; iteration < iterations; ++iteration) {
            const ExperimentMatrixResult matrix = buildExperimentMatrix(spec, fixture.values);
            if (!matrix.issues.isEmpty() || matrix.matrix.cases.size() != caseCount)
                return 4;
            for (const SimulationLiteralValues &values : matrix.matrix.cases)
                for (const ExperimentParameter &parameter : spec.parameters)
                    matrixChecksum += values.value(parameter.nameKey);
        }
        const qint64 matrixNs = timer.nsecsElapsed();
        double resultChecksum = 0.0;
#ifdef QDS_PROFILE_EXPERIMENT_TIMING
        resetExperimentProfileTimes();
#endif
        timer.restart();
        for (int iteration = 0; iteration < iterations; ++iteration) {
            const ExperimentResult result = evaluateExperiment(*fixture.compiled.plan, spec, fixture.values);
            if (result.status != SimulationRunStatus::Completed || result.runCount != caseCount + 1
                || result.cases.size() != caseCount) {
                for (const ModelIssue &issue : result.issues)
                    QTextStream(stderr) << issue.code << ':' << issue.message << '\n';
                return 5;
            }
            resultChecksum += result.baseline->series("stock").back();
            for (const ExperimentCase &item : result.cases) {
                for (const QString &target : spec.targets) {
                    const TargetSummary summary = item.summaries.value(target);
                    resultChecksum += summary.finalValue + summary.averageValue + summary.minimum + summary.maximum;
                }
            }
        }
        const qint64 totalNs = timer.nsecsElapsed();
        QVector<quint64> phases(static_cast<int>(ExperimentProfilePhase::Count), 0);
#ifdef QDS_PROFILE_EXPERIMENT_TIMING
        phases = experimentProfileTimes();
#endif
        out << modeName(mode) << ',' << iterations << ',' << steps << ',' << literalCount << ',' << targetCount << ','
            << caseCount << ',' << caseCount + 1 << ',' << static_cast<double>(matrixNs) / iterations << ','
            << static_cast<double>(totalNs) / iterations << ','
            << static_cast<double>(phases[static_cast<int>(ExperimentProfilePhase::Baseline)]) / iterations << ','
            << static_cast<double>(phases[static_cast<int>(ExperimentProfilePhase::Cases)]) / iterations << ','
            << static_cast<double>(phases[static_cast<int>(ExperimentProfilePhase::Summary)]) / iterations << ','
            << QString::number(matrixChecksum, 'g', 17) << ',' << QString::number(resultChecksum, 'g', 17) << '\n';
    }
    return 0;
}
