#include <core/formula/Analysis.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTextStream>

using namespace qds::core;

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    const int iterations = argc > 1 ? qMax(1, QString::fromLocal8Bit(argv[1]).toInt()) : 50;
    Document document;
    constexpr int variableCount = 500;
    for (int index = 0; index < variableCount; ++index) {
        const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable);
        if (index == 0)
            document.setEquation(id, "1 + Variable2");
        else if (index < 250)
            document.setEquation(id, QStringLiteral("Variable%1").arg(index));
        else
            document.setEquation(id, QStringLiteral("Variable%1 + Variable%2").arg(index).arg(index == 499 ? 1 : index + 1));
    }
    for (int index = 0; index < 250; ++index)
        document.createConnector(kDefaultViewId, index + 1, index + 2);
    for (int index = 250; index < 500; ++index)
        document.createConnector(kDefaultViewId, index + 1, (index + 2) % 500 + 1);

    const AnalysisReport validation = analyzeDocument(document);
    int warnings = 0;
    int notes = 0;
    for (const ModelIssue &issue : validation.issues()) {
        warnings += issue.code == QStringLiteral("connector-not-in-equation") ? 1 : 0;
        notes += issue.code == QStringLiteral("equation-reference-not-connected") ? 1 : 0;
    }
    int dependencyEdges = 0;
    for (auto edge = validation.dependencies().edges().constBegin(); edge != validation.dependencies().edges().constEnd(); ++edge)
        dependencyEdges += edge.value().size();

    QElapsedTimer timer;
    timer.start();
    quint64 checksum = 0;
    for (int index = 0; index < iterations; ++index) {
        const AnalysisReport analysis = analyzeDocument(document);
        checksum += static_cast<quint64>(analysis.issues().size());
    }
    const qint64 elapsed = timer.nsecsElapsed();
    QTextStream output(stdout);
    output << "operation,count,total_ms,per_operation_us,variables,dependency_edges,connectors,warnings,notes,checksum\n";
    output << "full_analysis," << iterations << ',' << QString::number(elapsed / 1e6, 'f', 3) << ','
           << QString::number(elapsed / 1000.0 / iterations, 'f', 3) << ',' << variableCount << ','
           << dependencyEdges << ",500," << warnings << ',' << notes << ',' << checksum << '\n';
    return warnings > 0 && notes > 0 && dependencyEdges == 750 ? 0 : 2;
}
