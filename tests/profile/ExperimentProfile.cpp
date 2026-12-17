#include <core/experiment/Distribution.h>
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
    fixture.values.insert(QStringLiteral("stock"), 10.0);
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

ExperimentSpec makeSpec(ExperimentMode mode, int literalCount, int targetCount, int sampleCount)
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
        spec.sampleCount = sampleCount > 0 ? sampleCount : std::max(4, literalCount * 2);
        spec.designSeed = 42;
    }
    return spec;
}

int expectedCases(const ExperimentSpec &spec)
{
    if (spec.mode == ExperimentMode::Independent)
        return spec.parameters.size() * 2;
    if (spec.mode == ExperimentMode::Cartesian)
        return 1 << spec.parameters.size();
    return spec.sampleCount;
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

int profileZeroParameterRandom(int iterations, int steps, int sampleCount, QTextStream &out)
{
    Document document;
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(output, "Output");
    document.setEquation(output, "RANDOM UNIFORM(0, 1, 0)");
    document.setSimulationSettings({0.0, static_cast<double>(steps), 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    if (!compiled.plan)
        return 10;

    const int caseCount = sampleCount > 0 ? sampleCount : 16;
    ExperimentSpec spec;
    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = caseCount;
    spec.designSeed = 42;
    spec.runSeed = 123456;
    spec.targets = QStringList {QStringLiteral("output")};
    QElapsedTimer timer;
    timer.start();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        const ExperimentMatrixResult matrix = buildExperimentMatrix(spec, {});
        if (!matrix.issues.isEmpty() || matrix.matrix.cases.size() != caseCount)
            return 11;
        for (const SimulationLiteralValues &values : matrix.matrix.cases) {
            if (!values.isEmpty())
                return 12;
        }
    }
    const qint64 matrixNs = timer.nsecsElapsed();
    double resultChecksum = 0.0;
    double distributionChecksum = 0.0;
    qint64 distributionNs = 0;
    int progressNotifications = 0;
#ifdef QDS_PROFILE_EXPERIMENT_TIMING
    resetExperimentProfileTimes();
#endif
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        const ExperimentResult result = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, spec, SimulationLiteralValues {}, {},
            [&progressNotifications](int) { ++progressNotifications; });
        if (result.status != SimulationRunStatus::Completed || result.runCount != caseCount
            || result.cases.size() != caseCount || result.baseline) {
            return 13;
        }
        for (const ExperimentCase &item : result.cases) {
            const TargetSummary summary = item.summaries.value(QStringLiteral("output"));
            resultChecksum += summary.finalValue + summary.averageValue + summary.minimum + summary.maximum;
        }
        QElapsedTimer distributionTimer;
        distributionTimer.start();
        const DistributionResult distribution = analyzeDistribution(result, spec.targets);
        distributionNs += distributionTimer.nsecsElapsed();
        if (distribution.targets.size() != 1 || !distribution.issues.isEmpty())
            return 14;
        const TargetDistribution &target = distribution.targets.front();
        distributionChecksum += target.finalStatistics.mean + target.finalStatistics.p05
            + target.finalStatistics.p50 + target.finalStatistics.p95;
        for (const DistributionTimePoint &point : target.timePoints)
            distributionChecksum += point.mean + point.p50;
    }
    const qint64 totalNs = timer.nsecsElapsed();
    QVector<quint64> phases(static_cast<int>(ExperimentProfilePhase::Count), 0);
#ifdef QDS_PROFILE_EXPERIMENT_TIMING
    phases = experimentProfileTimes();
#endif
    const qint64 storedSeriesValues = static_cast<qint64>(caseCount)
        * compiled.plan->outputVariables().size() * (steps + 1);
    out << "monte_carlo_internal_random_zero_parameters," << iterations << ',' << steps << ",0,1,"
        << caseCount << ',' << caseCount << ',' << static_cast<double>(matrixNs) / iterations << ','
        << static_cast<double>(totalNs) / iterations << ",0,"
        << static_cast<double>(phases[static_cast<int>(ExperimentProfilePhase::Cases)]) / iterations << ','
        << static_cast<double>(phases[static_cast<int>(ExperimentProfilePhase::Summary)]) / iterations << ','
        << static_cast<double>(distributionNs) / iterations << ','
        << static_cast<double>(progressNotifications) / iterations << ',' << storedSeriesValues << ",0,"
        << QString::number(resultChecksum, 'g', 17) << ','
        << QString::number(distributionChecksum, 'g', 17) << '\n';
    return 0;
}

