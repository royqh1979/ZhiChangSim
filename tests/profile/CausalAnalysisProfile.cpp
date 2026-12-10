#include <core/CausalAnalysis.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTextStream>

using namespace qds::core;

namespace {

int nodeCount(const CausalNode &node)
{
    int result = 1;
    for (const CausalNode &child : node.children)
        result += nodeCount(child);
    return result;
}

void printResult(QTextStream &output, const char *operation, int iterations, qint64 nanoseconds, int nodes, int pathLength)
{
    output << operation << ',' << iterations << ',' << QString::number(nanoseconds / 1e6, 'f', 3) << ','
           << QString::number(nanoseconds / 1000.0 / iterations, 'f', 3) << ',' << nodes << ',' << pathLength << '\n';
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    const int iterations = argc > 1 ? qMax(1, QString::fromLocal8Bit(argv[1]).toInt()) : 50;
    Document document;
    constexpr int levels = 25;
    constexpr int columns = 25;
    for (int level = 0; level < levels; ++level) {
        for (int column = 0; column < columns; ++column) {
            const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable);
            if (level == 0)
                document.setEquation(id, "1");
            else
                document.setEquation(id, QStringLiteral("Variable%1").arg((level - 1) * columns + column + 1));
        }
    }
    const EntityId first = 1;
    const EntityId last = (levels - 1) * columns + 1;

    QElapsedTimer timer;
    timer.start();
    int causesNodes = 0;
    for (int index = 0; index < iterations; ++index)
        causesNodes = nodeCount(causalTree(document, last, CausalDirection::Causes));
    const qint64 causesTime = timer.nsecsElapsed();

    timer.start();
    int usesNodes = 0;
    for (int index = 0; index < iterations; ++index)
        usesNodes = nodeCount(causalTree(document, first, CausalDirection::Uses));
    const qint64 usesTime = timer.nsecsElapsed();

    timer.start();
    int pathLength = 0;
    for (int index = 0; index < iterations; ++index)
        pathLength = causalChain(document, first, last).size();
    const qint64 chainTime = timer.nsecsElapsed();

    timer.start();
    int chainCount = 0;
    for (int index = 0; index < iterations; ++index) {
        const auto chains = causalChains(document, first, last);
        chainCount = chains.size();
        pathLength = chains.isEmpty() ? 0 : chains.front().size();
    }
    const qint64 allChainsTime = timer.nsecsElapsed();

    QTextStream output(stdout);
    output << "operation,count,total_ms,per_operation_us,result_nodes,path_length\n";
    printResult(output, "causes_tree", iterations, causesTime, causesNodes, 0);
    printResult(output, "uses_tree", iterations, usesTime, usesNodes, 0);
    printResult(output, "causal_chain", iterations, chainTime, 0, pathLength);
    printResult(output, "all_causal_chains", iterations, allChainsTime, chainCount, pathLength);
    return causesNodes == levels && usesNodes == levels && chainCount == 1 && pathLength == levels ? 0 : 2;
}
