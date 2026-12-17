#include <core/Document.h>
#include <core/Identifier.h>
#include <core/formula/Analysis.h>
#include <core/Validation.h>
#include <core/simulation/Simulation.h>

#include <QVector>
#include <QtTest>

#include <algorithm>
#include <limits>

using namespace qds::core;

class TestDocument : public QObject
{
    Q_OBJECT

private slots:
    void createAndLookup();
    void lookupAlternativesLifecycle();
    void lookupModelParameterChoices();
    void namingNormalization();
    void officialNameEncoding();
    void reservedIdentifiers();
    void generatedNamesUseNameKeyIndex();
    void rejectInvalidOperations();
    void removeCascades();
    void loopIdentifierLifecycle();
    void restoreWithStableIds();
    void routeAndPositionState();
    void fontStyleState();
    void layerLifecycle();
    void projectionLifecycle();
    void clearDocument();
    void nameIndexAcrossInvokables();
    void entityAndConnectorTypes();
    void connectorAnnotations();
    void reconnectRoutes();
    void metadata();
    void constantVariableClassification();
    void modelParameterMetadata();
    void simulationAssertionDefinitions();
    void applyFailureIsAtomic();
    void definitionTypeReplacement();
    void validation();
};

void TestDocument::createAndLookup()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock, {10.0, 20.0});
    const EntityId stock2 = document.createVariable(kDefaultViewId, ElementKind::Stock, {30.0, 40.0});
    const EntityId cloud = document.createCloud(kDefaultViewId, {100.0, 20.0});
    const EntityId flow = document.createFlow(kDefaultViewId, stock, cloud);
    const EntityId connector = document.createConnector(kDefaultViewId, stock, flow);
    QVERIFY(stock != 0 && stock2 != 0 && stock != stock2);
    QCOMPARE(flow, EntityId(4));
    QCOMPARE(connector, EntityId(5));
    QCOMPARE(document.find(stock)->kind(), ElementKind::Stock);
    QCOMPARE(document.find(flow)->kind(), ElementKind::Flow);
    QCOMPARE(document.find(connector)->kind(), ElementKind::Connector);
    QCOMPARE(document.view(kDefaultViewId).position(stock), Vec2({10.0, 20.0}));
    QVERIFY(document.rename(stock, "Population"));
    QCOMPARE(document.model().findByName("population")->id(), stock);
    QCOMPARE(document.model().findByName("POPULATION")->id(), stock);
    QVERIFY(document.setInitialEquation(stock, "100"));
    const auto *stockModel = dynamic_cast<const Stock *>(document.find(stock));
    QVERIFY(stockModel);
    QCOMPARE(stockModel->initialEquation(), QString("100"));
    QVERIFY(!document.setEquation(stock, "1"));
    QCOMPARE(stockModel->initialEquation(), QString("100"));
    std::size_t modelCount = 0;
    for (const ModelElement &element : document.model().elements()) {
        Q_UNUSED(element)
        ++modelCount;
    }
    QCOMPARE(modelCount, std::size_t(3));
}

void TestDocument::lookupAlternativesLifecycle()
{
    const auto base = LookupDefinition::create({0.0, 1.0}, {0.0, 2.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 0.5, 2.0}, {2.0, 4.0, 4.0}, LookupKind::Discrete);
    QVERIFY(base && high);

    QVERIFY(!LookupAlternatives::create({}, QStringLiteral("default")));
    QVERIFY(!LookupAlternatives::create({LookupAlternative(QStringLiteral(" base "), QStringLiteral("Base"), *base)},
        QStringLiteral(" base ")));
    QVERIFY(!LookupAlternatives::create({LookupAlternative(QStringLiteral("base"), QString(), *base)},
        QStringLiteral("base")));
    QVERIFY(!LookupAlternatives::create({LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("base"), QStringLiteral("High"), *high)}, QStringLiteral("base")));
    QVERIFY(!LookupAlternatives::create({LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base)},
        QStringLiteral("missing")));

    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("high"));
    QVERIFY(alternatives);

    Document document;
    const EntityId id = document.createLookup(kDefaultViewId);
    const auto *lookup = dynamic_cast<const Lookup *>(document.find(id));
    QVERIFY(lookup);
    QCOMPARE(lookup->alternatives().choices().size(), 1);
    QCOMPARE(lookup->alternatives().defaultChoiceKey(), QStringLiteral("default"));
    QVERIFY(document.setLookupAlternatives(id, *alternatives));
    lookup = dynamic_cast<const Lookup *>(document.find(id));
    QCOMPARE(lookup->alternatives(), *alternatives);
    QVERIFY(lookup->lookup());
    QCOMPARE(lookup->lookup()->evaluate(0.25), 2.0);

    const auto replacement = LookupDefinition::create({0.0, 2.0}, {4.0, 8.0}, LookupKind::Extrapolate);
    QVERIFY(replacement);
    QVERIFY(document.setLookup(id, replacement));
    lookup = dynamic_cast<const Lookup *>(document.find(id));
    QCOMPARE(lookup->alternatives().choices().size(), 2);
    QCOMPARE(lookup->alternatives().choices()[0].definition(), *base);
    QCOMPARE(lookup->alternatives().defaultChoiceKey(), QStringLiteral("high"));
    QCOMPARE(lookup->alternatives().defaultAlternative()->displayName(), QStringLiteral("High"));
    QCOMPARE(lookup->alternatives().defaultAlternative()->definition(), *replacement);

    const EntityId variable = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QVERIFY(!document.setLookupAlternatives(variable, *alternatives));
    QVERIFY(!document.setLookupAlternatives(9999, *alternatives));

    ElementSnapshot legacy = *document.capture(id);
    legacy.id = 0;
    legacy.displayName = QStringLiteral("Legacy Table");
    legacy.lookup = *base;
    legacy.lookupAlternatives.reset();
    QVERIFY(document.restore(legacy));
    const auto *restored = dynamic_cast<const Lookup *>(document.findByName(QStringLiteral("legacy_table")));
    QVERIFY(restored);
    QCOMPARE(restored->alternatives().choices().size(), 1);
    QCOMPARE(restored->alternatives().choices().front().choiceKey(), QStringLiteral("default"));
    QCOMPARE(restored->alternatives().choices().front().displayName(), QStringLiteral("Default"));
    QCOMPARE(restored->alternatives().defaultChoiceKey(), QStringLiteral("default"));
    QCOMPARE(restored->alternatives().defaultAlternative()->definition(), *base);
}