int profileTableDistributions(int iterations, int steps, int literalCount, int targetCount, int sampleCount, QTextStream &out)
{
    ModelFixture fixture = createModel(literalCount, targetCount, steps);
    if (!fixture.compiled.plan)
        return 20;
    const auto addTable = [&fixture](const QString &name, const QVector<double> &y) {
        const EntityId id = fixture.document.createLookup(kDefaultViewId);
        fixture.document.rename(id, name);
        const auto base = LookupDefinition::create({0.8, 1.0, 1.2}, y, LookupKind::Continuous);
        const auto high = LookupDefinition::create({0.4, 0.8, 1.6}, y, LookupKind::Continuous);
        if (!base || !high)
            return false;
        const auto alternatives = LookupAlternatives::create({
            LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
            LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("base"));
        return alternatives && fixture.document.setLookupAlternatives(id, *alternatives);
    };
    if (!addTable(QStringLiteral("frequency_table"), {1.0, 2.0, 1.0})
        || !addTable(QStringLiteral("ecdf_table"), {0.25, 0.75, 1.0})
        || !addTable(QStringLiteral("pdf_table"), {1.0, 2.0, 1.0}))
        return 21;

    ExperimentSpec inlineSpec = makeSpec(ExperimentMode::MonteCarlo, literalCount, targetCount, sampleCount);
    inlineSpec.runSeed = 123456;
    ExperimentSpec referenceSpec = inlineSpec;
    referenceSpec.distributionTables = distributionTableValues(fixture.document);
    ExperimentSpec choiceSpec = referenceSpec;
    for (const ModelElement &element : fixture.document.model().elements()) {
        if (element.kind() == ElementKind::Lookup) {
            choiceSpec.lookupAlternatives.insert(element.nameKey(), static_cast<const Lookup &>(element).alternatives());
            choiceSpec.lookupParameters.push_back({element.nameKey(), element.displayName(), LookupChoiceDistributionSpec {
                WeightedLookupChoices {{QStringLiteral("base"), 1.0}, {QStringLiteral("high"), 1.0}}}});
        }
    }
    const DistributionKind kinds[] {DistributionKind::FrequencyTable, DistributionKind::Ecdf, DistributionKind::PiecewisePdf};
    const QString names[] {QStringLiteral("frequency_table"), QStringLiteral("ecdf_table"), QStringLiteral("pdf_table")};
    const DistributionTable tables[] {
        {{0.8, 1.0, 1.2}, {1.0, 2.0, 1.0}},
        {{0.8, 1.0, 1.2}, {0.25, 0.75, 1.0}},
        {{0.8, 1.0, 1.2}, {1.0, 2.0, 1.0}}
    };
    for (int index = 0; index < inlineSpec.parameters.size(); ++index) {
        DistributionSpec inlineDistribution;
        inlineDistribution.kind = kinds[index % 3];
        inlineDistribution.parameters = {1.0, 0.0};
        inlineDistribution.table = tables[index % 3];
        inlineSpec.parameters[index].source = inlineDistribution;
        DistributionSpec reference = inlineDistribution;
        reference.table = DistributionLookupReference {names[index % 3]};
        referenceSpec.parameters[index].source = reference;
    }
    const int caseCount = inlineSpec.sampleCount;
    const qint64 storedSeriesValues = static_cast<qint64>(caseCount)
        * fixture.compiled.plan->outputVariables().size() * (steps + 1);
    QVector<ExperimentCaseInput> inlineCases;
    double expectedMatrixChecksum = 0.0;
    const ExperimentSpec variants[] {inlineSpec, referenceSpec, choiceSpec};
    for (int variant = 0; variant < 3; ++variant) {
        const ExperimentSpec &spec = variants[variant];
        double matrixChecksum = 0.0;
        QElapsedTimer timer;
        timer.start();
        for (int iteration = 0; iteration < iterations; ++iteration) {
            const ExperimentMatrixResult matrix = buildExperimentMatrix(spec, fixture.values);
            if (!matrix.issues.isEmpty() || matrix.matrix.cases.size() != caseCount)
                return 22;
            if (variant == 0 && iteration == 0)
                inlineCases = matrix.matrix.cases;
            if (variant == 1 && iteration == 0 && matrix.matrix.cases != inlineCases)
                return 23;
            if (variant == 2 && iteration == 0) {
                int choiceCount = 0;
                QSet<QString> observed;
                for (const ExperimentCaseInput &input : matrix.matrix.cases) {
                    choiceCount += input.lookupChoices.size();
                    for (const SimulationRunLookupChoice &choice : input.lookupChoices)
                        observed.insert(choice.choiceKey);
                }
                if (choiceCount != caseCount * 3 || !observed.contains(QStringLiteral("base"))
                    || !observed.contains(QStringLiteral("high")))
                    return 27;
            }
            for (const SimulationLiteralValues &values : matrix.matrix.cases)
                for (const ExperimentParameter &parameter : spec.parameters)
                    matrixChecksum += values.value(parameter.nameKey);
        }
        const qint64 matrixNs = timer.nsecsElapsed();
        if (variant == 0)
            expectedMatrixChecksum = matrixChecksum;
        else if (variant == 1 && matrixChecksum != expectedMatrixChecksum)
            return 24;

        double resultChecksum = 0.0;
        double distributionChecksum = 0.0;
        qint64 distributionNs = 0;
        int progressNotifications = 0;
        timer.restart();
        for (int iteration = 0; iteration < iterations; ++iteration) {
            const ExperimentResult result = evaluateExperiment(*fixture.compiled.plan, *fixture.compiled.dataSnapshot,
                *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, spec, fixture.values, {},
                [&progressNotifications](int) { ++progressNotifications; });
            if (result.status != SimulationRunStatus::Completed || result.cases.size() != caseCount)
                return 25;
            for (const ExperimentCase &item : result.cases) {
                for (const QString &target : spec.targets) {
                    const TargetSummary summary = item.summaries.value(target);
                    resultChecksum += summary.finalValue + summary.averageValue + summary.minimum + summary.maximum;
                }
            }
            QElapsedTimer distributionTimer;
            distributionTimer.start();
            const DistributionResult distribution = analyzeDistribution(result, spec.targets);
            distributionNs += distributionTimer.nsecsElapsed();
            if (distribution.targets.size() != targetCount || !distribution.issues.isEmpty())
                return 26;
            for (const TargetDistribution &target : distribution.targets) {
                distributionChecksum += target.finalStatistics.mean + target.finalStatistics.p05
                    + target.finalStatistics.p50 + target.finalStatistics.p95;
            }
        }
        const qint64 totalNs = timer.nsecsElapsed();
        out << (variant == 0 ? "monte_carlo_table_inline" : variant == 1 ? "monte_carlo_table_lookup" : "monte_carlo_lookup_choices") << ','
            << iterations << ',' << steps << ',' << literalCount << ',' << targetCount << ','
            << caseCount << ',' << caseCount << ',' << static_cast<double>(matrixNs) / iterations << ','
            << static_cast<double>(totalNs) / iterations << ",0,0,0,"
            << static_cast<double>(distributionNs) / iterations << ','
            << static_cast<double>(progressNotifications) / iterations << ',' << storedSeriesValues << ','
            << QString::number(matrixChecksum, 'g', 17) << ',' << QString::number(resultChecksum, 'g', 17) << ','
            << QString::number(distributionChecksum, 'g', 17) << '\n';
    }
    return 0;
}

int main(int argc, char **argv)
{
    const int iterations = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 10;
    const int steps = argc > 2 ? QString::fromLocal8Bit(argv[2]).toInt() : 1000;
    const int literalCount = argc > 3 ? QString::fromLocal8Bit(argv[3]).toInt() : 8;
    const int targetCount = argc > 4 ? QString::fromLocal8Bit(argv[4]).toInt() : 4;
    const int sampleCount = argc > 5 ? QString::fromLocal8Bit(argv[5]).toInt() : 0;
    if (iterations <= 0 || steps <= 0 || literalCount <= 0 || literalCount > 10 || targetCount <= 0
        || sampleCount < 0)
        return 2;
    ModelFixture fixture = createModel(literalCount, targetCount, steps);
    if (!fixture.compiled.plan)
        return 3;
    QTextStream out(stdout);
    out << "mode,iterations,steps,literals,targets,cases,runs_per_iteration,matrix_ns_per_iteration,"
        << "total_inclusive_ns_per_iteration,baseline_ns_per_iteration,cases_ns_per_iteration,summary_ns_per_iteration,"
        << "distribution_ns_per_iteration,progress_notifications_per_iteration,stored_series_values_per_iteration,"
        << "matrix_checksum,result_checksum,distribution_checksum\n";
    for (const ExperimentMode mode : {ExperimentMode::Independent, ExperimentMode::Cartesian,
             ExperimentMode::MonteCarlo, ExperimentMode::LatinHypercube}) {
        const ExperimentSpec spec = makeSpec(mode, literalCount, targetCount, sampleCount);
        const int caseCount = expectedCases(spec);
        const bool hasBaseline = mode == ExperimentMode::Independent || mode == ExperimentMode::Cartesian;
        const int runCount = caseCount + (hasBaseline ? 1 : 0);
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
        double distributionChecksum = 0.0;
        qint64 distributionNs = 0;
        int progressNotifications = 0;
#ifdef QDS_PROFILE_EXPERIMENT_TIMING
        resetExperimentProfileTimes();
#endif
        timer.restart();
        for (int iteration = 0; iteration < iterations; ++iteration) {
            const ExperimentResult result = evaluateExperiment(*fixture.compiled.plan, *fixture.compiled.dataSnapshot, *fixture.compiled.dataOptions, *fixture.compiled.lookupValues, spec, fixture.values, {},
                [&progressNotifications](int) { ++progressNotifications; });
            if (result.status != SimulationRunStatus::Completed || result.runCount != runCount
                || result.cases.size() != caseCount || static_cast<bool>(result.baseline) != hasBaseline) {
                for (const ModelIssue &issue : result.issues)
                    QTextStream(stderr) << issue.code << ':' << issue.message << '\n';
                return 5;
            }
            if (result.baseline)
                resultChecksum += result.baseline->series("stock").back();
            for (const ExperimentCase &item : result.cases) {
                for (const QString &target : spec.targets) {
                    const TargetSummary summary = item.summaries.value(target);
                    resultChecksum += summary.finalValue + summary.averageValue + summary.minimum + summary.maximum;
                }
            }
            QElapsedTimer distributionTimer;
            distributionTimer.start();
            const DistributionResult distribution = analyzeDistribution(result, spec.targets);
            distributionNs += distributionTimer.nsecsElapsed();
            if (distribution.targets.size() != targetCount || !distribution.issues.isEmpty())
                return 6;
            for (const TargetDistribution &target : distribution.targets) {
                distributionChecksum += target.finalStatistics.mean + target.finalStatistics.p05
                    + target.finalStatistics.p50 + target.finalStatistics.p95;
                for (const DistributionTimePoint &point : target.timePoints)
                    distributionChecksum += point.mean + point.p50;
            }
        }
        const qint64 totalNs = timer.nsecsElapsed();
        QVector<quint64> phases(static_cast<int>(ExperimentProfilePhase::Count), 0);
#ifdef QDS_PROFILE_EXPERIMENT_TIMING
        phases = experimentProfileTimes();
#endif
        const qint64 storedSeriesValues = static_cast<qint64>(caseCount)
            * fixture.compiled.plan->outputVariables().size() * (steps + 1);
        out << modeName(mode) << ',' << iterations << ',' << steps << ',' << literalCount << ',' << targetCount << ','
            << caseCount << ',' << runCount << ',' << static_cast<double>(matrixNs) / iterations << ','
            << static_cast<double>(totalNs) / iterations << ','
            << static_cast<double>(phases[static_cast<int>(ExperimentProfilePhase::Baseline)]) / iterations << ','
            << static_cast<double>(phases[static_cast<int>(ExperimentProfilePhase::Cases)]) / iterations << ','
            << static_cast<double>(phases[static_cast<int>(ExperimentProfilePhase::Summary)]) / iterations << ','
            << static_cast<double>(distributionNs) / iterations << ','
            << static_cast<double>(progressNotifications) / iterations << ',' << storedSeriesValues << ','
            << QString::number(matrixChecksum, 'g', 17) << ',' << QString::number(resultChecksum, 'g', 17) << ','
            << QString::number(distributionChecksum, 'g', 17) << '\n';
    }
    const int randomResult = profileZeroParameterRandom(iterations, steps, sampleCount, out);
    if (randomResult != 0)
        return randomResult;
    return profileTableDistributions(iterations, steps, literalCount, targetCount, sampleCount, out);
}
