#include <core/CausalAnalysis.h>

#include <QtTest>

using namespace qds::core;

namespace {

class TestCausalAnalysis : public QObject
{
    Q_OBJECT

private slots:
    void treesAndShortestChain();
    void cyclesAndEmptyStates();
    void depthLimit();
    void stockFlowDependencies();
    void macroAndArrayDependencies();
};

void TestCausalAnalysis::treesAndShortestChain()
{
    Document document;
    const EntityId a = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId b = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId c = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId d = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId e = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setEquation(a, "1");
    document.setEquation(b, "Variable1");
    document.setEquation(c, "Variable1");
    document.setEquation(d, "Variable2 + Variable3");
    document.setEquation(e, "Variable4");

    const CausalNode causes = causalTree(document, d, CausalDirection::Causes);
    QCOMPARE(causes.id, d);
    QCOMPARE(causes.children.size(), 2);
    QCOMPARE(causes.children[0].id, b);
    QCOMPARE(causes.children[0].children.size(), 1);
    QCOMPARE(causes.children[0].children[0].id, a);
    QCOMPARE(causes.children[1].id, c);
    QCOMPARE(causes.children[1].children.size(), 1);
    QCOMPARE(causes.children[1].children[0].id, a);

    const CausalNode uses = causalTree(document, a, CausalDirection::Uses);
    QCOMPARE(uses.children.size(), 2);
    QCOMPARE(uses.children[0].id, b);
    QCOMPARE(uses.children[0].children[0].id, d);
    QCOMPARE(uses.children[0].children[0].children[0].id, e);
    QCOMPARE(causalChain(document, a, e), (QVector<EntityId> {a, b, d, e}));
    const auto chains = causalChains(document, a, e);
    QCOMPARE(chains.size(), 2);
    QCOMPARE(chains[0], (QVector<EntityId> {a, b, d, e}));
    QCOMPARE(chains[1], (QVector<EntityId> {a, c, d, e}));
    QCOMPARE(causalChain(document, e, a), QVector<EntityId> {});
    QVERIFY(causalChains(document, e, a).isEmpty());
    QCOMPARE(causalChain(document, a, a), QVector<EntityId> {a});
    QCOMPARE(causalTree(document, 9999, CausalDirection::Causes).id, EntityId(0));
    QCOMPARE(causalChain(document, a, 9999), QVector<EntityId> {});
}

void TestCausalAnalysis::cyclesAndEmptyStates()
{
    Document document;
    const EntityId first = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId second = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setEquation(first, "Variable2");
    document.setEquation(second, "Variable1");
    const CausalNode tree = causalTree(document, first, CausalDirection::Causes);
    QCOMPARE(tree.children.size(), 1);
    QCOMPARE(tree.children[0].id, second);
    QCOMPARE(tree.children[0].children.size(), 1);
    QCOMPARE(tree.children[0].children[0].id, first);
    QVERIFY(tree.children[0].children[0].cycle);
    QVERIFY(tree.children[0].children[0].children.isEmpty());
    QCOMPARE(causalChain(document, first, second), (QVector<EntityId> {first, second}));

    const EntityId isolated = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QVERIFY(causalTree(document, isolated, CausalDirection::Causes).children.isEmpty());
    QVERIFY(causalTree(document, isolated, CausalDirection::Uses).children.isEmpty());
}

void TestCausalAnalysis::depthLimit()
{
    Document document;
    const EntityId a = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId b = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId c = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId d = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setEquation(a, "1");
    document.setEquation(b, "Variable1");
    document.setEquation(c, "Variable2");
    document.setEquation(d, "Variable3");
    QCOMPARE(causalTree(document, d, CausalDirection::Causes, 0).children.size(), 0);
    QCOMPARE(causalTree(document, d, CausalDirection::Causes, 1).children.size(), 1);
    QCOMPARE(causalTree(document, d, CausalDirection::Causes, 1).children[0].children.size(), 0);
    QCOMPARE(causalTree(document, d, CausalDirection::Causes, 2).children[0].children.size(), 1);
    QCOMPARE(causalTree(document, d, CausalDirection::Causes, 2).children[0].children[0].children.size(), 0);
    QCOMPARE(causalTree(document, d, CausalDirection::Causes, 2).children[0].children[0].children.size(), 0);
    QCOMPARE(causalTree(document, d, CausalDirection::Causes, 16).children[0].children[0].children.size(), 1);
    QCOMPARE(causalTree(document, d, CausalDirection::Causes).children[0].children[0].children.size(), 1);
}

void TestCausalAnalysis::stockFlowDependencies()
{
    Document document;
    const EntityId inventory = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId production = document.createFlow(kDefaultViewId, cloud, inventory);
    const EntityId sales = document.createFlow(kDefaultViewId, inventory, cloud);
    document.setInitialEquation(inventory, "300");
    document.setEquation(production, "1");
    document.setEquation(sales, "1");
    const CausalNode causes = causalTree(document, inventory, CausalDirection::Causes);
    QCOMPARE(causes.children.size(), 2);
    QCOMPARE(causes.children[0].id, production);
    QCOMPARE(causes.children[1].id, sales);
    QCOMPARE(causalChain(document, production, inventory), (QVector<EntityId> {production, inventory}));
    const CausalNode uses = causalTree(document, production, CausalDirection::Uses);
    QCOMPARE(uses.children.size(), 1);
    QCOMPARE(uses.children[0].id, inventory);

    Document initialOnly;
    const EntityId initialValue = initialOnly.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId stock = initialOnly.createVariable(kDefaultViewId, ElementKind::Stock);
    initialOnly.setEquation(initialValue, "1");
    initialOnly.setInitialEquation(stock, "Variable1");
    QVERIFY(causalTree(initialOnly, stock, CausalDirection::Causes).children.isEmpty());
    QVERIFY(causalChains(initialOnly, initialValue, stock).isEmpty());
}

void TestCausalAnalysis::macroAndArrayDependencies()
{
    Document document;
    const EntityId source = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId target = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setEquation(source, "1");
    MacroDefinitionData macro;
    macro.displayName = "evaluate";
    macro.parameters.push_back({"x", {}});
    macro.equations.push_back({"evaluate", "Variable1"});
    QVERIFY(document.defineMacro(macro));
    document.setEquation(target, "evaluate(2)");
    QCOMPARE(causalChain(document, source, target), (QVector<EntityId> {source, target}));

    QVERIFY(document.defineDimension("D", 2));
    const EntityId array = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QVERIFY(document.setDimensions(array, {"D"}));
    QVERIFY(document.setElementEquation(array, {0}, "Variable1"));
    QVERIFY(document.setElementEquation(array, {1}, "1"));
    QCOMPARE(causalChain(document, source, array), (QVector<EntityId> {source, array}));
}

} // namespace

QObject *createTestCausalAnalysis()
{
    return new TestCausalAnalysis;
}
#include "TestCausalAnalysis.moc"