void TestDocument::lookupModelParameterChoices()
{
    Document document;
    const EntityId id = document.createLookup(kDefaultViewId);
    const auto base = LookupDefinition::create({0.0, 1.0}, {0.0, 1.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create({0.0, 1.0}, {2.0, 4.0}, LookupKind::Continuous);
    QVERIFY(base && high);
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("base"));
    QVERIFY(alternatives && document.setLookupAlternatives(id, *alternatives));

    QVERIFY(!document.setModelParameterChoice(id, QStringLiteral("high")));
    QVERIFY(document.setModelParameter(id, true));
    const auto *lookup = dynamic_cast<const Lookup *>(document.find(id));
    QVERIFY(lookup && lookup->isModelParameter());
    QVERIFY(document.isModelParameter(id));
    QVERIFY(!lookup->parameterRange());
    QVERIFY(document.setModelParameterChoice(id, QStringLiteral("high")));
    lookup = dynamic_cast<const Lookup *>(document.find(id));
    QCOMPARE(lookup->alternatives().defaultChoiceKey(), QStringLiteral("high"));
    QCOMPARE(lookup->alternatives().choices(), alternatives->choices());
    QVERIFY(!document.setModelParameterChoice(id, QStringLiteral("missing")));
    QVERIFY(!document.setModelParameterChoice(9999, QStringLiteral("high")));

    const EntityId variable = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QVERIFY(!document.setModelParameterChoice(variable, QStringLiteral("high")));
    QVERIFY(document.setModelParameter(id, false));
    QVERIFY(!document.setModelParameterChoice(id, QStringLiteral("base")));
    QCOMPARE(dynamic_cast<const Lookup *>(document.find(id))->alternatives().defaultChoiceKey(), QStringLiteral("high"));
}

void TestDocument::namingNormalization()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, stock, cloud);
    QVERIFY(!document.canRename(stock, "flow1"));
    QVERIFY(document.canRename(stock, "\u5E93\u5B58"));
    QVERIFY(!document.rename(stock, "flow1"));
    QVERIFY(document.rename(flow, "\u6D41\u5165 \u901F\u7387"));
    QCOMPARE(document.model().findByName("\u6D41\u5165_\u901F\u7387")->id(), flow);
    QVERIFY(document.rename(stock, "\u5E93\u5B58"));
    QVERIFY(document.rename(stock, "\u5E93\u5B58"));
    QVERIFY(!document.rename(stock, "\u6D41\u5165_\u901F\u7387"));

    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId second = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QVERIFY(document.rename(auxiliary, "birth rate"));
    QVERIFY(!document.canRename(second, "birth_rate"));
    QVERIFY(!document.rename(second, "birth_rate"));
    QVERIFY(document.setEquation(auxiliary, "\"\u6D41\u5165 \u901F\u7387\" * 2"));
    QVERIFY(document.rename(flow, "\u6D41\u5165_\u901F\u7387"));
    QCOMPARE(static_cast<const ModelElement *>(document.find(auxiliary))->equation(),
             QString("\u6D41\u5165_\u901F\u7387 * 2"));
    QVERIFY(document.rename(auxiliary, "BIRTH RATE"));
    QCOMPARE(static_cast<const ModelElement *>(document.find(auxiliary))->displayName(), QString("BIRTH RATE"));
    const EntityId comment = document.createComment(kDefaultViewId, "\u5E93\u5B58");
    QVERIFY(document.find(comment));
    QVERIFY(document.rename(stock, "Population"));
    QCOMPARE(static_cast<const ModelElement *>(document.find(auxiliary))->equation(),
             QString("\u6D41\u5165_\u901F\u7387 * 2"));
}

void TestDocument::officialNameEncoding()
{
    QCOMPARE(normalizeIdentifier(QStringLiteral("Total  _ Population")), QStringLiteral("total_population"));
    QCOMPARE(normalizeIdentifier(QStringLiteral("A+B")), QStringLiteral("a$002bb"));
    QCOMPARE(normalizeIdentifier(QStringLiteral("A+EB")), QStringLiteral("a$002beb"));
    QCOMPARE(normalizeIdentifier(QStringLiteral("A.B")), QStringLiteral("a$002eb"));
    QCOMPARE(normalizeIdentifier(QStringLiteral("A$002EB")), QStringLiteral("a$$002eb"));
    QCOMPARE(normalizeIdentifier(QStringLiteral("d'action")), QStringLiteral("d$0027action"));
    QCOMPARE(normalizeIdentifier(QStringLiteral("1st")), QStringLiteral("v$0031st"));
    QCOMPARE(normalizeParsedIdentifier(QStringLiteral("a$$002eb")), QStringLiteral("a$$002eb"));
    QCOMPARE(quoteUserIdentifierIfNeeded(QStringLiteral("Total Population")), QStringLiteral("Total Population"));
    QCOMPARE(quoteUserIdentifierIfNeeded(QStringLiteral("A+B")), QStringLiteral("\"A+B\""));

    Document document;
    QVector<EntityId> ids;
    const QStringList names {
        QStringLiteral("Total Population"), QStringLiteral("A+B"), QStringLiteral("A+EB"),
        QStringLiteral("A.B"), QStringLiteral("A$002EB"), QStringLiteral("d'action"), QStringLiteral("1st")
    };
    for (const QString &name : names) {
        const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable);
        QVERIFY2(document.rename(id, name), qPrintable(name));
        QCOMPARE(document.findByName(name)->id(), id);
        QCOMPARE(document.findByNameKey(normalizeIdentifier(name))->id(), id);
        ids.push_back(id);
    }
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QVERIFY(document.setEquation(output,
        QStringLiteral("Total Population + \"A+B\" + \"A+EB\" + \"A.B\" + \"A$002EB\" + d'action + \"1st\"")));
    QCOMPARE(document.find(output)->kind(), ElementKind::Variable);
    const QString parsed = static_cast<const ModelElement *>(document.find(output))->formula().parsedSource();
    for (const QString &key : {QStringLiteral("total_population"), QStringLiteral("a$002bb"),
             QStringLiteral("a$002beb"), QStringLiteral("a$002eb"), QStringLiteral("a$$002eb"),
             QStringLiteral("d$0027action"), QStringLiteral("v$0031st")})
        QVERIFY2(parsed.contains(key), qPrintable(parsed));
    const AnalysisReport analysis = analyzeDocument(document);
    QVERIFY(std::none_of(analysis.issues().begin(), analysis.issues().end(), [](const ModelIssue &issue) {
        return issue.severity == IssueSeverity::Error;
    }));

    QVERIFY(document.rename(ids[0], QStringLiteral("Total Users")));
    const auto *outputModel = static_cast<const ModelElement *>(document.find(output));
    QVERIFY(outputModel->equation().contains(QStringLiteral("Total Users")));
    QVERIFY(!outputModel->equation().contains(QStringLiteral("Total Population")));
    QVERIFY(!document.rename(ids[1], QStringLiteral("A\nB")));
}

void TestDocument::reservedIdentifiers()
{
    QVERIFY(isReservedIdentifier("SiN"));
    QVERIFY(isReservedIdentifier("TIME"));
    QVERIFY(isReservedIdentifier("lookup"));
    QVERIFY(isReservedIdentifier("TIME STEP"));
    QVERIFY(isReservedIdentifier("INITIAL TIME"));
    QVERIFY(isReservedIdentifier("FINAL TIME"));
    QVERIFY(isReservedIdentifier("SAVEPER"));
    QVERIFY(isReservedIdentifier("NOISE SEED"));
    QVERIFY(isReservedIdentifier("NOISE RNG"));
    QVERIFY(!isReservedIdentifier("custom name"));

    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    QVERIFY(!document.rename(stock, "SIN"));
    QCOMPARE(document.model().findByName("Stock1")->displayName(), QString("Stock1"));
    QVERIFY(!document.rename(stock, "TIME STEP"));
    QVERIFY(!document.rename(stock, "NOISE SEED"));
    QCOMPARE(document.model().findByName("Stock1")->displayName(), QString("Stock1"));

    const EntityId lookup = document.createLookup(kDefaultViewId);
    QVERIFY(!document.rename(lookup, "LOOKUP"));
    QVERIFY(document.rename(lookup, "Rate Table"));

    MacroDefinitionData macro;
    macro.displayName = "SIN";
    macro.equations = {{macro.displayName, "1"}};
    QVERIFY(!document.defineMacro(macro));
    macro.displayName = "custom macro";
    macro.equations.front().displayName = macro.displayName;
    QVERIFY(document.defineMacro(macro));
    QVERIFY(!document.defineDimension("EXP", 2));
    QVERIFY(document.defineDimension("Control Group", 2));

    ElementSnapshot reserved = *document.capture(stock);
    reserved.displayName = "EXP";
    Document restored;
    QVERIFY(!restored.restore(reserved));
    QVERIFY(restored.elements().empty());
}

