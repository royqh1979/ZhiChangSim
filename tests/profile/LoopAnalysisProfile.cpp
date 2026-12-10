#include <core/LoopAnalysis.h>
#include <core/formula/Analysis.h>

#include "CausalGraph.h"

#include <QElapsedTimer>
#include <QTextStream>

using namespace qds::core;

namespace {

QString variableName(int index)
{
    return QStringLiteral("V%1").arg(index, 3, 10, QChar('0'));
}

Document createDocument(QVector<EntityId> &variables, EntityId &stock)
{
    Document document;
    variables.reserve(497);
    for (int index = 0; index < 497; ++index) {
        const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.rename(id, variableName(index));
        variables.push_back(id);
    }
    document.setEquation(variables[0], "V001");
    for (int index = 1; index < variables.size(); ++index)
        document.setEquation(variables[index], variableName(index - 1));
    document.setEquation(variables[1], "-V000");
    document.setEquation(variables[2], "V001+V003");
    document.setEquation(variables[3], "V002");
    document.setEquation(variables[4], "ABS(V005)");
    document.setEquation(variables[5], "V004");

    stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    document.rename(stock, "Stock");
    document.setInitialEquation(stock, "100");
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId inflow = document.createFlow(kDefaultViewId, cloud, stock);
    const EntityId outflow = document.createFlow(kDefaultViewId, stock, cloud);
    document.rename(inflow, "Inflow");
    document.rename(outflow, "Outflow");
    document.setEquation(inflow, "Stock");
    document.setEquation(outflow, "Stock");
    return document;
}

Document createSketchDocument(QVector<EntityId> &variables, EntityId &stock)
{
    Document document;
    variables.reserve(497);
    for (int index = 0; index < 497; ++index) {
        const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.rename(id, variableName(index));
        variables.push_back(id);
    }
    for (int index = 1; index < variables.size(); ++index) {
        const ConnectorPolarity polarity = index == 5 ? ConnectorPolarity::None : ConnectorPolarity::Positive;
        document.createConnector(kDefaultViewId, variables[index - 1], variables[index], polarity);
    }
    document.createConnector(kDefaultViewId, variables[1], variables[0], ConnectorPolarity::Negative);
    document.createConnector(kDefaultViewId, variables[3], variables[2], ConnectorPolarity::Positive);
    document.createConnector(kDefaultViewId, variables[5], variables[4], ConnectorPolarity::Positive);

    stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    document.rename(stock, "Stock");
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId inflow = document.createFlow(kDefaultViewId, cloud, stock);
    const EntityId outflow = document.createFlow(kDefaultViewId, stock, cloud);
    document.rename(inflow, "Inflow");
    document.rename(outflow, "Outflow");
    document.createConnector(kDefaultViewId, stock, inflow, ConnectorPolarity::Positive);
    document.createConnector(kDefaultViewId, inflow, stock, ConnectorPolarity::Positive);
    document.createConnector(kDefaultViewId, stock, outflow, ConnectorPolarity::Positive);
    document.createConnector(kDefaultViewId, outflow, stock, ConnectorPolarity::Negative);
    return document;
}

qulonglong loopChecksum(const LoopAnalysisResult &result)
{
    qulonglong checksum = result.truncated ? 31 : 0;
    for (const ModelLoop &loop : result.loops) {
        checksum += static_cast<qulonglong>(loop.path.size()) * 37 + static_cast<int>(loop.polarity) * 41;
        for (const LoopLink &link : loop.links)
            checksum += link.source * 43 + link.target * 47 + static_cast<int>(link.polarity) * 53;
    }
    return checksum;
}

qulonglong semanticChecksum(const Document &document, const LoopAnalysisResult &result)
{
    qulonglong checksum = result.truncated ? 31 : 0;
    for (const ModelLoop &loop : result.loops) {
        checksum += static_cast<qulonglong>(loop.path.size()) * 37 + static_cast<int>(loop.polarity) * 41;
        for (const LoopLink &link : loop.links) {
            const ModelElement *source = dynamic_cast<const ModelElement *>(document.find(link.source));
            const ModelElement *target = dynamic_cast<const ModelElement *>(document.find(link.target));
            checksum += qHash(source ? source->displayName() : QString()) * 43
                + qHash(target ? target->displayName() : QString()) * 47 + static_cast<int>(link.polarity) * 53;
        }
    }
    return checksum;
}

void printResult(const char *operation, int count, qint64 nanoseconds, int loops, int enumerated, qulonglong checksum)
{
    QTextStream(stdout) << operation << ',' << count << ',' << nanoseconds / 1e6 << ','
                        << nanoseconds / 1000.0 / count << ',' << loops << ',' << enumerated << ',' << checksum << "\n";
}

} // namespace

