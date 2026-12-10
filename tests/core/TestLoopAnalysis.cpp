#include <core/LoopAnalysis.h>

#include <QtTest>

using namespace qds::core;

namespace {

class TestLoopAnalysis : public QObject
{
    Q_OBJECT

private slots:
    void polarityArithmetic();
    void polarityFunctions();
    void polarityArraysAndMacros();
    void loopEnumerationAndPolarity();
    void loopLimitAndMultipleCycles();
    void stronglyConnectedComponentsAndSelectedWork();
    void sketchLoopsAndPolarity();
    void sketchAndEquationsRemainSeparate();
    void stockFlowPolarityAndInitialExclusion();
};

LoopPolarity polarity(const Document &document, EntityId source, EntityId target)
{
    return inferCausalPolarities(document, target).value(source, LoopPolarity::Unknown);
}

const ModelLoop *findLoop(const LoopAnalysisResult &result, const QVector<EntityId> &path)
{
    for (const ModelLoop &loop : result.loops) {
        if (loop.path == path)
            return &loop;
    }
    return nullptr;
}

void TestLoopAnalysis::polarityArithmetic()
{
    Document document;
    const EntityId x = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId y = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(x, "X");
    document.rename(y, "Y");
    const EntityId positive = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId negative = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(positive, "P");
    document.rename(negative, "N");
    document.setEquation(positive, "2");
    document.setEquation(negative, "-2");
    const QVector<QPair<QString, LoopPolarity>> cases {
        {"X", LoopPolarity::Positive},
        {"-X", LoopPolarity::Negative},
        {"2+X", LoopPolarity::Positive},
        {"2-X", LoopPolarity::Negative},
        {"X+X", LoopPolarity::Positive},
        {"X-X", LoopPolarity::Unknown},
        {"X*2", LoopPolarity::Positive},
        {"2*X", LoopPolarity::Positive},
        {"X*-2", LoopPolarity::Negative},
        {"X/2", LoopPolarity::Positive},
        {"X/-2", LoopPolarity::Negative},
        {"2/X", LoopPolarity::Negative},
        {"-2/X", LoopPolarity::Positive},
        {"X/P", LoopPolarity::Positive},
        {"P/X", LoopPolarity::Negative},
        {"X/N", LoopPolarity::Negative},
        {"N/X", LoopPolarity::Positive},
        {"X*Y", LoopPolarity::Unknown},
        {"X*0", LoopPolarity::Unknown},
        {"POWER(X,1)", LoopPolarity::Positive},
        {"POWER(X,2)", LoopPolarity::Unknown}
    };
    int number = 0;
    for (const auto &entry : cases) {
        const EntityId target = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.rename(target, QStringLiteral("T%1").arg(++number));
        document.setEquation(target, entry.first);
        const LoopPolarity actual = polarity(document, x, target);
        QVERIFY2(actual == entry.second, qPrintable(QStringLiteral("%1: actual=%2 expected=%3")
            .arg(entry.first).arg(static_cast<int>(actual)).arg(static_cast<int>(entry.second))));
    }
    const EntityId independent = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setEquation(independent, "1");
    QVERIFY(inferCausalPolarities(document, independent).isEmpty());
}

void TestLoopAnalysis::polarityFunctions()
{
    Document document;
    const EntityId x = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(x, "X");
    const QVector<QPair<QString, LoopPolarity>> cases {
        {"MIN(X,2)", LoopPolarity::Positive},
        {"MAX(X,2)", LoopPolarity::Positive},
        {"SUM(X)", LoopPolarity::Positive},
        {"MEAN(X)", LoopPolarity::Positive},
        {"MEDIAN(X)", LoopPolarity::Positive},
        {"EXP(X)", LoopPolarity::Positive},
        {"LN(X)", LoopPolarity::Positive},
        {"LOG10(X)", LoopPolarity::Positive},
        {"SQRT(X)", LoopPolarity::Positive},
        {"ARCTAN(X)", LoopPolarity::Positive},
        {"TANH(X)", LoopPolarity::Positive},
        {"ARCCOS(X)", LoopPolarity::Negative},
        {"DELAY3(X,2,1)", LoopPolarity::Positive},
        {"SMOOTH(X,2)", LoopPolarity::Positive},
        {"DELAY3(1,X,1)", LoopPolarity::Unknown},
        {"ABS(X)", LoopPolarity::Unknown},
        {"SIN(X)", LoopPolarity::Unknown},
        {"STDV(X)", LoopPolarity::Unknown},
        {"IF_THEN_ELSE(X,1,2)", LoopPolarity::Unknown},
        {"XIDZ(X,1)", LoopPolarity::Unknown}
    };
    int number = 0;
    for (const auto &entry : cases) {
        const EntityId target = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.rename(target, QStringLiteral("T%1").arg(++number));
        document.setEquation(target, entry.first);
        QCOMPARE(polarity(document, x, target), entry.second);
    }
}

void TestLoopAnalysis::polarityArraysAndMacros()
{
    Document document;
    const EntityId x = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId target = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(x, "X");
    QVERIFY(document.defineDimension("D", 2));
    QVERIFY(document.setDimensions(target, {"D"}));
    document.setEquation(target, "-X");
    QCOMPARE(polarity(document, x, target), LoopPolarity::Unknown);

    const EntityId macroTarget = document.createVariable(kDefaultViewId, ElementKind::Variable);
    MacroDefinitionData macro;
    macro.displayName = "evaluate";
    macro.parameters.push_back({"x", {}});
    macro.equations.push_back({"evaluate", "-x"});
    QVERIFY(document.defineMacro(macro));
    document.setEquation(macroTarget, "evaluate(X)");
    QCOMPARE(polarity(document, x, macroTarget), LoopPolarity::Unknown);
}

void TestLoopAnalysis::loopEnumerationAndPolarity()
{
    Document document;
    const EntityId a = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId b = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId c = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId d = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId e = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(a, "A");
    document.rename(b, "B");
    document.rename(c, "C");
    document.rename(d, "D");
    document.rename(e, "E");
    document.setEquation(a, "-B");
    document.setEquation(b, "A");
    document.setEquation(c, "D");
    document.setEquation(d, "C");
    document.setEquation(e, "-E");

    const LoopAnalysisResult result = analyzeLoops(document, 0, 50, LoopAnalysisSource::Equations, kDefaultViewId);
    QCOMPARE(result.loops.size(), 3);
    QCOMPARE(result.enumeratedLoops, 3);
    QVERIFY(!result.truncated);
    const ModelLoop *balancing = findLoop(result, {a, b});
    const ModelLoop *reinforcing = findLoop(result, {c, d});
    const ModelLoop *self = findLoop(result, {e});
    QVERIFY(balancing && reinforcing && self);
    QCOMPARE(balancing->polarity, LoopPolarity::Negative);
    QCOMPARE(balancing->links.size(), 2);
    QCOMPARE(balancing->links[0].polarity, LoopPolarity::Positive);
    QCOMPARE(balancing->links[1].polarity, LoopPolarity::Negative);
    QCOMPARE(balancing->links[1].source, b);
    QCOMPARE(balancing->links[1].target, a);
    QCOMPARE(reinforcing->polarity, LoopPolarity::Positive);
    QCOMPARE(self->polarity, LoopPolarity::Negative);
    QCOMPARE(self->links.size(), 1);
    QCOMPARE(self->links[0].source, e);
    QCOMPARE(self->links[0].target, e);

    QCOMPARE(analyzeLoops(document, a, 50, LoopAnalysisSource::Equations, kDefaultViewId).loops.size(), 1);
    QVERIFY(analyzeLoops(document, 9999, 50, LoopAnalysisSource::Equations, kDefaultViewId).loops.isEmpty());
    QVERIFY(analyzeLoops(Document(), 0, 50, LoopAnalysisSource::Equations, kDefaultViewId).loops.isEmpty());

    document.setEquation(a, "ABS(B)");
    const LoopAnalysisResult unknown = analyzeLoops(document, a, 50, LoopAnalysisSource::Equations, kDefaultViewId);
    QCOMPARE(unknown.loops.size(), 1);
    QCOMPARE(unknown.loops[0].polarity, LoopPolarity::Unknown);
}

void TestLoopAnalysis::loopLimitAndMultipleCycles()
{
    Document document;
    const EntityId a = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId b = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId c = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(a, "A");
    document.rename(b, "B");
    document.rename(c, "C");
    document.setEquation(a, "B+C");
    document.setEquation(b, "A+C");
    document.setEquation(c, "A+B");

    const LoopAnalysisResult all = analyzeLoops(document, 0, 10, LoopAnalysisSource::Equations, kDefaultViewId);
    QCOMPARE(all.loops.size(), 5);
    QCOMPARE(all.enumeratedLoops, 5);
    QVERIFY(!all.truncated);
    for (const ModelLoop &loop : all.loops)
        QCOMPARE(loop.polarity, LoopPolarity::Positive);
    QCOMPARE(analyzeLoops(document, a, 10, LoopAnalysisSource::Equations, kDefaultViewId).loops.size(), 4);

    const LoopAnalysisResult limited = analyzeLoops(document, 0, 2, LoopAnalysisSource::Equations, kDefaultViewId);
    QCOMPARE(limited.loops.size(), 2);
    QCOMPARE(limited.enumeratedLoops, 3);
    QVERIFY(limited.truncated);
}

void TestLoopAnalysis::stronglyConnectedComponentsAndSelectedWork()
{
    Document document;
    const EntityId chainFirst = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId chainSecond = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId x = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId y = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId self = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(chainFirst, "ChainFirst");
    document.rename(chainSecond, "ChainSecond");
    document.rename(x, "X");
    document.rename(y, "Y");
    document.rename(self, "LoopSelf");
    document.setEquation(chainSecond, "ChainFirst");
    document.setEquation(x, "Y");
    document.setEquation(y, "X");
    document.setEquation(self, "-LoopSelf");

    const LoopAnalysisResult all = analyzeLoops(document, 0, 50, LoopAnalysisSource::Equations, kDefaultViewId);
    QCOMPARE(all.loops.size(), 2);
    QCOMPARE(all.enumeratedLoops, 2);
    const LoopAnalysisResult selected = analyzeLoops(document, x, 50, LoopAnalysisSource::Equations, kDefaultViewId);
    QCOMPARE(selected.loops.size(), 1);
    QCOMPARE(selected.enumeratedLoops, 1);
    QVERIFY(selected.loops[0].path.contains(x));
    QVERIFY(selected.loops[0].path.contains(y));
    QVERIFY(analyzeLoops(document, chainFirst, 50, LoopAnalysisSource::Equations, kDefaultViewId).loops.isEmpty());
}

void TestLoopAnalysis::sketchLoopsAndPolarity()
{
    Document document;
    const EntityId a = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId b = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId c = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId d = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId e = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId f = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(a, "A");
    document.rename(b, "B");
    document.rename(c, "C");
    document.rename(d, "D");
    document.rename(e, "E");
    document.rename(f, "F");
    document.createConnector(kDefaultViewId, a, b, ConnectorPolarity::Positive);
    document.createConnector(kDefaultViewId, b, a, ConnectorPolarity::Positive);
    document.createConnector(kDefaultViewId, c, d, ConnectorPolarity::Positive);
    document.createConnector(kDefaultViewId, d, c, ConnectorPolarity::Negative);
    const EntityId delayed = document.createConnector(kDefaultViewId, e, f, ConnectorPolarity::None);
    document.createConnector(kDefaultViewId, f, e, ConnectorPolarity::Positive);
    QVERIFY(document.setConnectorAnnotations(delayed, ConnectorPolarity::None, true));
    const EntityId comment = document.createComment(kDefaultViewId, "Comment");
    document.createConnector(kDefaultViewId, comment, a, ConnectorPolarity::Positive);
    document.createConnector(kDefaultViewId, a, comment, ConnectorPolarity::Positive);
    document.createLoopIdentifier(kDefaultViewId, LoopKind::Reinforcing, LoopDirection::Clockwise);

    const LoopAnalysisResult result = analyzeLoops(document, 0, 50, LoopAnalysisSource::Sketch, kDefaultViewId);
    QCOMPARE(result.loops.size(), 3);
    QCOMPARE(result.enumeratedLoops, 3);
    int reinforcing = 0;
    int balancing = 0;
    int unknown = 0;
    for (const ModelLoop &loop : result.loops) {
        reinforcing += loop.polarity == LoopPolarity::Positive ? 1 : 0;
        balancing += loop.polarity == LoopPolarity::Negative ? 1 : 0;
        unknown += loop.polarity == LoopPolarity::Unknown ? 1 : 0;
    }
    QCOMPARE(reinforcing, 1);
    QCOMPARE(balancing, 1);
    QCOMPARE(unknown, 1);
    QVERIFY(analyzeLoops(document, 0, 50, LoopAnalysisSource::Equations, kDefaultViewId).loops.isEmpty());
    QCOMPARE(analyzeLoops(document, a, 50, LoopAnalysisSource::Sketch, kDefaultViewId).loops.size(), 1);
    QVERIFY(analyzeLoops(document, 9999, 50, LoopAnalysisSource::Sketch, kDefaultViewId).loops.isEmpty());
    const LoopAnalysisResult limited = analyzeLoops(document, 0, 2, LoopAnalysisSource::Sketch, kDefaultViewId);
    QCOMPARE(limited.loops.size(), 2);
    QCOMPARE(limited.enumeratedLoops, 3);
    QVERIFY(limited.truncated);
}

void TestLoopAnalysis::sketchAndEquationsRemainSeparate()
{
    Document document;
    const EntityId a = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId b = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(a, "A");
    document.rename(b, "B");
    document.setEquation(a, "-B");
    document.setEquation(b, "A");
    document.createConnector(kDefaultViewId, a, b, ConnectorPolarity::Positive);
    document.createConnector(kDefaultViewId, b, a, ConnectorPolarity::Positive);

    const LoopAnalysisResult equations = analyzeLoops(document, 0, 50, LoopAnalysisSource::Equations, kDefaultViewId);
    const LoopAnalysisResult explicitEquations = analyzeLoops(document, 0, 50, LoopAnalysisSource::Equations, kDefaultViewId);
    const LoopAnalysisResult sketch = analyzeLoops(document, 0, 50, LoopAnalysisSource::Sketch, kDefaultViewId);
    QCOMPARE(equations.loops.size(), 1);
    QCOMPARE(explicitEquations.loops.size(), 1);
    QCOMPARE(sketch.loops.size(), 1);
    QCOMPARE(equations.loops[0].polarity, LoopPolarity::Negative);
    QCOMPARE(explicitEquations.loops[0].polarity, LoopPolarity::Negative);
    QCOMPARE(sketch.loops[0].polarity, LoopPolarity::Positive);
}

void TestLoopAnalysis::stockFlowPolarityAndInitialExclusion()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId initial = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId inflow = document.createFlow(kDefaultViewId, cloud, stock);
    const EntityId outflow = document.createFlow(kDefaultViewId, stock, cloud);
    document.rename(stock, "Stock");
    document.rename(initial, "Initial");
    document.rename(inflow, "Inflow");
    document.rename(outflow, "Outflow");
    document.setEquation(initial, "1");
    document.setInitialEquation(stock, "Initial");
    document.setEquation(inflow, "Stock");
    document.setEquation(outflow, "Stock");

    const LoopAnalysisResult result = analyzeLoops(document, 0, 50, LoopAnalysisSource::Equations, kDefaultViewId);
    QCOMPARE(result.loops.size(), 2);
    const ModelLoop *incoming = findLoop(result, {stock, inflow});
    const ModelLoop *outgoing = findLoop(result, {stock, outflow});
    QVERIFY(incoming && outgoing);
    QCOMPARE(incoming->polarity, LoopPolarity::Positive);
    QCOMPARE(outgoing->polarity, LoopPolarity::Negative);
    for (const ModelLoop *loop : {incoming, outgoing}) {
        QCOMPARE(loop->links.size(), 2);
        QCOMPARE(loop->links[0].polarity, LoopPolarity::Positive);
    }
    QCOMPARE(incoming->links[1].polarity, LoopPolarity::Positive);
    QCOMPARE(outgoing->links[1].polarity, LoopPolarity::Negative);
    QVERIFY(!inferCausalPolarities(document, stock).contains(initial));
}

} // namespace

QObject *createTestLoopAnalysis()
{
    return new TestLoopAnalysis;
}
#include "TestLoopAnalysis.moc"