void TestDocument::generatedNamesUseNameKeyIndex()
{
    Document document;
    const EntityId firstStock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId secondStock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QCOMPARE(static_cast<const ModelElement *>(document.find(firstStock))->displayName(), QString("Stock1"));
    QCOMPARE(static_cast<const ModelElement *>(document.find(secondStock))->displayName(), QString("Stock2"));
    QCOMPARE(static_cast<const ModelElement *>(document.find(auxiliary))->displayName(), QString("Variable1"));
    QCOMPARE(static_cast<const ModelElement *>(document.find(firstStock))->nameKey(), QString("stock1"));

    QVERIFY(document.rename(auxiliary, "Stock3"));
    const EntityId thirdStock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    QCOMPARE(static_cast<const ModelElement *>(document.find(thirdStock))->displayName(), QString("Stock4"));
    QVERIFY(document.model().findByName("stock4"));
    QCOMPARE(document.model().findByName("stock3")->id(), auxiliary);

    QVERIFY(document.remove(secondStock).size() == 1);
    QVERIFY(!document.model().findByName("Stock2"));
    QVERIFY(document.restore(*document.capture(firstStock)) == false);
}

void TestDocument::rejectInvalidOperations()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QCOMPARE(document.createVariable(kDefaultViewId, ElementKind::Flow), EntityId(0));
    QCOMPARE(document.createFlow(kDefaultViewId, auxiliary, stock), EntityId(0));
    QCOMPARE(document.createFlow(kDefaultViewId, stock, stock), EntityId(0));
    QCOMPARE(document.createFlow(kDefaultViewId, 0, 0), EntityId(0));
    QCOMPARE(document.createFlow(kDefaultViewId, stock, 0), EntityId(0));
    QCOMPARE(document.createConnector(kDefaultViewId, stock, stock), EntityId(0));
    QCOMPARE(document.createConnector(kDefaultViewId, stock, 9999), EntityId(0));
    QVERIFY(!document.rename(stock, " "));
    QVERIFY(!document.rename(9999, "Valid"));
    QVERIFY(!document.setEquation(9999, "1"));
    QVERIFY(!document.setPosition(kDefaultViewId, 9999, {1.0, 2.0}));
    QVERIFY(!document.setRoute(kDefaultViewId, 9999, Route {}));
}

void TestDocument::removeCascades()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, stock, cloud);
    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId connector = document.createConnector(kDefaultViewId, auxiliary, flow);
    const QVector<EntityId> removed = document.remove(stock);
    QVERIFY(document.find(stock) == nullptr);
    QVERIFY(document.find(flow) == nullptr);
    QVERIFY(document.find(connector) == nullptr);
    QVERIFY(document.find(auxiliary));
    QVERIFY(document.find(cloud));
    QCOMPARE(removed.front(), connector);
    QVERIFY(!document.captureProjection(kDefaultViewId, flow));
    QVERIFY(!document.captureProjection(kDefaultViewId, connector));
    QVERIFY(document.remove(stock).empty());
}

void TestDocument::loopIdentifierLifecycle()
{
    Document document;
    const EntityId b1 = document.createLoopIdentifier(kDefaultViewId, LoopKind::Balancing, LoopDirection::Clockwise, "Workforce", {10.0, 20.0});
    const EntityId b2 = document.createLoopIdentifier(kDefaultViewId, LoopKind::Balancing, LoopDirection::CounterClockwise);
    const EntityId r1 = document.createLoopIdentifier(kDefaultViewId, LoopKind::Reinforcing, LoopDirection::Clockwise);
    const EntityId l1 = document.createLoopIdentifier(kDefaultViewId, LoopKind::Generic, LoopDirection::CounterClockwise);
    QVERIFY(b1 != 0 && b2 != 0 && r1 != 0 && l1 != 0);
    const auto *balancing1 = dynamic_cast<const LoopIdentifier *>(document.find(b1));
    const auto *balancing2 = dynamic_cast<const LoopIdentifier *>(document.find(b2));
    const auto *reinforcing1 = dynamic_cast<const LoopIdentifier *>(document.find(r1));
    QVERIFY(balancing1 && balancing2 && reinforcing1);
    QCOMPARE(balancing1->serial(), 1);
    QCOMPARE(balancing2->serial(), 2);
    QCOMPARE(reinforcing1->serial(), 1);
    QCOMPARE(balancing1->name(), QString("Workforce"));
    QCOMPARE(balancing1->direction(), LoopDirection::Clockwise);
    QCOMPARE(document.view(kDefaultViewId).position(b1), Vec2({10.0, 20.0}));

    QVERIFY(document.setLoopIdentifier(b1, LoopKind::Reinforcing, LoopDirection::CounterClockwise, "Growth"));
    QCOMPARE(balancing2->serial(), 1);
    QCOMPARE(balancing1->serial(), 2);
    QCOMPARE(balancing1->kind(), ElementKind::LoopIdentifier);
    QCOMPARE(balancing1->loopKind(), LoopKind::Reinforcing);
    QCOMPARE(balancing1->direction(), LoopDirection::CounterClockwise);
    QCOMPARE(balancing1->name(), QString("Growth"));
    QVERIFY(document.remove(r1).contains(r1));
    QCOMPARE(balancing1->serial(), 1);

    const ElementSnapshot snapshot = *document.capture(b1);
    Document restored;
    QVERIFY(restored.restore(snapshot));
    const auto *copy = dynamic_cast<const LoopIdentifier *>(restored.find(b1));
    QVERIFY(copy);
    QCOMPARE(copy->loopKind(), LoopKind::Reinforcing);
    QCOMPARE(copy->direction(), LoopDirection::CounterClockwise);
    QCOMPARE(copy->name(), QString("Growth"));
    QCOMPARE(copy->serial(), 1);
    ElementSnapshot invalid = snapshot;
    invalid.id = 0;
    invalid.loopSerial = 0;
    QVERIFY(!restored.restore(invalid));
    QVERIFY(!document.setLoopIdentifier(l1 + 100, LoopKind::Generic, LoopDirection::Clockwise, {}));
}

