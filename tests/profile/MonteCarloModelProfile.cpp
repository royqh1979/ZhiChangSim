#include <core/experiment/Distribution.h>
#include <core/experiment/Experiment.h>
#include <core/formula/Formula.h>
#include <io/DocumentFile.h>
#include <io/MdlFile.h>

#include <QElapsedTimer>
#include <QFileInfo>
#include <QTextStream>

using namespace qds::core;

namespace {

bool loadDocument(const QString &path, Document &document, QString &error)
{
    if (QFileInfo(path).suffix().compare(QStringLiteral("qds"), Qt::CaseInsensitive) == 0) {
        qds::io::Workspace workspace;
        return qds::io::DocumentFile::open(path, document, workspace, &error);
    }
    return qds::io::MdlFile::importFile(path, document, &error);
}

double checksum(const DistributionResult &result)
{
    double value = 0.0;
    for (const TargetDistribution &target : result.targets) {
        value += target.finalStatistics.mean + target.finalStatistics.p05 + target.finalStatistics.p50
            + target.finalStatistics.p95;
        for (const DistributionTimePoint &point : target.timePoints)
            value += point.mean + point.p50;
    }
    return value;
}

} // namespace

int main(int argc, char **argv)
{
    const int sampleCount = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 50000;
    const QString path = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QStringLiteral(QDS_WFINV_MDL_PATH);
    if (sampleCount <= 0)
        return 2;
    Document document;
    QString error;
    if (!loadDocument(path, document, error)) {
        QTextStream(stderr) << error << '\n';
        return 3;
    }
    const SimulationCompileResult compiled = compileSimulation(document);
    if (!compiled.plan)
        return 4;
    ExperimentSpec spec;
    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = sampleCount;
    spec.designSeed = 42;
    SimulationLiteralValues baseValues;
    for (const ModelElement &element : document.model().elements()) {
        if (document.isScalarLiteralVariable(element.id())) {
            const std::optional<double> value = numericLiteralValue(element.formula());
            if (!value)
                return 5;
            baseValues.insert(element.nameKey(), *value);
            DistributionSpec distribution {DistributionKind::Fixed, {*value}};
            if (element.nameKey() == QStringLiteral("productivity"))
                distribution = {DistributionKind::Uniform, {0.0, 2.0}};
            spec.parameters.push_back({element.nameKey(), element.displayName(), distribution});
        }
        if ((element.kind() == ElementKind::Stock || element.kind() == ElementKind::Variable
                || element.kind() == ElementKind::Flow) && element.dimensions().isEmpty())
            spec.targets.push_back(element.nameKey());
    }
    QElapsedTimer timer;
    timer.start();
    const ExperimentResult result = evaluateExperiment(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, spec, baseValues);
    const qint64 runNs = timer.nsecsElapsed();
    if (result.status != SimulationRunStatus::Completed || result.runCount != sampleCount || result.baseline)
        return 6;
    timer.restart();
    const DistributionResult all = analyzeDistribution(result, spec.targets);
    const qint64 allNs = timer.nsecsElapsed();
    timer.restart();
    const DistributionResult single = analyzeDistribution(result, {QStringLiteral("inventory")});
    const qint64 singleNs = timer.nsecsElapsed();
    if (all.targets.size() != spec.targets.size() || single.targets.size() != 1
        || !all.issues.isEmpty() || !single.issues.isEmpty())
        return 7;
    QTextStream out(stdout);
    out << "sample_count,targets,time_points,run_ms,all_targets_ms,single_target_ms,all_checksum,single_checksum\n";
    out << sampleCount << ',' << spec.targets.size() << ',' << all.targets.front().timePoints.size() << ','
        << runNs / 1.0e6 << ',' << allNs / 1.0e6 << ',' << singleNs / 1.0e6 << ','
        << QString::number(checksum(all), 'g', 17) << ',' << QString::number(checksum(single), 'g', 17) << '\n';
    return 0;
}
