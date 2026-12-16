#include <core/simulation/Simulation.h>
#include <io/DocumentFile.h>
#include <io/ExternalData.h>

#include "ExampleCatalog.h"

#include <QDir>
#include <QElapsedTimer>
#include <QTextStream>

using namespace qds::core;

namespace {

double checksum(const SimulationRun &run)
{
    double result = 0.0;
    for (const RunVariableInfo &variable : run.variables()) {
        if (run.isArraySeries(variable.nameKey())) {
            for (const ArrayValue &value : run.arraySeries(variable.nameKey()))
                for (const double item : value.values())
                    result += item;
        } else {
            for (const double item : run.series(variable.nameKey()))
                result += item;
        }
    }
    return result;
}

} // namespace

int main(int argc, char **argv)
{
    const int repetitions = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 20;
    if (repetitions <= 0)
        return 2;
    QTextStream out(stdout);
    out << "example,repetitions,open_count,compile_count,run_count,samples,open_ms,compile_ms,run_ms,checksum\n";
    for (const QString &fileName : qds::examples::fileNames()) {
        qint64 openNs = 0;
        qint64 compileNs = 0;
        qint64 runNs = 0;
        int samples = 0;
        double totalChecksum = 0.0;
        QElapsedTimer timer;
        for (int index = 0; index < repetitions; ++index) {
            Document document;
            qds::io::Workspace workspace;
            QString error;
            timer.start();
            const bool opened = qds::io::DocumentFile::open(
                QDir(QStringLiteral(QDS_EXAMPLES_DIR)).filePath(fileName), document, workspace, &error);
            openNs += timer.nsecsElapsed();
            if (!opened) {
                QTextStream(stderr) << fileName << ": " << error << '\n';
                return 3;
            }
            timer.restart();
            const SimulationCompileResult compiled = qds::io::compileSimulationWithExternalData(document,
                {QStringLiteral(QDS_EXAMPLES_DIR), {}});
            compileNs += timer.nsecsElapsed();
            if (!compiled.plan) {
                for (const ModelIssue &issue : compiled.issues)
                    QTextStream(stderr) << fileName << ": " << issue.code << ": " << issue.message << '\n';
                return 4;
            }
            timer.restart();
            const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
            runNs += timer.nsecsElapsed();
            if (run.status() != SimulationRunStatus::Completed) {
                QTextStream(stderr) << fileName << ": run failed\n";
                return 5;
            }
            samples = run.times().size();
            totalChecksum += checksum(run);
        }
        out << fileName << ',' << repetitions << ',' << repetitions << ',' << repetitions << ',' << repetitions
            << ',' << samples << ',' << openNs / 1.0e6 << ',' << compileNs / 1.0e6 << ',' << runNs / 1.0e6
            << ',' << QString::number(totalChecksum, 'g', 17) << '\n';
    }
    return 0;
}