void TestDocument::restoreWithStableIds()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock, {15.0, 25.0});
    const EntityId cloud = document.createCloud(kDefaultViewId, {200.0, 25.0});
    const EntityId flow = document.createFlow(kDefaultViewId, stock, cloud);
    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId connector = document.createConnector(kDefaultViewId, auxiliary, flow);
    Route route;
    route.mode = RouteMode::Bezier;
    route.manual = true;
    route.controlPoints = {{0.5, 25.0}};
    QVERIFY(document.setRoute(kDefaultViewId, flow, route));
    std::unordered_map<EntityId, ElementSnapshot> records;
    std::unordered_map<EntityId, ElementViewSnapshot> projections;
    for (EntityId id : {stock, flow, connector}) {
        records[id] = *document.capture(id);
        projections[id] = *document.captureProjection(kDefaultViewId, id);
    }

    const auto removed = document.remove(stock);
    for (auto it = removed.rbegin(); it != removed.rend(); ++it)
        QVERIFY(document.restore(records[*it]));
    for (EntityId id : {stock, flow, connector})
        QVERIFY(document.applyProjection(projections[id]));
    QCOMPARE(document.find(flow)->id(), flow);
    QCOMPARE(static_cast<const Flow *>(document.find(flow))->endpoints().from, stock);
    QCOMPARE(static_cast<const Connector *>(document.find(connector))->to(), flow);
    QCOMPARE(document.view(kDefaultViewId).route(flow), route);
    const EntityId next = document.createVariable(kDefaultViewId, ElementKind::Stock);
    QVERIFY(next > connector);
}

void TestDocument::routeAndPositionState()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId, {200.0, 0.0});
    const EntityId flow = document.createFlow(kDefaultViewId, stock, cloud);
    QCOMPARE(document.view(kDefaultViewId).route(flow).mode, RouteMode::Straight);
    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId connector = document.createConnector(kDefaultViewId, auxiliary, flow);
    QCOMPARE(document.view(kDefaultViewId).route(connector), defaultConnectorRoute());
    Route route;
    route.mode = RouteMode::Bezier;
    route.manual = true;
    route.locked = true;
    route.controlPoints = {{0.5, 2.0}};
    QVERIFY(document.setPosition(kDefaultViewId, stock, {99.0, 100.0}));
    QCOMPARE(document.view(kDefaultViewId).position(flow), Vec2({149.5, 50.0}));
    QVERIFY(document.setRoute(kDefaultViewId, flow, route));
    QCOMPARE(document.view(kDefaultViewId).route(flow), route);
    Route twoPoints = route;
    twoPoints.controlPoints.push_back({0.75, 4.0});
    QVERIFY(!document.setRoute(kDefaultViewId, flow, twoPoints));
    QCOMPARE(document.view(kDefaultViewId).route(flow), route);
    Route orthogonal = route;
    orthogonal.mode = RouteMode::Orthogonal;
    QVERIFY(!document.setRoute(kDefaultViewId, flow, orthogonal));
    QCOMPARE(document.view(kDefaultViewId).route(flow).mode, RouteMode::Bezier);
}

void TestDocument::fontStyleState()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId comment = document.createComment(kDefaultViewId, "Note");
    const EntityId cloud = document.createCloud(kDefaultViewId);
    QCOMPARE(document.view(kDefaultViewId).fontStyle(stock), FontStyle {});
    const FontStyle stockFont {"Arial", 18};
    QVERIFY(document.setFontStyle(kDefaultViewId, stock, stockFont));
    QCOMPARE(document.view(kDefaultViewId).fontStyle(stock), stockFont);
    const FontStyle commentFont {"", 14};
    QVERIFY(document.setFontStyle(kDefaultViewId, comment, commentFont));
    QCOMPARE(document.view(kDefaultViewId).fontStyle(comment), commentFont);
    QVERIFY(!document.setFontStyle(kDefaultViewId, cloud, stockFont));
    QVERIFY(!document.setFontStyle(kDefaultViewId, stock, {"Arial", -1}));
    QVERIFY(!document.setFontStyle(kDefaultViewId, 9999, stockFont));

    const ElementSnapshot semantic = *document.capture(stock);
    const ElementViewSnapshot captured = *document.captureProjection(kDefaultViewId, stock);
    QCOMPARE(captured.projection.font, stockFont);
    document.remove(stock);
    QVERIFY(!document.captureProjection(kDefaultViewId, stock));
    QVERIFY(document.restore(semantic));
    QVERIFY(document.applyProjection(captured));
    QCOMPARE(document.view(kDefaultViewId).fontStyle(stock), stockFont);
    QVERIFY(document.setFontStyle(kDefaultViewId, stock, FontStyle {}));
    QCOMPARE(document.view(kDefaultViewId).fontStyle(stock), FontStyle {});
}

void TestDocument::layerLifecycle()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    QCOMPARE(document.view(kDefaultViewId).layers().size(), 1);
    QCOMPARE(document.view(kDefaultViewId).defaultLayerId(), kDefaultLayerId);
    QCOMPARE(document.view(kDefaultViewId).layerId(stock), kDefaultLayerId);
    QVERIFY(document.view(kDefaultViewId).isProjected(stock));

    const LayerId inputs = document.createLayer(kDefaultViewId, QStringLiteral("  Inputs  "));
    QVERIFY(inputs > kDefaultLayerId);
    QCOMPARE(document.view(kDefaultViewId).findLayer(inputs)->name, QStringLiteral("Inputs"));
    QCOMPARE(document.view(kDefaultViewId).layers().front().id, inputs);
    QCOMPARE(document.createLayer(kDefaultViewId, QStringLiteral("inputs")), LayerId(0));
    QCOMPARE(document.createLayer(kDefaultViewId, QStringLiteral("  ")), LayerId(0));
    QVERIFY(document.setElementLayer(kDefaultViewId, stock, inputs));
    QCOMPARE(document.view(kDefaultViewId).layerId(stock), inputs);
    QCOMPARE(document.view(kDefaultViewId).layerId(cloud), kDefaultLayerId);
    QVERIFY(!document.setElementLayer(kDefaultViewId, stock, 9999));
    QVERIFY(!document.setElementLayer(kDefaultViewId, 9999, inputs));

    QVERIFY(document.renameLayer(kDefaultViewId, inputs, QStringLiteral("Parameters")));
    QVERIFY(!document.renameLayer(kDefaultViewId, inputs, QStringLiteral("Default")));
    QVERIFY(document.setLayerState(kDefaultViewId, inputs, false, false, true));
    const LayerData *layer = document.view(kDefaultViewId).findLayer(inputs);
    QVERIFY(layer && !layer->visible && !layer->selectable && layer->locked);
    const LayerData removedLayer = *layer;
    QVERIFY(document.moveLayer(kDefaultViewId, inputs, 1));
    QCOMPARE(document.view(kDefaultViewId).layers().back().id, inputs);
    QVERIFY(!document.moveLayer(kDefaultViewId, inputs, 2));
    QVERIFY(!document.removeLayer(kDefaultViewId, kDefaultLayerId));

    const ElementSnapshot semantic = *document.capture(stock);
    const ElementViewSnapshot captured = *document.captureProjection(kDefaultViewId, stock);
    QCOMPARE(captured.projection.layerId, inputs);
    QVERIFY(document.removeLayer(kDefaultViewId, inputs));
    QCOMPARE(document.view(kDefaultViewId).layerId(stock), kDefaultLayerId);
    QVERIFY(document.restoreLayer(kDefaultViewId, removedLayer, 1));
    QVERIFY(document.setElementLayer(kDefaultViewId, stock, inputs));
    document.remove(stock);
    QVERIFY(document.restore(semantic));
    QVERIFY(document.applyProjection(captured));
    QCOMPARE(document.view(kDefaultViewId).layerId(stock), inputs);

    ElementViewSnapshot invalid = captured;
    invalid.elementId = 0;
    invalid.projection.layerId = 9999;
    QVERIFY(!document.applyProjection(invalid));
}