int main(int argc, char **argv)
{
    const int iterations = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 100;
    if (iterations <= 0)
        return 1;
    QVector<EntityId> variables;
    EntityId stock = 0;
    Document document = createDocument(variables, stock);
    QVector<EntityId> sketchVariables;
    EntityId sketchStock = 0;
    Document sketchDocument = createSketchDocument(sketchVariables, sketchStock);
    QElapsedTimer timer;

    qulonglong analysisChecksum = 0;
    timer.start();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        const AnalysisReport analysis = analyzeDocument(document);
        qulonglong edges = 0;
        for (auto edge = analysis.dependencies().edges().constBegin(); edge != analysis.dependencies().edges().constEnd(); ++edge)
            edges += edge.value().size();
        analysisChecksum += edges;
    }
    printResult("analysis", iterations, timer.nsecsElapsed(), 0, 0, analysisChecksum);

    qulonglong fullChecksum = 0;
    LoopAnalysisResult full;
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        full = analyzeLoops(document, 0, 50, LoopAnalysisSource::Equations, kDefaultViewId);
        fullChecksum += loopChecksum(full);
    }
    printResult("loop_analysis", iterations, timer.nsecsElapsed(), full.loops.size(), full.enumeratedLoops, fullChecksum);

    qulonglong selectedChecksum = 0;
    LoopAnalysisResult selected;
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        selected = analyzeLoops(document, stock, 50, LoopAnalysisSource::Equations, kDefaultViewId);
        selectedChecksum += loopChecksum(selected);
    }
    printResult("selected_loop_analysis", iterations, timer.nsecsElapsed(), selected.loops.size(), selected.enumeratedLoops, selectedChecksum);

    qulonglong polarityChecksum = 0;
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        for (const ModelElement &element : document.model().elements()) {
            const auto polarities = inferCausalPolarities(document, element.id());
            polarityChecksum += polarities.size();
            for (auto entry = polarities.constBegin(); entry != polarities.constEnd(); ++entry)
                polarityChecksum += entry.key() * 59 + static_cast<int>(entry.value()) * 61;
        }
    }
    printResult("polarity_mapping", iterations, timer.nsecsElapsed(), 0, 0, polarityChecksum);

    qulonglong truncatedChecksum = 0;
    LoopAnalysisResult truncated;
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        truncated = analyzeLoops(document, 0, 2, LoopAnalysisSource::Equations, kDefaultViewId);
        truncatedChecksum += loopChecksum(truncated);
    }
    printResult("truncated_analysis", iterations, timer.nsecsElapsed(), truncated.loops.size(), truncated.enumeratedLoops, truncatedChecksum);

    qulonglong sketchGraphChecksum = 0;
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        const CausalGraph graph = buildSketchCausalGraph(sketchDocument, kDefaultViewId);
        sketchGraphChecksum += graph.links.size();
    }
    printResult("sketch_graph_build", iterations, timer.nsecsElapsed(), 0, 0, sketchGraphChecksum);

    qulonglong sketchFullChecksum = 0;
    LoopAnalysisResult sketchFull;
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        sketchFull = analyzeLoops(sketchDocument, 0, 50, LoopAnalysisSource::Sketch, kDefaultViewId);
        sketchFullChecksum += loopChecksum(sketchFull);
    }
    printResult("sketch_loop_analysis", iterations, timer.nsecsElapsed(), sketchFull.loops.size(), sketchFull.enumeratedLoops, sketchFullChecksum);

    qulonglong sketchSelectedChecksum = 0;
    LoopAnalysisResult sketchSelected;
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        sketchSelected = analyzeLoops(sketchDocument, sketchStock, 50, LoopAnalysisSource::Sketch, kDefaultViewId);
        sketchSelectedChecksum += loopChecksum(sketchSelected);
    }
    printResult("sketch_selected_loop_analysis", iterations, timer.nsecsElapsed(), sketchSelected.loops.size(), sketchSelected.enumeratedLoops, sketchSelectedChecksum);

    int reinforcing = 0;
    int balancing = 0;
    int unknown = 0;
    for (const ModelLoop &loop : full.loops) {
        reinforcing += loop.polarity == LoopPolarity::Positive ? 1 : 0;
        balancing += loop.polarity == LoopPolarity::Negative ? 1 : 0;
        unknown += loop.polarity == LoopPolarity::Unknown ? 1 : 0;
    }
    const bool valid = analysisChecksum > 0 && full.loops.size() == 5 && full.enumeratedLoops == 5
        && !full.truncated && selected.loops.size() == 2 && selected.enumeratedLoops == 2 && truncated.loops.size() == 2
        && truncated.enumeratedLoops == 3 && truncated.truncated && polarityChecksum > 0
        && sketchGraphChecksum == static_cast<qulonglong>(503) * iterations
        && sketchFull.loops.size() == 5 && sketchFull.enumeratedLoops == 5
        && semanticChecksum(document, full) == semanticChecksum(sketchDocument, sketchFull)
        && sketchSelected.loops.size() == 2 && sketchSelected.enumeratedLoops == 2
        && semanticChecksum(document, selected) == semanticChecksum(sketchDocument, sketchSelected)
        && reinforcing == 2 && balancing == 2 && unknown == 1;
    if (!valid) {
        QTextStream(stderr) << "validation failed: full=" << full.loops.size() << ", selected=" << selected.loops.size()
                            << ", truncated=" << truncated.loops.size() << ", R=" << reinforcing
                            << ", B=" << balancing << ", unknown=" << unknown << "\n";
        return 2;
    }
    return 0;
}