void TestDocument::projectionLifecycle()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock, {10.0, 20.0});
    const EntityId cloud = document.createCloud(kDefaultViewId, {200.0, 20.0});
    const EntityId flow = document.createFlow(kDefaultViewId, stock, cloud);
    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable);
    EntityId connector = document.createConnector(kDefaultViewId, auxiliary, flow);
    const QVector<EntityId> cascade = document.projectionCascade(kDefaultViewId, {stock});
    QVERIFY(cascade.contains(stock));
    QVERIFY(cascade.contains(flow));
    QVERIFY(cascade.contains(connector));
    QVERIFY(!cascade.contains(auxiliary));

    QVERIFY(document.removeProjection(kDefaultViewId, stock));
    QVERIFY(document.find(stock));
    QVERIFY(document.model().findByName(QStringLiteral("stock1")));
    QVERIFY(!document.view(kDefaultViewId).isProjected(stock));
    QVERIFY(!document.view(kDefaultViewId).isProjected(flow));
    QVERIFY(!document.find(connector));
    QVERIFY(!document.captureProjection(kDefaultViewId, stock));
    ViewProjection stockProjection;
    stockProjection.position = {30.0, 40.0};
    stockProjection.layerId = kDefaultLayerId;
    ViewProjection flowProjection;
    flowProjection.position = {100.0, 40.0};
    flowProjection.layerId = kDefaultLayerId;
    QVERIFY(document.addProjection(kDefaultViewId, stock, stockProjection));
    QVERIFY(document.addProjection(kDefaultViewId, flow, flowProjection));
    connector = document.createConnector(kDefaultViewId, auxiliary, flow);
    QCOMPARE(document.view(kDefaultViewId).position(stock), Vec2({30.0, 40.0}));

    QVERIFY(document.removeProjection(kDefaultViewId, connector));
    QVERIFY(!document.find(connector));
    QVERIFY(document.find(flow));
    QVERIFY(document.removeProjection(kDefaultViewId, cloud));
    QVERIFY(document.find(cloud));
    QVERIFY(!document.view(kDefaultViewId).isProjected(cloud));
    QVERIFY(document.find(flow));

    QVERIFY(document.removeProjection(kDefaultViewId, auxiliary));
    const ElementSnapshot unprojected = *document.capture(auxiliary);
    Document restored;
    QVERIFY(restored.restore(unprojected));
    QVERIFY(restored.find(auxiliary));
    QVERIFY(!restored.view(kDefaultViewId).isProjected(auxiliary));
    ViewProjection auxiliaryProjection;
    auxiliaryProjection.position = {5.0, 6.0};
    auxiliaryProjection.layerId = kDefaultLayerId;
    QVERIFY(restored.addProjection(kDefaultViewId, auxiliary, auxiliaryProjection));
    QCOMPARE(restored.view(kDefaultViewId).position(auxiliary), Vec2({5.0, 6.0}));
}

void TestDocument::clearDocument()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    document.createFlow(kDefaultViewId, stock, cloud);
    document.clear();
    QVERIFY(document.elements().empty());
    QVERIFY(document.view(kDefaultViewId).projectedElements().empty());
    QCOMPARE(document.createVariable(kDefaultViewId, ElementKind::Stock), EntityId(1));
}

void TestDocument::nameIndexAcrossInvokables()
{
    Document source;
    const EntityId stock = source.createVariable(kDefaultViewId, ElementKind::Stock);
    QVERIFY(source.rename(stock, "Stock"));
    const EntityId lookup = source.createLookup(kDefaultViewId);
    QVERIFY(source.rename(lookup, "Rate Table"));
    QVERIFY(source.defineDimension("Kind", 2));
    MacroDefinitionData macro;
    macro.displayName = "Scale";
    macro.equations = {{macro.displayName, "1"}};
    QVERIFY(source.defineMacro(macro));

    Document moved = std::move(source);
    QVERIFY(moved.findByName("stock"));
    QVERIFY(moved.findByName("rate_table"));
    QVERIFY(moved.findDimension("kind"));
    QVERIFY(moved.findMacro("scale", 0));
    QVERIFY(!moved.rename(lookup, "Scale"));
    MacroDefinitionData conflict = macro;
    conflict.displayName = "Rate Table";
    QVERIFY(!moved.defineMacro(conflict));
    QVERIFY(!moved.defineDimension("Scale", 2));
    const EntityId variable = moved.createVariable(kDefaultViewId, ElementKind::Variable);
    QVERIFY(!moved.rename(variable, "Stock"));
    QVERIFY(!moved.rename(variable, "Rate Table"));
    QVERIFY(!moved.rename(variable, "Kind"));
    QVERIFY(!moved.rename(variable, "Scale"));

    Document assigned;
    assigned = std::move(moved);
    QVERIFY(assigned.findByName("STOCK"));
    QVERIFY(assigned.findByName("RATE TABLE"));
    QVERIFY(assigned.findDimension("KIND"));
    QVERIFY(assigned.findMacro("SCALE", 0));
    assigned.remove(lookup);
    QVERIFY(!assigned.findByName("Rate Table"));
    macro.displayName = "Rate Table";
    macro.equations.front().displayName = macro.displayName;
    QVERIFY(assigned.defineMacro(macro));
    assigned.clear();
    QVERIFY(!assigned.findByName("Stock"));
    QVERIFY(!assigned.findDimension("Kind"));
    QVERIFY(assigned.macros().isEmpty());
}

void TestDocument::entityAndConnectorTypes()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId constant = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId data = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId secondCloud = document.createCloud(kDefaultViewId);
    const EntityId comment = document.createComment(kDefaultViewId, "Note");
    QVERIFY(constant && data && cloud && secondCloud && comment);
    QCOMPARE(static_cast<const Comment *>(document.find(comment))->content(), QString("Note"));
    const EntityId secondComment = document.createComment(kDefaultViewId, "Note");
    QVERIFY(secondComment != 0);
    QCOMPARE(static_cast<const Comment *>(document.find(secondComment))->content(), QString("Note"));
    QVERIFY(document.setCommentContent(secondComment, "Updated note"));
    QCOMPARE(static_cast<const Comment *>(document.find(secondComment))->content(), QString("Updated note"));
    QVERIFY(!document.setCommentContent(stock, "Invalid"));
    const EntityId flow = document.createFlow(kDefaultViewId, stock, cloud);
    QVERIFY(flow != 0);
    QCOMPARE(static_cast<const Flow *>(document.find(flow))->endpoints().from, stock);
    const EntityId arrow = document.createConnector(kDefaultViewId, stock, auxiliary);
    QVERIFY(arrow != 0);
    QCOMPARE(document.createConnector(kDefaultViewId, stock, auxiliary), EntityId(0));
    QCOMPARE(document.createConnector(kDefaultViewId, comment, flow), EntityId(0));
    QCOMPARE(document.createConnector(kDefaultViewId, comment, secondComment), EntityId(0));
    const EntityId loop = document.createLoopIdentifier(kDefaultViewId, LoopKind::Generic, LoopDirection::Clockwise);
    QCOMPARE(document.createConnector(kDefaultViewId, loop, auxiliary), EntityId(0));
    ElementSnapshot invalidCommentLink;
    invalidCommentLink.kind = ElementKind::Connector;
    invalidCommentLink.from = comment;
    invalidCommentLink.to = auxiliary;
    QVERIFY(!document.restore(invalidCommentLink));
    QCOMPARE(document.createConnector(kDefaultViewId, cloud, auxiliary), EntityId(0));
}

void TestDocument::connectorAnnotations()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId comment = document.createComment(kDefaultViewId, "Note");
    const EntityId connector = document.createConnector(kDefaultViewId, stock, auxiliary, ConnectorPolarity::Positive);
    QVERIFY(connector != 0);
    const auto *arrow = dynamic_cast<const Connector *>(document.find(connector));
    QVERIFY(arrow);
    QCOMPARE(arrow->polarity(), ConnectorPolarity::Positive);
    QVERIFY(!arrow->hasDelayMark());
    QVERIFY(document.setConnectorAnnotations(connector, ConnectorPolarity::Negative, true));
    QCOMPARE(arrow->polarity(), ConnectorPolarity::Negative);
    QVERIFY(arrow->hasDelayMark());
    const EntityId commentLink = document.createConnector(kDefaultViewId, comment, auxiliary, ConnectorPolarity::Negative);
    QCOMPARE(commentLink, EntityId(0));
    QVERIFY(!document.setConnectorAnnotations(stock, ConnectorPolarity::Positive, false));

    const ElementSnapshot snapshot = *document.capture(connector);
    Document restored;
    QVERIFY(restored.restore(*document.capture(stock)));
    QVERIFY(restored.restore(*document.capture(auxiliary)));
    QVERIFY(restored.restore(snapshot));
    const auto *copy = dynamic_cast<const Connector *>(restored.find(connector));
    QVERIFY(copy);
    QCOMPARE(copy->polarity(), ConnectorPolarity::Negative);
    QVERIFY(copy->hasDelayMark());
    QVERIFY(restored.setConnectorAnnotations(connector, ConnectorPolarity::None, false));
    QVERIFY(!document.setConnectorAnnotations(connector, ConnectorPolarity::Negative, true));
}

void TestDocument::reconnectRoutes()
{
    Document document;
    const EntityId first = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId second = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId connector = document.createConnector(kDefaultViewId, first, auxiliary);
    QVERIFY(document.reconnectConnector(connector, second, auxiliary));
    QCOMPARE(static_cast<const Connector *>(document.find(connector))->from(), second);
    QVERIFY(!document.reconnectConnector(connector, 9999, auxiliary));
    const EntityId flow = document.createFlow(kDefaultViewId, first, cloud);
    QVERIFY(document.reconnectFlow(flow, second, cloud));
    QCOMPARE(static_cast<const Flow *>(document.find(flow))->endpoints().from, second);
    QVERIFY(!document.reconnectFlow(flow, auxiliary, cloud));
}

void TestDocument::metadata()
{
    Document document;
    const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Stock);
    QVERIFY(document.setUnit(id, "people"));
    QVERIFY(document.setComment(id, "Population stock"));
    const auto *model = static_cast<const ModelElement *>(document.find(id));
    QCOMPARE(model->unit(), QString("people"));
    QCOMPARE(model->comment(), QString("Population stock"));
    QVERIFY(!document.setUnit(9999, "x"));
    QVERIFY(!document.setComment(9999, "x"));
}

void TestDocument::modelParameterMetadata()
{
    Document document;
    const EntityId literal = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setEquation(literal, "2");
    const auto *model = static_cast<const ModelElement *>(document.find(literal));
    QVERIFY(!document.isModelParameter(literal));
    QVERIFY(!model->parameterRange());
    QVERIFY(document.scalarLiteralTargetKind(literal) == ScalarLiteralTargetKind::LiteralVariable);
    QVERIFY(document.setModelParameter(literal, true));
    QCOMPARE(*model->parameterRange(), (SimulationRange {0.0, 4.0, 0.02}));
    QVERIFY(!document.setEquation(literal, "1 + 2"));
    QCOMPARE(model->equation(), QStringLiteral("2"));
    QVERIFY(document.isModelParameter(literal));

    const SimulationRange range {0.0, 10.0, 0.5};
    QVERIFY(document.setParameterRange(literal, range));
    QCOMPARE(*model->parameterRange(), range);
    QVERIFY(!document.setParameterRange(literal, SimulationRange {0.0, 10.0, 0.0}));
    QVERIFY(!document.setParameterRange(literal, std::nullopt));

    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    document.setInitialEquation(stock, "1");
    QVERIFY(document.scalarLiteralTargetKind(stock) == ScalarLiteralTargetKind::StockInitialValue);
    QVERIFY(document.setModelParameter(stock, true));
    QVERIFY(static_cast<const ModelElement *>(document.find(stock))->parameterRange());
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    document.setEquation(flow, "3");
    QVERIFY(document.scalarLiteralTargetKind(flow) == ScalarLiteralTargetKind::ConstantFlow);
    QVERIFY(!document.isModelParameter(flow));
    QVERIFY(document.setModelParameter(flow, true));
    QVERIFY(static_cast<const ModelElement *>(document.find(flow))->parameterRange());

    const ElementSnapshot captured = *document.capture(literal);
    Document restored;
    QVERIFY(restored.restore(captured));
    const auto *restoredModel = static_cast<const ModelElement *>(restored.find(literal));
    QVERIFY(restoredModel && restoredModel->isModelParameter());
    QCOMPARE(*restoredModel->parameterRange(), range);
    ElementSnapshot invalid = captured;
    invalid.parameterRange->step = 0.0;
    Document rejected;
    QVERIFY(!rejected.restore(invalid));
    invalid = captured;
    invalid.modelParameter = false;
    Document invalidNonParameter;
    QVERIFY(!invalidNonParameter.restore(invalid));

    QVERIFY(document.setModelParameter(literal, false));
    QVERIFY(!model->parameterRange());
    QVERIFY(document.setEquation(literal, "1 + 2"));
    QVERIFY(!document.setModelParameter(literal, true));
    QVERIFY(document.setEquation(literal, "4"));
    QVERIFY(document.setModelParameter(literal, true));
    QCOMPARE(*model->parameterRange(), (SimulationRange {0.0, 8.0, 0.04}));
    QVERIFY(document.setParameterRange(literal, range));
    QVERIFY(document.setEquation(literal, "12"));
    QCOMPARE(*model->parameterRange(), (SimulationRange {0.0, 24.0, 0.12}));
}

void TestDocument::constantVariableClassification()
{
    Document document;
    const EntityId literal = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId expression = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId reference = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setEquation(literal, "+8.123e-10");
    document.setEquation(expression, "1 + 2");
    document.setEquation(reference, "Variable1");
    QVERIFY(document.isLiteralVariable(literal));
    QVERIFY(!document.isLiteralVariable(expression));
    QVERIFY(!document.isLiteralVariable(reference));
    QVERIFY(document.setEquation(literal, "-2"));
    QVERIFY(document.isLiteralVariable(literal));
    QVERIFY(document.setEquation(expression, "3"));
    QVERIFY(document.isLiteralVariable(expression));
    QVERIFY(document.isScalarLiteralVariable(expression));
    const auto *expressionElement = static_cast<const ModelElement *>(document.find(expression));
    QVERIFY(expressionElement);
    QCOMPARE(numericLiteralValue(expressionElement->formula()).value_or(0.0), 3.0);
    QVERIFY(document.setEquation(literal, "1 +"));
    QVERIFY(!document.isLiteralVariable(literal));

    const EntityId array = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setEquation(array, "1, -2");
    QVERIFY(document.isLiteralVariable(array));
    QVERIFY(!document.isScalarLiteralVariable(array));
    const EntityId dimensioned = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.setEquation(dimensioned, "1");
    QVERIFY(document.defineDimension("N", 2));
    QVERIFY(document.setDimensions(dimensioned, {"N"}));
    QVERIFY(document.isLiteralVariable(dimensioned));
    QVERIFY(!document.isScalarLiteralVariable(dimensioned));
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    document.setInitialEquation(stock, "1");
    QVERIFY(!document.isLiteralVariable(stock));
    QVERIFY(!document.isLiteralVariable(9999));
}

void TestDocument::simulationAssertionDefinitions()
{
    Document document;
    const EntityId stockId = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flowId = document.createFlow(kDefaultViewId, stockId, cloud);
    const EntityId variableId = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const auto *stock = static_cast<const ModelElement *>(document.find(stockId));
    const auto *flow = static_cast<const ModelElement *>(document.find(flowId));
    const auto *variable = static_cast<const ModelElement *>(document.find(variableId));
    QVERIFY(stock->boundaryCheck() && stock->boundaryCheck()->enabled);
    QVERIFY(flow->boundaryCheck() && flow->boundaryCheck()->enabled);
    QCOMPARE(stock->boundaryCheck()->minimum, 0.0);
    QVERIFY(std::isinf(stock->boundaryCheck()->maximum));
    QVERIFY(variable->boundaryCheck() && !variable->boundaryCheck()->enabled);

    QVERIFY(document.setEquation(variableId, "2"));
    QVERIFY(!variable->boundaryCheck());
    QVERIFY(!document.setBoundaryCheck(variableId, {true, 0.0, 1.0}));
    QVERIFY(document.setEquation(variableId, "TIME"));
    QVERIFY(variable->boundaryCheck() && !variable->boundaryCheck()->enabled);
    QVERIFY(document.setBoundaryCheck(variableId, {true, -10.0, -2.0}));
    QCOMPARE(variable->boundaryCheck()->maximum, -2.0);
    ElementSnapshot literalEdit = *document.capture(variableId);
    literalEdit.equation = QStringLiteral("4");
    QVERIFY(document.apply(literalEdit));
    QVERIFY(!variable->boundaryCheck());
    QVERIFY(document.setEquation(variableId, "TIME"));

    const double infinity = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    QVERIFY(!document.setBoundaryCheck(stockId, {true, 0.0, -1.0}));
    QVERIFY(!document.setBoundaryCheck(flowId, {true, 0.0, 0.0}));
    QVERIFY(!document.setBoundaryCheck(stockId, {true, 1.0, 1.0}));
    QVERIFY(!document.setBoundaryCheck(stockId, {true, infinity, infinity}));
    QVERIFY(!document.setBoundaryCheck(stockId, {true, -infinity, -infinity}));
    QVERIFY(!document.setBoundaryCheck(stockId, {true, nan, 1.0}));
    QVERIFY(document.setBoundaryCheck(stockId, {true, -infinity, infinity}));
    QVERIFY(document.setBoundaryCheck(flowId, {false, -10.0, 10.0}));

    document.rename(variableId, "Input");
    ConditionalAssertionData assertion;
    assertion.displayName = "Valid input";
    assertion.precondition = "TIME >= 0";
    assertion.consequences = {QStringLiteral("Input >= 0"), QStringLiteral("Input < 10")};
    QVERIFY(document.defineAssertion(assertion));
    QVERIFY(!document.defineAssertion(assertion));
    QCOMPARE(document.assertions().size(), std::size_t(1));
    const ConditionalAssertion *stored = document.findAssertion("valid_input");
    QVERIFY(stored && stored->enabled());
    QCOMPARE(stored->consequences().size(), 2);
    QVERIFY(document.rename(variableId, "Final Input"));
    QCOMPARE(stored->consequences()[0].source(), QStringLiteral("Final Input >= 0"));

    ConditionalAssertionData updated = assertion;
    updated.displayName = "Renamed assertion";
    updated.precondition.clear();
    updated.consequences = {QStringLiteral("Final Input >= 0")};
    QVERIFY(document.setAssertion("valid_input", updated));
    QVERIFY(!document.findAssertion("valid_input"));
    stored = document.findAssertion("renamed_assertion");
    QVERIFY(stored && stored->precondition().source().isEmpty());
    QCOMPARE(stored->consequences().size(), 1);
    updated.displayName = "Renamed assertion";
    updated.consequences.clear();
    QVERIFY(!document.setAssertion("renamed_assertion", updated));
    QCOMPARE(stored->consequences().size(), 1);

    ElementSnapshot captured = *document.capture(stockId);
    Document restored;
    QVERIFY(restored.restore(captured));
    QCOMPARE(restored.find(stockId)->kind(), ElementKind::Stock);
    QCOMPARE(*static_cast<const ModelElement *>(restored.find(stockId))->boundaryCheck(), *stock->boundaryCheck());
    QVERIFY(document.removeAssertion("renamed_assertion"));
    QVERIFY(document.assertions().empty());
    QVERIFY(document.defineAssertion(assertion));
    document.clear();
    QVERIFY(document.assertions().empty());
}

void TestDocument::applyFailureIsAtomic()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId otherStock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId cloud = document.createCloud(kDefaultViewId);
    const EntityId flow = document.createFlow(kDefaultViewId, stock, cloud);
    QVERIFY(document.rename(stock, "Population"));
    QVERIFY(document.setInitialEquation(stock, "100"));
    QVERIFY(document.setUnit(stock, "people"));
    QVERIFY(document.setComment(stock, "Initial"));
    QVERIFY(document.setFontStyle(kDefaultViewId, stock, {"Arial", 18}));

    const ElementSnapshot original = *document.capture(stock);
    ElementSnapshot edit = original;
    edit.displayName = "Stock2";
    edit.initialEquation = "200";
    edit.unit = "invalid";
    QVERIFY(!document.apply(edit));
    QCOMPARE(*document.capture(stock), original);

    const ElementViewSnapshot originalProjection = *document.captureProjection(kDefaultViewId, stock);
    ElementViewSnapshot projectionEdit = originalProjection;
    projectionEdit.projection.font = {"Arial", -1};
    QVERIFY(!document.setFontStyle(kDefaultViewId, stock, projectionEdit.projection.font));
    QCOMPARE(*document.captureProjection(kDefaultViewId, stock), originalProjection);

    edit = original;
    edit.equation = "400";
    edit.displayName = "Updated";
    QVERIFY(document.apply(edit));
    QCOMPARE(*document.capture(stock), edit);
    QVERIFY(document.model().findByName("updated"));
    QVERIFY(document.setPosition(kDefaultViewId, stock, {50.0, 75.0}));
    QCOMPARE(document.view(kDefaultViewId).position(stock), Vec2({50.0, 75.0}));

    const ElementSnapshot originalFlow = *document.capture(flow);
    ElementSnapshot flowEdit = originalFlow;
    flowEdit.flowEndpoints = {0, cloud};
    QVERIFY(!document.apply(flowEdit));
    QCOMPARE(*document.capture(flow), originalFlow);
    flowEdit = originalFlow;
    flowEdit.flowEndpoints = {otherStock, cloud};

    const EntityId otherFlow = document.createFlow(kDefaultViewId, otherStock, cloud);
    QVERIFY(otherFlow != 0);
    const ElementSnapshot originalOtherFlow = *document.capture(otherFlow);
    QVERIFY(!document.apply(flowEdit));
    QCOMPARE(*document.capture(flow), originalFlow);
    QCOMPARE(*document.capture(otherFlow), originalOtherFlow);

    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId connector = document.createConnector(kDefaultViewId, stock, auxiliary);
    const ElementSnapshot originalConnector = *document.capture(connector);
    ElementSnapshot connectorEdit = originalConnector;
    connectorEdit.from = 0;
    QVERIFY(!document.apply(connectorEdit));
    QCOMPARE(*document.capture(connector), originalConnector);

    QVERIFY(document.defineDimension("Dim", 2));
    QVERIFY(document.setDimensions(stock, {"dim"}));
    QVERIFY(document.setElementEquation(stock, {0}, "1"));
    QVERIFY(document.setElementEquation(stock, {1}, "2"));
    const ElementSnapshot originalArray = *document.capture(stock);
    edit = originalArray;
    edit.equation = "1";
    QVERIFY(!document.apply(edit));
    QCOMPARE(*document.capture(stock), originalArray);
}

void TestDocument::definitionTypeReplacement()
{
    Document document;
    const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable, {23.0, 37.0});
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QVERIFY(document.rename(id, "Input Value"));
    QVERIFY(document.setEquation(id, "2 + 3"));
    QVERIFY(document.setEquation(output, "Input Value * 2"));

    ElementSnapshot data = *document.capture(id);
    data.kind = ElementKind::Data;
    data.dataInterpolation = DataInterpolationMode::HoldBackward;
    QVERIFY(document.apply(data));
    QVERIFY(dynamic_cast<const DataVariable *>(document.find(id)));
    QVERIFY(!static_cast<const ModelElement *>(document.find(id))->boundaryCheck());
    QCOMPARE(document.find(id)->id(), id);
    QCOMPARE(document.findByName("Input Value")->id(), id);
    QCOMPARE(document.view(kDefaultViewId).position(id), Vec2({23.0, 37.0}));
    QCOMPARE(static_cast<const ModelElement *>(document.find(id))->equation(), QStringLiteral("2 + 3"));
    QCOMPARE(static_cast<const ModelElement *>(document.find(output))->equation(), QStringLiteral("Input Value * 2"));
    QVERIFY(document.setDataDefinition(id, QString(), DataInterpolationMode::HoldBackward,
        *DataSeries::create({0.0, 1.0}, {2.0, 3.0})));

    ElementSnapshot lookup = *document.capture(id);
    lookup.kind = ElementKind::Lookup;
    lookup.equation.clear();
    lookup.rawSeries = {};
    lookup.dataInterpolation = DataInterpolationMode::Interpolate;
    lookup.lookup = LookupDefinition::create({0.0, 1.0}, {0.0, 1.0}, LookupKind::Continuous);
    QVERIFY(document.apply(lookup));
    QVERIFY(dynamic_cast<const Lookup *>(document.find(id)));
    QVERIFY(static_cast<const ModelElement *>(document.find(id))->lookup());
    QCOMPARE(document.findByName("Input Value")->id(), id);
    lookup = *document.capture(id);

    ElementSnapshot invalid = lookup;
    invalid.kind = ElementKind::Data;
    invalid.equation = QStringLiteral("1");
    invalid.lookup.reset();
    invalid.lookupAlternatives.reset();
    invalid.rawSeries = *DataSeries::create({0.0}, {1.0});
    QVERIFY(!document.apply(invalid));
    QCOMPARE(*document.capture(id), lookup);
    invalid.kind = ElementKind::Stock;
    QVERIFY(!document.apply(invalid));
    QCOMPARE(*document.capture(id), lookup);

    ElementSnapshot auxiliary = lookup;
    auxiliary.kind = ElementKind::Variable;
    auxiliary.lookup.reset();
    auxiliary.lookupAlternatives.reset();
    auxiliary.equation = QStringLiteral("3");
    QVERIFY(document.apply(auxiliary));
    QVERIFY(dynamic_cast<const Variable *>(document.find(id)));
    QVERIFY(!static_cast<const ModelElement *>(document.find(id))->lookup());
    QCOMPARE(static_cast<const ModelElement *>(document.find(id))->equation(), QStringLiteral("3"));
    const EntityId next = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QVERIFY(next != id && next != output);

    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const ElementSnapshot originalStock = *document.capture(stock);
    ElementSnapshot forbidden = originalStock;
    forbidden.kind = ElementKind::Variable;
    QVERIFY(!document.apply(forbidden));
    QCOMPARE(*document.capture(stock), originalStock);
}

void TestDocument::validation()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    const EntityId first = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId second = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(stock, "\u5E93\u5B58");
    document.setInitialEquation(stock, "100");
    document.rename(first, "\u8F85\u52A9 \u53D8\u91CF");
    document.setEquation(first, "Variable2 + Missing");
    document.setEquation(second, "\"\u8F85\u52A9 \u53D8\u91CF\"");
    document.createConnector(kDefaultViewId, first, second);
    document.createConnector(kDefaultViewId, second, first);
    const auto issues = validateDocument(document);
    bool undefined = false;
    bool cycle = false;
    bool unused = false;
    for (const ModelIssue &issue : issues) {
        undefined = undefined || issue.message.contains("Undefined variable");
        cycle = cycle || issue.message.contains("cycle");
        unused = unused || issue.severity == IssueSeverity::Warning;
    }
    QVERIFY(undefined);
    QVERIFY(cycle);
    QVERIFY(unused);

    document.setEquation(first, "\u5E93\u5B58 + ");
    QVERIFY(!validateDocument(document).empty());

    Document assertions;
    const EntityId input = assertions.createVariable(kDefaultViewId, ElementKind::Variable);
    assertions.setEquation(input, "TIME");
    ConditionalAssertionData invalid;
    invalid.displayName = "Random assertion";
    invalid.consequences = {QStringLiteral("RANDOM(0, 1)")};
    QVERIFY(assertions.defineAssertion(invalid));
    QVector<ModelIssue> assertionIssues = validateSimulationAssertions(assertions);
    QCOMPARE(assertionIssues.size(), 1);
    QCOMPARE(assertionIssues.front().code, QStringLiteral("impure-assertion"));
    QCOMPARE(assertionIssues.front().severity, IssueSeverity::Error);
    invalid.enabled = false;
    QVERIFY(assertions.setAssertion(QStringLiteral("random_assertion"), invalid));
    assertionIssues = validateSimulationAssertions(assertions);
    QCOMPARE(assertionIssues.size(), 1);
    QCOMPARE(assertionIssues.front().code, QStringLiteral("impure-assertion"));
    QCOMPARE(assertionIssues.front().severity, IssueSeverity::Warning);
    const QVector<ModelIssue> allIssues = validateDocument(assertions);
    QVERIFY(std::any_of(allIssues.begin(), allIssues.end(), [](const ModelIssue &issue) {
        return issue.code == QStringLiteral("impure-assertion") && issue.severity == IssueSeverity::Warning;
    }));
}

QObject *createTestDocument()
{
    return new TestDocument;
}
#include "TestDocument.moc"
