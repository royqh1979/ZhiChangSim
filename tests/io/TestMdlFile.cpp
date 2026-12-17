#include <core/Identifier.h>
#include <core/LoopAnalysis.h>
#include <core/UnitAnalysis.h>
#include <core/formula/Analysis.h>
#include <core/formula/Evaluation.h>
#include <core/simulation/Simulation.h>
#include <io/DocumentFile.h>
#include <io/MdlFile.h>

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <cmath>

using namespace qds::core;
using qds::io::MdlFile;

namespace {

class TestMdlFile : public QObject
{
    Q_OBJECT

private slots:
    void absModel();
    void teacupModel();
    void rabbitModel();
    void connectorAnnotations();
    void loopIdentifiers();
    void loopIdentifierDocumentRoundTrip();
    void additionalSketchViewIgnored();
    void unicodeAndQuotedNames();
    void assignmentFormsAndContinuation();
    void longestSymbolMatch();
    void multipleElementEquations();
    void literalArrays();
    void arrayCorpusModels();
    void numericRanges();
    void macroModel();
    void specialCharacterModel();
    void complexNetRate();
    void openCloudLifecycle();
    void layerMapping();
    void invalidInput_data();
    void invalidInput();
    void lookupDefinitionsAndWithLookup();
    void dataEquations();
    void getDataFunctionModels();
    void extendedRandomFunctions();
    void pulseSourceDisambiguation();
    void noiseSeedSetting();
    void parameterRanges();
    void gameFunction();
    void documentFileRoundTrip();
    void loopAnalysis();
    void unitAnalysis();
};

Document import(const QString &text)
{
    Document document;
    QString error;
    QVector<ModelIssue> warnings;
    const bool ok = MdlFile::importText(text, document, &error, &warnings);
    if (!ok)
        qWarning() << error;
    return ok ? std::move(document) : Document {};
}

Document importFile(const QString &path)
{
    Document document;
    QString error;
    QVector<ModelIssue> warnings;
    const bool ok = MdlFile::importFile(path, document, &error, &warnings);
    if (!ok)
        qWarning() << error;
    return ok ? std::move(document) : Document {};
}

const Flow *flow(const Document &document, const QString &name)
{
    return dynamic_cast<const Flow *>(document.findByName(name));
}

const Connector *connector(const Document &document, EntityId from, EntityId to)
{
    for (const ViewElement *element : document.view(kDefaultViewId).elements()) {
        if (element->kind() != ElementKind::Connector)
            continue;
        const auto *candidate = static_cast<const Connector *>(element);
        if (candidate->from() == from && candidate->to() == to)
            return candidate;
    }
    return nullptr;
}

int connectorCount(const Document &document)
{
    int result = 0;
    for (const ViewElement *element : document.view(kDefaultViewId).elements())
        result += element->kind() == ElementKind::Connector ? 1 : 0;
    return result;
}

int cloudCount(const Document &document)
{
    int result = 0;
    for (const DocumentElement &element : document.elements())
        result += element.kind() == ElementKind::Cloud ? 1 : 0;
    return result;
}

int unconnectedCloudCount(const Document &document)
{
    int result = 0;
    for (const DocumentElement &element : document.elements()) {
        if (element.kind() != ElementKind::Cloud)
            continue;
        bool connected = false;
        for (const ModelElement &candidate : document.model().elements()) {
            if (candidate.kind() != ElementKind::Flow)
                continue;
            const FlowEndpoints endpoints = static_cast<const Flow &>(candidate).endpoints();
            connected = connected || endpoints.from == element.id() || endpoints.to == element.id();
        }
        result += connected ? 0 : 1;
    }
    return result;
}

QString rabbitText()
{
    return QStringLiteral(R"MDL({UTF-8}
births = Population * birth rate
~ Person/Year
~ Births per year.
|
deaths = Population / average lifetime
~ Person/Year
~ Deaths per year.
|
Population = INTEG(births - deaths, 100)
~ Person
~ Population.
|
birth rate = 0.04
~ 1/Year
~ Birth rate.
|
average lifetime = 25
~ Year
~ Average lifetime.
|
FINAL TIME = 80
~ Year
~ Final time.
|
INITIAL TIME = 0
~ Year
~ Initial time.
|
SAVEPER = TIME STEP
~ Year
~ Save interval.
|
TIME STEP = 0.5
~ Year
~ Time step.
|
\\\---/// Sketch information - do not modify anything except names
V300  Do not put anything below this section - it will be ignored
*View 1
$192-192-192,0,Times New Roman|12||0-0-0|0-0-0|0-0-255|-1--1--1|-1--1--1|96,96,100,0
10,1,Population,275,69,40,20,3,3,0,0,0,0,0,0
12,2,48,91,71,8,8,0,3,0,0,-1,0,0,0
1,3,5,1,4,0,0,22,0,0,0,-1--1--1,,1|(204,71)|
1,4,5,2,100,0,0,22,0,0,0,-1--1--1,,1|(130,71)|
11,5,48,167,71,6,8,34,3,0,0,1,0,0,0
10,6,births,167,90,19,11,40,3,0,0,-1,0,0,0
12,7,48,487,70,8,8,0,3,0,0,-1,0,0,0
1,8,10,7,4,0,0,22,0,0,0,-1--1--1,,1|(441,70)|
1,9,10,1,100,0,0,22,0,0,0,-1--1--1,,1|(353,70)|
11,10,48,397,70,6,8,34,3,0,0,1,0,0,0
10,11,deaths,397,89,22,11,40,3,0,0,-1,0,0,0
10,12,birth rate,99,118,29,11,8,3,0,0,0,0,0,0
10,13,average lifetime,508,104,49,11,8,3,0,0,0,0,0,0
1,14,12,6,0,0,0,0,0,64,0,-1--1--1,,1|(130,104)|
1,15,13,11,0,0,0,0,0,64,0,-1--1--1,,1|(445,95)|
12,16,0,269,22,37,9,8,4,0,0,-1,0,0,0
Comment
1,17,1,5,1,0,0,0,0,64,0,-1--1--1,,1|(203,31)|
1,18,1,10,1,0,0,0,0,64,0,-1--1--1,,1|(349,27)|
///---\\\
)MDL");
}

void TestMdlFile::absModel()
{
    Document document = importFile(QStringLiteral(QDS_ABS_MDL_PATH));
    const Stock *stock = dynamic_cast<const Stock *>(document.findByName("StockA"));
    QVERIFY(stock);
    QCOMPARE(stock->initialEquation(), QString("-10"));
    const Flow *flowA = flow(document, "FlowA");
    QVERIFY(flowA);
    QCOMPARE(flowA->equation(), QString("1"));
    QCOMPARE(document.find(flowA->endpoints().to)->id(), stock->id());
    QCOMPARE(document.find(flowA->endpoints().from)->kind(), ElementKind::Cloud);
    const ModelElement *testAbs = document.findByName("test abs");
    QVERIFY(testAbs);
    QCOMPARE(testAbs->equation(), QString("ABS(StockA)"));
    QVERIFY(connector(document, stock->id(), testAbs->id()));
    QCOMPARE(connectorCount(document), 1);
    QCOMPARE(cloudCount(document), 1);
    QCOMPARE(unconnectedCloudCount(document), 0);
    QCOMPARE(document.simulationSettings().initialTime(), 0.0);
    QCOMPARE(document.simulationSettings().finalTime(), 20.0);
    QCOMPARE(document.simulationSettings().timeStep(), 1.0);
    QCOMPARE(document.simulationSettings().savePeriod(), 1.0);
    QVERIFY(document.simulationSettings().savePerTimeStep());
    QCOMPARE(document.simulationSettings().timeUnit(), QString("Month"));
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    QCOMPARE(run.series("test_abs").front(), 10.0);
}

void TestMdlFile::teacupModel()
{
    Document document = importFile(QStringLiteral(QDS_TEACUP_MDL_PATH));
    const Stock *stock = dynamic_cast<const Stock *>(document.findByName("Teacup Temperature"));
    QVERIFY(stock);
    QCOMPARE(stock->initialEquation(), QString("180"));
    const Flow *heatLoss = flow(document, "Heat Loss to Room");
    QVERIFY(heatLoss);
    QCOMPARE(heatLoss->equation(), QString("(Teacup Temperature - Room Temperature) / Characteristic Time"));
    QCOMPARE(document.find(heatLoss->endpoints().from)->id(), stock->id());
    QCOMPARE(document.find(heatLoss->endpoints().to)->kind(), ElementKind::Cloud);
    QCOMPARE(document.view(kDefaultViewId).position(stock->id()).x, 300.0);
    QCOMPARE(document.view(kDefaultViewId).position(heatLoss->endpoints().to).x, 480.0);
    const ModelElement *room = document.findByName("Room Temperature");
    const ModelElement *characteristic = document.findByName("Characteristic Time");
    QVERIFY(connector(document, stock->id(), heatLoss->id()));
    QVERIFY(connector(document, room->id(), heatLoss->id()));
    QVERIFY(connector(document, characteristic->id(), heatLoss->id()));
    QCOMPARE(connectorCount(document), 3);
    QCOMPARE(cloudCount(document), 1);
    QCOMPARE(unconnectedCloudCount(document), 0);
    QCOMPARE(document.simulationSettings().initialTime(), 0.0);
    QCOMPARE(document.simulationSettings().finalTime(), 30.0);
    QCOMPARE(document.simulationSettings().timeStep(), 0.125);
    QCOMPARE(document.simulationSettings().savePeriod(), 0.125);
    QVERIFY(document.simulationSettings().savePerTimeStep());
    QCOMPARE(document.simulationSettings().timeUnit(), QString("Minute"));
    QCOMPARE(document.simulationSettings().integrationMethod(), IntegrationMethod::Euler);
    const SimulationCompileResult compiled = compileSimulation(document);
    if (!compiled.plan) {
        for (const ModelIssue &issue : compiled.issues)
            qWarning() << issue.code << issue.message;
    }
    QVERIFY(compiled.plan);
    const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    const QVector<double> temperature = run.series("teacup_temperature");
    QVERIFY(!temperature.isEmpty());
    QCOMPARE(temperature.front(), 180.0);
    const double expectedFinal = 70.0 + 110.0 * std::pow(1.0 - 0.125 / 10.0, 240);
    QVERIFY(std::abs(temperature.back() - expectedFinal) < 1e-8);

    QString error;
    QVector<ModelIssue> warnings;
    Document withWarnings;
    QVERIFY(MdlFile::importFile(QStringLiteral(QDS_TEACUP_MDL_PATH), withWarnings, &error, &warnings));
    QVERIFY(!warnings.isEmpty());
    QCOMPARE(warnings.front().code, QString("mdl-range-not-preserved"));
}

void TestMdlFile::rabbitModel()
{
    Document document = import(rabbitText());
    const ModelElement *population = document.findByName("Population");
    const Flow *births = flow(document, "births");
    const Flow *deaths = flow(document, "deaths");
    const ModelElement *birthRate = document.findByName("birth rate");
    const ModelElement *lifetime = document.findByName("average lifetime");
    QVERIFY(population && births && deaths && birthRate && lifetime);
    QCOMPARE(document.find(births->endpoints().to)->id(), population->id());
    QCOMPARE(document.find(births->endpoints().from)->kind(), ElementKind::Cloud);
    QCOMPARE(document.find(deaths->endpoints().from)->id(), population->id());
    QCOMPARE(document.find(deaths->endpoints().to)->kind(), ElementKind::Cloud);
    const Connector *birthRateArrow = connector(document, birthRate->id(), births->id());
    QVERIFY(birthRateArrow);
    QCOMPARE(document.view(kDefaultViewId).route(birthRateArrow->id()).mode, RouteMode::Bezier);
    QCOMPARE(document.view(kDefaultViewId).route(birthRateArrow->id()).controlPoints.size(), 1);
    QVERIFY(connector(document, lifetime->id(), deaths->id()));
    QVERIFY(connector(document, population->id(), births->id()));
    QVERIFY(connector(document, population->id(), deaths->id()));
    QCOMPARE(connectorCount(document), 4);
    QCOMPARE(cloudCount(document), 2);
    QCOMPARE(unconnectedCloudCount(document), 0);
    QCOMPARE(document.view(kDefaultViewId).position(births->endpoints().from).x, 100.0);
    QCOMPARE(document.view(kDefaultViewId).position(deaths->endpoints().to).x, 480.0);
    int comments = 0;
    for (const ViewElement *element : document.view(kDefaultViewId).elements()) {
        if (element->kind() == ElementKind::Comment) {
            ++comments;
            QCOMPARE(static_cast<const Comment &>(*element).content(), QString("Comment"));
        }
    }
    QCOMPARE(comments, 1);
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    QCOMPARE(run.series("population").front(), 100.0);
}

void TestMdlFile::connectorAnnotations()
{
    QString text = QStringLiteral("x1=1~~|\n");
    for (int index = 2; index <= 7; ++index)
        text += QStringLiteral("x%1=1~~|\n").arg(index);
    text += QStringLiteral("\\\\\\---/// Sketch\nV300\n*View 1\n");
    for (int index = 1; index <= 7; ++index)
        text += QStringLiteral("10,%1,x%1,%2,100,20,8,3,0,0,0,0,0,0\n").arg(index).arg(index * 100);
    const int polarities[] = {43, 83, 115, 45, 79, 48};
    for (int index = 0; index < 6; ++index) {
        text += QStringLiteral("1,%1,1,%2,0,0,%3,0,0,0,0,-1--1--1,,0|\n")
            .arg(index + 8).arg(index + 2).arg(polarities[index]);
    }
    text += QStringLiteral("///---\\\\\\\n");
    Document document = import(text);
    const ConnectorPolarity expected[] = {
        ConnectorPolarity::Positive, ConnectorPolarity::Positive, ConnectorPolarity::Positive,
        ConnectorPolarity::Negative, ConnectorPolarity::Negative, ConnectorPolarity::Negative};
    for (int index = 0; index < 6; ++index) {
        const Connector *arrow = connector(document, document.findByName("x1")->id(),
            document.findByName(QStringLiteral("x%1").arg(index + 2))->id());
        QVERIFY(arrow);
        QCOMPARE(arrow->polarity(), expected[index]);
        QVERIFY(!arrow->hasDelayMark());
    }
}

void TestMdlFile::loopIdentifiers()
{
    Document document = import(QStringLiteral(
        "x=1~~|\n"
        "\\\\\\---/// Sketch\nV300\n*View 1\n"
        "12,4,0,10,20,23,23,4,0,0,0,0,0,0,0\n"
        "12,2,1,30,40,23,23,4,0,0,0,0,0,0,0\n"
        "12,1,2,50,60,23,23,5,0,0,0,0,0,0,0\n"
        "12,3,3,70,80,23,23,4,0,0,0,0,0,0,0\n"
        "12,5,0,90,100,37,9,8,4,0,0,0,0,0,0\n"
        "Ordinary comment\n"
        "///---\\\\\\\n"));
    QVector<const LoopIdentifier *> loops;
    int comments = 0;
    for (const ViewElement *element : document.view(kDefaultViewId).elements()) {
        if (element->kind() == ElementKind::LoopIdentifier)
            loops.push_back(static_cast<const LoopIdentifier *>(element));
        if (element->kind() == ElementKind::Comment) {
            ++comments;
            QCOMPARE(static_cast<const Comment &>(*element).content(), QString("Ordinary comment"));
        }
    }
    QCOMPARE(loops.size(), 4);
    QCOMPARE(comments, 1);
    std::sort(loops.begin(), loops.end(), [](const LoopIdentifier *left, const LoopIdentifier *right) {
        return left->id() < right->id();
    });
    QCOMPARE(loops[0]->loopKind(), LoopKind::Reinforcing);
    QCOMPARE(loops[0]->direction(), LoopDirection::CounterClockwise);
    QCOMPARE(loops[0]->serial(), 1);
    QCOMPARE(loops[1]->loopKind(), LoopKind::Balancing);
    QCOMPARE(loops[1]->serial(), 1);
    QCOMPARE(loops[2]->loopKind(), LoopKind::Balancing);
    QCOMPARE(loops[2]->serial(), 2);
    QCOMPARE(loops[3]->loopKind(), LoopKind::Generic);
    QCOMPARE(loops[3]->serial(), 1);
    QCOMPARE(loops[1]->direction(), LoopDirection::Clockwise);
    QCOMPARE(document.view(kDefaultViewId).position(loops[1]->id()), Vec2({40.0, 40.0}));
    QVERIFY(loops[0]->name().isEmpty());

    Document wfinv = importFile(QStringLiteral(QDS_WFINV_MDL_PATH));
    int wfinvLoops = 0;
    int emptyComments = 0;
    for (const ViewElement *element : wfinv.view(kDefaultViewId).elements()) {
        if (element->kind() == ElementKind::Comment && static_cast<const Comment &>(*element).content().isEmpty())
            ++emptyComments;
        const auto *loop = dynamic_cast<const LoopIdentifier *>(element);
        if (!loop)
            continue;
        ++wfinvLoops;
        QCOMPARE(loop->loopKind(), LoopKind::Balancing);
        QCOMPARE(loop->serial(), 1);
        QCOMPARE(loop->direction(), LoopDirection::Clockwise);
        QCOMPARE(wfinv.view(kDefaultViewId).position(loop->id()), Vec2({600.0, 160.0}));
    }
    QCOMPARE(wfinvLoops, 1);
    QCOMPARE(emptyComments, 0);
}

void TestMdlFile::loopIdentifierDocumentRoundTrip()
{
    Document document;
    const EntityId loop = document.createLoopIdentifier(kDefaultViewId,
        LoopKind::Reinforcing, LoopDirection::CounterClockwise, "Growth\nEngine", {12.0, 34.0});
    QVERIFY(loop != 0);
    QVERIFY(document.setFontStyle(kDefaultViewId, loop, {"Arial", 16}));
    const LayerId annotations = document.createLayer(kDefaultViewId, QStringLiteral("Annotations"));
    QVERIFY(document.setElementLayer(kDefaultViewId, loop, annotations));
    const QByteArray xml = qds::io::DocumentFile::toXml(document, {}, nullptr);
    QVERIFY(!xml.isEmpty());
    Document loaded;
    qds::io::Workspace workspace;
    QString error;
    QVERIFY2(qds::io::DocumentFile::fromXml(xml, loaded, workspace, &error), qPrintable(error));
    const auto *restored = dynamic_cast<const LoopIdentifier *>(loaded.find(loop));
    QVERIFY(restored);
    QCOMPARE(restored->loopKind(), LoopKind::Reinforcing);
    QCOMPARE(restored->direction(), LoopDirection::CounterClockwise);
    QCOMPARE(restored->serial(), 1);
    QCOMPARE(restored->name(), QString("Growth\nEngine"));
    QCOMPARE(loaded.view(kDefaultViewId).position(loop), Vec2({12.0, 34.0}));
    QCOMPARE(loaded.view(kDefaultViewId).fontStyle(loop), FontStyle({"Arial", 16}));
    QCOMPARE(loaded.view(kDefaultViewId).layerId(loop), annotations);

    QByteArray invalid = xml;
    invalid.replace("serial=\"1\"", "serial=\"2\"");
    Document rejected;
    QVERIFY(!qds::io::DocumentFile::fromXml(invalid, rejected, workspace, &error));
}

void TestMdlFile::additionalSketchViewIgnored()
{
    Document document;
    QString error;
    QVector<ModelIssue> warnings;
    QVERIFY2(MdlFile::importText(QStringLiteral(
        "x=1~~|\n"
        "\\\\\\---/// Sketch\nV300\n*View 1\n"
        "10,1,x,100,120,20,8,8,3,0,0,0,0,0,0\n"
        "*View 2\n"
        "10,1,x,900,800,20,8,8,3,0,0,0,0,0,0\n"
        "///---\\\\\\\n"), document, &error, &warnings), qPrintable(error));
    QCOMPARE(document.view(kDefaultViewId).position(document.findByName("x")->id()).x, 100.0);
    QCOMPARE(warnings.size(), 1);
    QCOMPARE(warnings.front().code, QString("mdl-additional-view-ignored"));
}

void TestMdlFile::unicodeAndQuotedNames()
{
    const QString stockName = QStringLiteral("\u5b58\u91cf");
    const QString flowName = QStringLiteral("\u6d41\u5165");
    const QString text = QStringLiteral("%1=INTEG(%2,-10)~~|\n%2=1~~|\nresult=ABS(%1)+\"A&B\"~~|\n\"A&B\"=2~~|")
        .arg(stockName, flowName);
    Document document = import(text);
    const ModelElement *stock = document.findByName(stockName);
    QVERIFY(stock);
    const ModelElement *result = document.findByName("result");
    QVERIFY(result);
    QCOMPARE(result->equation(), QString("ABS(%1)+\"A&B\"").arg(stockName));
    QVERIFY(result->formula().root());
    QVERIFY(result->formula().issues().isEmpty());
}

void TestMdlFile::assignmentFormsAndContinuation()
{
    Document document = import(QStringLiteral(
        "Capitalized Variable=5~~|\n"
        "lowercase reference=capitalized variable~~|\n"
        "data value := 2~~|\n"
        "fixed value == 3~~|\n"
        "braced=1 + {ignored comment} 2~~|\n"
        "continued=1 + \\\n 2~~|\n"
        "documented=1~unit~company's model|\n"
        "following=4~~|\n"));
    QCOMPARE(document.findByName("lowercase reference")->equation(), QString("Capitalized Variable"));
    QCOMPARE(document.findByName("data value")->equation(), QString("2"));
    QCOMPARE(document.findByName("fixed value")->equation(), QString("3"));
    QCOMPARE(document.findByName("braced")->equation(), QString("1 +  2"));
    QCOMPARE(document.findByName("continued")->equation(), QString("1 +  2"));
    QCOMPARE(document.findByName("documented")->comment(), QString("company's model"));
    QCOMPARE(document.findByName("following")->equation(), QString("4"));
}

void TestMdlFile::longestSymbolMatch()
{
    const QString apostropheName = QStringLiteral("\u00e9rosion d'action");
    Document document = import(QStringLiteral("a=1~~|\na b=2~~|\nresult=a b + a~~|\n%1=2~~|\napostrophe result=%1~~|")
        .arg(apostropheName));
    QCOMPARE(document.findByName("result")->equation(), QString("a b + a"));
    QCOMPARE(document.findByName("apostrophe result")->equation(), apostropheName);
    QVERIFY(document.findByName("apostrophe result")->formula().issues().isEmpty());
}

void TestMdlFile::multipleElementEquations()
{
    Document document = import(QStringLiteral(
        "fruits: banana, apple, orange ~~|\n"
        "price[banana]=1.2~~|\n"
        "price[apple]=2.3~~|\n"
        "price[orange]=3.2\n"
        "~ euros/kg [0,100]\n"
        "~ Price of fruit.\n"
        "|\n"));
    const ModelElement *price = document.findByName("price");
    QVERIFY(price);
    QCOMPARE(price->dimensions().size(), 1);
    QCOMPARE(price->elementEquations().size(), std::size_t(3));
    QCOMPARE(price->equation(), QString());
    QCOMPARE(price->unit(), QString("euros/kg"));
    QCOMPARE(price->comment(), QString("Price of fruit."));
    QCOMPARE(price->elementEquations()[0].equation(), QString("1.2"));
    QCOMPARE(price->elementEquations()[1].equation(), QString("2.3"));
    QCOMPARE(price->elementEquations()[2].equation(), QString("3.2"));
}

void TestMdlFile::literalArrays()
{
    Document document = import(QStringLiteral(
        "dim: (entry1-entry3) ~~|\n"
        "column: first, second ~~|\n"
        "values[dim,column]=1,2;3,4;5,6;~~|\n"
        "partial[dim,second]=10;20;30;~~|\n"));
    const ModelElement *values = document.findByName("values");
    QVERIFY(values);
    QCOMPARE(values->dimensions().size(), 2);
    QCOMPARE(values->elementEquations().size(), std::size_t(6));
    QCOMPARE(values->equation(), QString());
    QCOMPARE(values->elementEquations()[0].equation(), QString("1"));
    QCOMPARE(values->elementEquations()[5].equation(), QString("6"));
    const ModelElement *partial = document.findByName("partial");
    QVERIFY(partial);
    QCOMPARE(partial->dimensions().size(), 2);
    QCOMPARE(partial->elementEquations().size(), std::size_t(3));
    QCOMPARE(partial->equation(), QString());
    QCOMPARE(partial->elementEquations()[0].equation(), QString("10"));
    QCOMPARE(partial->elementEquations()[2].equation(), QString("30"));
}

void TestMdlFile::arrayCorpusModels()
{
    Document oneDimensional = importFile(QStringLiteral(QDS_ARRAY_1D_MDL_PATH));
    const ModelElement *rate = oneDimensional.findByName("Rate A");
    QVERIFY(rate);
    QCOMPARE(rate->elementEquations().size(), std::size_t(3));
    QCOMPARE(rate->equation(), QString());
    Document twoDimensional = importFile(QStringLiteral(QDS_ARRAY_2D_MDL_PATH));
    const ModelElement *values = twoDimensional.findByName("Initial Values");
    QVERIFY(values);
    QCOMPARE(values->dimensions().size(), 2);
    QCOMPARE(values->elementEquations().size(), std::size_t(6));
    const Stock *stock = dynamic_cast<const Stock *>(twoDimensional.findByName("Stock A"));
    QVERIFY(stock);
    QVERIFY(stock->initialEquation().contains("Initial Values"));
}

void TestMdlFile::numericRanges()
{
    Document document = import(QStringLiteral("lot: (LOT1-LOT3),LOT12,(LOT14-LOT16)~~|\nvalue[lot]=1~~|"));
    QVERIFY(document.findDimension("lot"));
    QCOMPARE(document.findDimension("lot")->elements.size(), 7);
    QCOMPARE(document.findDimension("lot")->elements[0].displayName, QString("LOT1"));
    QCOMPARE(document.findDimension("lot")->elements[6].displayName, QString("LOT16"));
}

void TestMdlFile::macroModel()
{
    Document document = importFile(QStringLiteral(QDS_MACRO_MDL_PATH));
    QCOMPARE(document.macros().size(), std::size_t(1));
    const MacroDefinition &macro = *document.macros().begin();
    QCOMPARE(macro.displayName(), QString("EXPRESSION MACRO"));
    QCOMPARE(macro.equations().front().formula().source(), QString("input * parameter"));
    const ModelElement *output = document.findByName("macro output");
    QVERIFY(output);
    QCOMPARE(output->equation(), QString("EXPRESSION MACRO(macro input,macro parameter)"));
    QVERIFY(output->formula().root());
    QVERIFY(output->formula().issues().isEmpty());
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    QCOMPARE(run.series(output->nameKey()).front(), 5.5);

    Document multi = import(QStringLiteral(":MACRO: M(x)\nM=x+internal value~~|\ninternal value=3~~|\n:END OF MACRO:\ny=M(2)~~|"));
    const MacroDefinition &withLocal = *multi.macros().begin();
    QCOMPARE(withLocal.equations().size(), std::size_t(2));
    QCOMPARE(withLocal.equations()[0].formula().source(), QString("x+internal value"));
    const ModelElement *evaluated = multi.findByName("y");
    QVERIFY(evaluated);
    const SimulationCompileResult localCompiled = compileSimulation(multi);
    QVERIFY(localCompiled.plan);
    const SimulationRun localRun = SimulationRunner(*localCompiled.plan, *localCompiled.dataSnapshot, *localCompiled.dataOptions, *localCompiled.lookupValues).run();
    QCOMPARE(localRun.status(), SimulationRunStatus::Completed);
    QCOMPARE(localRun.series(evaluated->nameKey()).front(), 5.0);
}

void TestMdlFile::specialCharacterModel()
{
    Document invalid;
    QString error;
    QVector<ModelIssue> warnings;
    QVERIFY(MdlFile::importFile(QStringLiteral(QDS_SPECIAL_MDL_PATH), invalid, &error, &warnings) == false);
    QVERIFY(!error.isEmpty());

    const QString special = QStringLiteral("Flow*with a few^arithmetic + characters");
    Document document = import(QStringLiteral("%1=2~~|\nresult=%1~~|").arg(special));
    const ModelElement *flow = document.findByName(special);
    QVERIFY(flow);
    QCOMPARE(document.findByName("result")->formula().parsedSource(), normalizeIdentifier(special));
    for (const ModelElement &element : document.model().elements()) {
        QVERIFY2(element.formula().issues().isEmpty(), qPrintable(element.displayName()));
        for (const ArrayElementFormula &entry : element.elementEquations())
            QVERIFY(entry.formula().issues().isEmpty());
    }
}

void TestMdlFile::complexNetRate()
{
    Document document = import(QStringLiteral("input=2~~|\nStock=INTEG(3*input,10)~~|"));
    const Flow *net = flow(document, "Stock net flow");
    QVERIFY(net);
    QCOMPARE(net->equation(), QString("3*input"));
    const ModelElement *stock = document.findByName("Stock");
    QCOMPARE(document.find(net->endpoints().to)->id(), stock->id());
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    QCOMPARE(run.series("stock").front(), 10.0);
}

void TestMdlFile::layerMapping()
{
    Document document;
    QString error;
    QVector<ModelIssue> warnings;
    QVERIFY2(MdlFile::importText(QStringLiteral(
        "a=1~~|\n"
        "b=a~~|\n"
        "c=a~~|\n"
        "\\\\\\---/// Sketch\nV300\n*View 1\n"
        "10,1,a,100,100,20,8,8,3,0,0,0,0,0,0\n"
        "10,2,b,300,100,20,8,8,3,5,0,0,0,0,0\n"
        "10,3,c,500,100,20,8,8,3,0,0,0,0,0,0\n"
        "1,4,1,2,1,0,0,22,0,0,0,-1--1--1,,0|\n"
        "1,5,1,3,1,1,0,22,0,0,0,-1--1--1,,0|\n"
        "1,6,3,2,1,33,0,22,0,0,0,-1--1--1,,0|\n"
        "1,7,2,3,1,63,0,22,0,0,0,-1--1--1,,0|\n"
        "///---\\\\\\\n"), document, &error, &warnings), qPrintable(error));
    const ModelElement *a = document.findByName("a");
    const ModelElement *b = document.findByName("b");
    const ModelElement *c = document.findByName("c");
    QVERIFY(a && b && c);
    const auto layerName = [&document](EntityId id) {
        const LayerData *layer = document.view(kDefaultViewId).findLayer(document.view(kDefaultViewId).layerId(id));
        return layer ? layer->name : QString();
    };
    QCOMPARE(document.view(kDefaultViewId).layerId(a->id()), kDefaultLayerId);
    QCOMPARE(layerName(b->id()), QStringLiteral("Level 5"));
    QCOMPARE(document.view(kDefaultViewId).layerId(c->id()), kDefaultLayerId);
    const LayerData *level5 = document.view(kDefaultViewId).findLayer(document.view(kDefaultViewId).layerId(b->id()));
    QVERIFY(level5 && !level5->visible && level5->selectable);

    const Connector *visible = connector(document, a->id(), b->id());
    const Connector *hidden = connector(document, a->id(), c->id());
    const Connector *exact = connector(document, c->id(), b->id());
    const Connector *clamped = connector(document, b->id(), c->id());
    QVERIFY(visible && hidden && exact && clamped);
    QCOMPARE(document.view(kDefaultViewId).layerId(visible->id()), kDefaultLayerId);
    QCOMPARE(layerName(hidden->id()), QStringLiteral("Level 1"));
    QCOMPARE(layerName(exact->id()), QStringLiteral("Level 1"));
    QCOMPARE(layerName(clamped->id()), QStringLiteral("Level 16"));
}

void TestMdlFile::openCloudLifecycle()
{
    Document document;
    QString error;
    QVector<ModelIssue> warnings;
    QVERIFY2(MdlFile::importFile(QStringLiteral(QDS_WFINV_MDL_PATH), document, &error, &warnings), qPrintable(error));
    QCOMPARE(cloudCount(document), 3);
    QCOMPARE(unconnectedCloudCount(document), 0);
    const ModelElement *inventory = document.findByName("Inventory");
    const ModelElement *workforce = document.findByName("Workforce");
    const Flow *production = flow(document, "production");
    const Flow *sales = flow(document, "sales");
    const Flow *hiring = flow(document, "net hire rate");
    QVERIFY(inventory && workforce && production && sales && hiring);
    QCOMPARE(document.find(production->endpoints().from)->kind(), ElementKind::Cloud);
    QCOMPARE(document.find(production->endpoints().to)->id(), inventory->id());
    QCOMPARE(document.find(sales->endpoints().from)->id(), inventory->id());
    QCOMPARE(document.find(sales->endpoints().to)->kind(), ElementKind::Cloud);
    QCOMPARE(document.find(hiring->endpoints().from)->kind(), ElementKind::Cloud);
    QCOMPARE(document.find(hiring->endpoints().to)->id(), workforce->id());

    const auto expectStraightWithoutPoints = [&document](const QString &from, const QString &to) {
        const Connector *arrow = connector(document, document.findByName(from)->id(), document.findByName(to)->id());
        QVERIFY(arrow);
        const Route route = document.view(kDefaultViewId).route(arrow->id());
        QCOMPARE(route.mode, RouteMode::Straight);
        QVERIFY(route.controlPoints.empty());
    };
    expectStraightWithoutPoints("productivity", "production");
    expectStraightWithoutPoints("time to correct inventory", "inventory correction");
    expectStraightWithoutPoints("inventory coverage", "target inventory");

    int straightArrows = 0;
    int bezierArrows = 0;
    for (const ViewElement *element : document.view(kDefaultViewId).elements()) {
        if (element->kind() != ElementKind::Connector)
            continue;
        const Route route = document.view(kDefaultViewId).route(element->id());
        straightArrows += route.mode == RouteMode::Straight ? 1 : 0;
        bezierArrows += route.mode == RouteMode::Bezier ? 1 : 0;
    }
    QCOMPARE(straightArrows, 3);
    QCOMPARE(bezierArrows, 12);

    const Connector *initialLink = connector(document, document.findByName("target workforce")->id(), workforce->id());
    QVERIFY(initialLink);
    const LayerData *initialLayer = document.view(kDefaultViewId).findLayer(document.view(kDefaultViewId).layerId(initialLink->id()));
    QVERIFY(initialLayer);
    QCOMPARE(initialLayer->name, QStringLiteral("Level 1"));
    QVERIFY(!initialLayer->visible && initialLayer->selectable);
    QCOMPARE(document.view(kDefaultViewId).layerId(workforce->id()), kDefaultLayerId);
    QCOMPARE(warnings.size(), 1);
}

void TestMdlFile::invalidInput_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("empty") << QString();
    QTest::newRow("duplicate scalar") << QStringLiteral("x=1~~|\nx=2~~|");
    QTest::newRow("duplicate array element") << QStringLiteral("d:a,b~~|\nx[a]=1~~|\nx[a]=2~~|");
    QTest::newRow("exception") << QStringLiteral("d:a,b~~|\nx[d]:EXCEPT:[a]=1~~|\nx[a]=2~~|");
    QTest::newRow("mapping") << QStringLiteral("d:a,b->other~~|\nx=1~~|");
    QTest::newRow("bad integ") << QStringLiteral("x=INTEG(1)~~|");
    QTest::newRow("bad control") << QStringLiteral("x=1~~|\nFINAL TIME=unknown~~|");
    QTest::newRow("unterminated quote") << QStringLiteral("x=\"unterminated~~|");
    QTest::newRow("unknown subscript") << QStringLiteral("x[missing]=1~~|");
    QTest::newRow("mixed apply and element") << QStringLiteral("d:a,b~~|\nx[d]=1~~|\nx[a]=2~~|");
    QTest::newRow("normalized duplicate") << QStringLiteral("A B=1~~|\na_b=2~~|");
    QTest::newRow("unsupported directive") << QStringLiteral(":THE CONDITION: x>0~~|\nx=1~~|");
    QTest::newRow("subrange") << QStringLiteral("part:a,b~~|\nfull:part~~|\nx=1~~|");
    QTest::newRow("embedded game") << QStringLiteral("x=GAME(1) * 2~~|");
    QTest::newRow("nested game") << QStringLiteral("x=GAME(GAME(1))~~|");
    QTest::newRow("array game") << QStringLiteral("d:a,b~~|\nx[d]=GAME(1)~~|");
    QTest::newRow("data game") << QStringLiteral("x:=GAME(1)~~|");
    QTest::newRow("string variable") << QStringLiteral("greeting :IS: \"hello\"~~|\nx=1~~|");
    QTest::newRow("arrow point count") << QStringLiteral(
        "x=1~~|\ny=2~~|\n\\\\\\---/// Sketch\nV300\n*View 1\n"
        "10,1,x,100,100,20,8,8,3,0,0,0,0,0,0\n"
        "10,2,y,200,200,20,8,8,3,0,0,0,0,0,0\n"
        "1,3,1,2,0,0,0,0,0,0,0,-1--1--1,,2|(10,10)|\n");
    QTest::newRow("multi-point arrow") << QStringLiteral(
        "x=1~~|\ny=2~~|\n\\\\\\---/// Sketch\nV300\n*View 1\n"
        "10,1,x,100,100,20,8,8,3,0,0,0,0,0,0\n"
        "10,2,y,200,200,20,8,8,3,0,0,0,0,0,0\n"
        "1,3,1,2,1,0,0,0,0,0,0,-1--1--1,,2|(10,10)|(20,20)|\n");
}

void TestMdlFile::invalidInput()
{
    QFETCH(QString, text);
    Document document;
    const EntityId existing = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QVERIFY(document.rename(existing, "Existing"));
    QString error;
    QVector<ModelIssue> warnings;
    QVERIFY2(!MdlFile::importText(text, document, &error, &warnings), qPrintable(text));
    QVERIFY(!error.isEmpty());
    QVERIFY(document.findByName("Existing"));
}

void TestMdlFile::lookupDefinitionsAndWithLookup()
{
    const Document document = import(QStringLiteral(
        "table(\n"
        "[(0,0)-(2,2)],(0,0),(1,1),(2,2))\n"
        "~ dmnl ~ |\n"
        "input=1.5~~|\n"
        "direct output=table(input)~~|\n"
        "forward output=LOOKUP FORWARD(table,input)~~|\n"
        "inline output=WITH LOOKUP(input, ((0,0),(1,1),(2,2)))~~|\n"
        "FINAL TIME=0~~|\nINITIAL TIME=0~~|\nTIME STEP=1~~|\nSAVEPER=1~~|\n"));
    QVERIFY(document.findByName("table"));
    QVERIFY(!document.simulationSettings().savePerTimeStep());
    QCOMPARE(document.findByName("table")->kind(), ElementKind::Lookup);
    const ModelElement *inlineLookup = document.findByName("#inline lookup inline output");
    QVERIFY(inlineLookup && inlineLookup->kind() == ElementKind::Lookup);
    const SimulationCompileResult imported = compileSimulation(document);
    QVERIFY(imported.plan && imported.dataSnapshot);
    const SimulationRun run = SimulationRunner(*imported.plan, *imported.dataSnapshot, *imported.dataOptions, *imported.lookupValues).run();
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    QCOMPARE(run.series("direct_output"), QVector<double> {1.5});
    QCOMPARE(run.series("forward_output"), QVector<double> {2.0});
    QCOMPARE(run.series("inline_output"), QVector<double> {1.5});
}

void TestMdlFile::dataEquations()
{
    const Document document = import(QStringLiteral(
        "{UTF-8}\n"
        "raw data :RAW: :=\n\t~ widgets\n\t~ |\n"
        "held data :HOLD BACKWARD: :=\n\t~ widgets\n\t~ |\n"
        "forward data :LOOK FORWARD: :=\n\t~ widgets\n\t~ |\n"
        "interpolated data :INTERPOLATE: :=\n\t~ widgets\n\t~ |\n"
        "derived data := 1 + 2\n\t~ widgets\n\t~ |\n"));
    const struct {
        const char *name;
        DataInterpolationMode mode;
    } expected[] = {
        {"raw_data", DataInterpolationMode::Raw},
        {"held_data", DataInterpolationMode::HoldBackward},
        {"forward_data", DataInterpolationMode::LookForward},
        {"interpolated_data", DataInterpolationMode::Interpolate},
        {"derived_data", DataInterpolationMode::Interpolate},
    };
    for (const auto &entry : expected) {
        const auto *data = dynamic_cast<const DataVariable *>(document.findByName(entry.name));
        QVERIFY2(data, entry.name);
        QCOMPARE(data->interpolationMode(), entry.mode);
    }
}

void TestMdlFile::getDataFunctionModels()
{
    Document document = importFile(QStringLiteral(QDS_GET_DATA_QUERIES_MDL_PATH));
    const ModelElement *samples = document.findByName("samples");
    QVERIFY(samples && samples->kind() == ElementKind::Data);
    QCOMPARE(document.findByName("at value")->equation(), QStringLiteral("GET DATA AT TIME(samples, 0)"));
    QCOMPARE(document.findByName("between value")->equation(),
        QStringLiteral("GET DATA BETWEEN TIMES(samples, 0, 0)"));
    QCOMPARE(document.findByName("average value")->equation(),
        QStringLiteral("INITIAL(GET DATA MEAN(samples, 0, 1))"));
    const SimulationCompileResult compiled = compileSimulation(document);
    if (!compiled.plan) {
        for (const ModelIssue &issue : compiled.issues)
            qWarning() << issue.code << issue.message;
    }
    QVERIFY(compiled.plan);
    const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    QCOMPARE(run.series("total_value").first(), 0.0);
    for (const QString &name : {"at value", "between value", "first value", "last value", "minimum value",
             "maximum value", "average value", "median value", "standard deviation"}) {
        const QVector<double> values = run.series(normalizeIdentifier(name));
        QVERIFY2(!values.isEmpty(), qPrintable(name));
        QVERIFY2(isMissingValue(values.first()), qPrintable(name + QStringLiteral(": %1").arg(values.first())));
    }
}

void TestMdlFile::extendedRandomFunctions()
{
    Document document = import(QStringLiteral(
        "zero=RANDOM 0 1()~~|\n"
        "uniform=RANDOM UNIFORM(0,10,0)~~|\n"
        "exponential=RANDOM EXPONENTIAL(0,100,0,1,0)~~|\n"
        "gamma=RANDOM GAMMA(0,100,2,0,1,0)~~|\n"
        "weibull=RANDOM WEIBULL(0,100,2,0,1,0)~~|\n"
        "binomial=RANDOM BINOMIAL(0,100,0.3,10,0,1,0)~~|\n"
        "negative=RANDOM NEGATIVE BINOMIAL(0,100,0.3,4,0)~~|\n"
        "normal_extended=RANDOM NORMAL(0,100,2,1,0)~~|\n"
        "poisson_extended=RANDOM POISSON(0,100,3,0,1,0)~~|\n"
        "beta=RANDOM BETA(0,100,2,3,10,2,0)~~|\n"
        "triangular=RANDOM TRIANGULAR(0,10,0,2,10,0)~~|\n"
        "pdf((0,0),(1,1),(2,0))~~|\n"
        "freq_table((0,1),(1,0),(2,1))~~|\n"
        "ecdf_table((0,0.5),(1,1))~~|\n"
        "pdf_table((0,1),(1,1))~~|\n"
        "lookup_sample=RANDOM LOOKUP(pdf,0,2,0,1,0)~~|\n"
        "frequency_sample=RANDOM FREQUENCY(freq_table,0,2,0,1,0)~~|\n"
        "ecdf_sample=RANDOM ECDF(ecdf_table,0,2,0,1,0)~~|\n"
        "piecewise_sample=RANDOM PIECEWISE PDF(pdf_table,0,2,0,1,0)~~|\n"));
    QCOMPARE(document.findByName("zero")->equation(), QStringLiteral("RANDOM 0 1()"));
    QCOMPARE(document.findByName("uniform")->equation(), QStringLiteral("RANDOM UNIFORM(0,10,0)"));
    QCOMPARE(document.findByName("exponential")->equation(), QStringLiteral("RANDOM EXPONENTIAL(0,100,0,1,0)"));
    QCOMPARE(document.findByName("gamma")->equation(), QStringLiteral("RANDOM GAMMA(0,100,2,0,1,0)"));
    QCOMPARE(document.findByName("weibull")->equation(), QStringLiteral("RANDOM WEIBULL(0,100,2,0,1,0)"));
    QCOMPARE(document.findByName("binomial")->equation(), QStringLiteral("RANDOM BINOMIAL(0,100,0.3,10,0,1,0)"));
    QCOMPARE(document.findByName("negative")->equation(), QStringLiteral("RANDOM NEGATIVE BINOMIAL(0,100,0.3,4,0)"));
    QCOMPARE(document.findByName("normal_extended")->equation(), QStringLiteral("RANDOM NORMAL(0,100,2,1,0)"));
    QCOMPARE(document.findByName("poisson_extended")->equation(), QStringLiteral("RANDOM POISSON(0,100,3,0,1,0)"));
    QCOMPARE(document.findByName("beta")->equation(), QStringLiteral("RANDOM BETA(0,100,2,3,10,2,0)"));
    QCOMPARE(document.findByName("triangular")->equation(), QStringLiteral("RANDOM TRIANGULAR(0,10,0,2,10,0)"));
    QCOMPARE(document.findByName("lookup_sample")->equation(), QStringLiteral("RANDOM LOOKUP(pdf,0,2,0,1,0)"));
    QCOMPARE(document.findByName("frequency_sample")->equation(), QStringLiteral("RANDOM FREQUENCY(freq_table,0,2,0,1,0)"));
    QCOMPARE(document.findByName("ecdf_sample")->equation(), QStringLiteral("RANDOM ECDF(ecdf_table,0,2,0,1,0)"));
    QCOMPARE(document.findByName("piecewise_sample")->equation(), QStringLiteral("RANDOM PIECEWISE PDF(pdf_table,0,2,0,1,0)"));
    QCOMPARE(document.findByName("beta")->formula().parsedSource(), QStringLiteral("random_beta(0,100,2,3,10,2,0)"));
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SimulationRun run = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    for (const QString &name : {QStringLiteral("zero"), QStringLiteral("uniform"), QStringLiteral("exponential"),
             QStringLiteral("gamma"), QStringLiteral("weibull"), QStringLiteral("binomial"), QStringLiteral("negative"),
             QStringLiteral("normal_extended"), QStringLiteral("poisson_extended"), QStringLiteral("beta"),
             QStringLiteral("triangular"), QStringLiteral("lookup_sample")})
        QVERIFY(!run.series(name).isEmpty());
}

void TestMdlFile::pulseSourceDisambiguation()
{
    Document document = import(QStringLiteral("pulse_output=PULSE(1,2)~~|\n"));
    const ModelElement *pulse = document.findByName("pulse_output");
    QVERIFY(pulse);
    QCOMPARE(pulse->equation(), QStringLiteral("VENSIM PULSE(1,2)"));
    QCOMPARE(pulse->formula().parsedSource(), QStringLiteral("vensim_pulse(1,2)"));
    QVERIFY(pulse->formula().issues().isEmpty());

    QString error;
    qds::io::Workspace workspace;
    const QByteArray xml = qds::io::DocumentFile::toXml(document, workspace, &error);
    QVERIFY2(!xml.isEmpty(), qPrintable(error));
    QVERIFY(xml.contains("VENSIM PULSE(1,2)"));
    QVERIFY(!xml.contains("vensim_pulse"));
    Document loaded;
    QVERIFY2(qds::io::DocumentFile::fromXml(xml, loaded, workspace, &error), qPrintable(error));
    pulse = loaded.findByName("pulse_output");
    QVERIFY(pulse);
    QCOMPARE(pulse->equation(), QStringLiteral("VENSIM PULSE(1,2)"));
    QCOMPARE(pulse->formula().parsedSource(), QStringLiteral("vensim_pulse(1,2)"));
}

void TestMdlFile::noiseSeedSetting()
{
    Document document = import(QStringLiteral("x=1~~|\nNOISE SEED=123456~~|\n"));
    QVERIFY(document.findByName("noise_seed") != nullptr);
    QVERIFY(document.noiseSeed());
    QVERIFY(!document.simulationSettings().savePerTimeStep());
    QCOMPARE(*document.noiseSeed(), quint32(123456));

    QString error;
    qds::io::Workspace workspace;
    const QByteArray xml = qds::io::DocumentFile::toXml(document, workspace, &error);
    QVERIFY(xml.contains("name=\"NOISE SEED\""));
    QVERIFY(!xml.contains("noise-seed"));
    Document loaded;
    QVERIFY2(qds::io::DocumentFile::fromXml(xml, loaded, workspace, &error), qPrintable(error));
    QVERIFY(loaded.noiseSeed());
    QCOMPARE(*loaded.noiseSeed(), quint32(123456));

    for (const QString &source : {QStringLiteral("x=1~~|\nNOISE SEED=-1~~|"),
             QStringLiteral("x=1~~|\nNOISE SEED=1.5~~|")}) {
        Document invalid = import(source);
        const SimulationCompileResult compiled = compileSimulation(invalid);
        QVERIFY(std::any_of(compiled.issues.begin(), compiled.issues.end(), [](const ModelIssue &issue) {
            return issue.code == QStringLiteral("invalid-noise-seed");
        }));
    }
    Document rng = import(QStringLiteral("x=1~~|\nNOISE RNG=1~~|"));
    const SimulationCompileResult compiled = compileSimulation(rng);
    QVERIFY(std::any_of(compiled.issues.begin(), compiled.issues.end(), [](const ModelIssue &issue) {
        return issue.code == QStringLiteral("unsupported-noise-rng");
    }));
}

void TestMdlFile::parameterRanges()
{
    const QString text = QStringLiteral(
        "Range = 30\n"
        "  ~ Widgets/Month [30,300,1]\n"
        "  ~ Adjustable range\n"
        "  |\n"
        "Other = 5\n"
        "  ~ Widgets [0,?]\n"
        "  ~ Unsupported range\n"
        "  |\n"
        "Stock = INTEG(FlowA, 0)\n"
        "  ~ Widgets\n"
        "  ~ Numeric flow regression\n"
        "  |\n"
        "FlowA = 5\n"
        "  ~ Widgets/Month\n"
        "  ~ Must not retain a variable range\n"
        "  |\n");
    Document document;
    QString error;
    QVector<ModelIssue> warnings;
    QVERIFY2(MdlFile::importText(text, document, &error, &warnings), qPrintable(error));
    const auto *range = static_cast<const ModelElement *>(document.findByName("Range"));
    QVERIFY(range && range->parameterRange());
    QVERIFY(range->isModelParameter());
    QCOMPARE(*range->parameterRange(), (SimulationRange {30.0, 300.0, 1.0}));
    const auto *other = static_cast<const ModelElement *>(document.findByName("Other"));
    QVERIFY(other && other->parameterRange());
    QCOMPARE(*other->parameterRange(), (SimulationRange {0.0, 10.0, 0.05}));
    const auto *flow = static_cast<const ModelElement *>(document.findByName("FlowA"));
    QVERIFY(flow && flow->kind() == ElementKind::Flow);
    QVERIFY(!flow->isModelParameter());
    QVERIFY(document.scalarLiteralTargetKind(flow->id()) == ScalarLiteralTargetKind::ConstantFlow);
    QVERIFY(!flow->parameterRange());
    const auto *stock = static_cast<const ModelElement *>(document.findByName("Stock"));
    QVERIFY(stock && !stock->isModelParameter());
    QVERIFY(document.scalarLiteralTargetKind(stock->id()) == ScalarLiteralTargetKind::StockInitialValue);
    QVERIFY(std::any_of(warnings.begin(), warnings.end(), [](const ModelIssue &warning) {
        return warning.code == QStringLiteral("mdl-range-not-preserved");
    }));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("range.qds"));
    qds::io::Workspace workspace;
    QVERIFY2(qds::io::DocumentFile::save(path, document, workspace, &error), qPrintable(error));
    Document loaded;
    bool native = false;
    QVERIFY2(qds::io::DocumentFile::open(path, loaded, workspace, &error, &native), qPrintable(error));
    const auto *loadedRange = static_cast<const ModelElement *>(loaded.findByName("Range"));
    QVERIFY(loadedRange && loadedRange->parameterRange());
    QVERIFY(loadedRange->isModelParameter());
    QCOMPARE(*loadedRange->parameterRange(), *range->parameterRange());
    const auto *loadedOther = static_cast<const ModelElement *>(loaded.findByName("Other"));
    QVERIFY(loadedOther && loadedOther->parameterRange());
    QCOMPARE(*loadedOther->parameterRange(), *other->parameterRange());
}

void TestMdlFile::gameFunction()
{
    Document document = importFile(QStringLiteral(QDS_GAME_MDL_PATH));
    const ModelElement *gamed = document.findByName("Gamed Variable");
    const ModelElement *equation = document.findByName("Gamed Equation");
    QVERIFY(gamed && equation);
    QCOMPARE(gamed->equation(), QStringLiteral("12"));

    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SimulationRun direct = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(direct.status(), SimulationRunStatus::Completed);
    QCOMPARE(direct.series("gamed_variable").back(), 12.0);
    QCOMPARE(direct.series("stock").back(), 1200.0);
    QCOMPARE(direct.series("gamed_equation").back(), 1203.0);

    SimulationLiteralValues literals;
    for (const RunVariableInfo &variable : compiled.plan->outputVariables()) {
        if (variable.inputKind())
            literals.insert(variable.nameKey(), *direct.literalValue(variable.nameKey()));
    }
    InteractiveSimulationSession session(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues, literals, 1234);
    session.initialize();
    QVERIFY(!session.setCurrentValue(QStringLiteral("gamed_variable"), 20.0));
    session.advance(1);
    QCOMPARE(session.currentValue(QStringLiteral("stock")), std::optional<double>(20.0));

    QString error;
    const QByteArray xml = qds::io::DocumentFile::toXml(document, {}, &error);
    QVERIFY(!xml.isEmpty());
    QVERIFY(!xml.contains(" interactive=\""));
    Document restored;
    qds::io::Workspace workspace;
    QVERIFY(qds::io::DocumentFile::fromXml(xml, restored, workspace, &error));

    Document stockDocument = import(QStringLiteral(
        "rate=GAME(2)~~|\nlevel=GAME(INTEG(rate,1))~~|\n"
        "FINAL TIME=1~~|\nINITIAL TIME=0~~|\nTIME STEP=1~~|\nSAVEPER=1~~|"));
    QVERIFY(stockDocument.findByName("rate")->kind() == ElementKind::Flow);
    QVERIFY(stockDocument.findByName("level")->kind() == ElementKind::Stock);
    const SimulationCompileResult stockCompiled = compileSimulation(stockDocument);
    QVERIFY(stockCompiled.plan);
    QCOMPARE(SimulationRunner(*stockCompiled.plan, *stockCompiled.dataSnapshot, *stockCompiled.dataOptions, *stockCompiled.lookupValues).run().series("level").back(), 3.0);
}

void TestMdlFile::documentFileRoundTrip()
{
    Document document;
    qds::io::Workspace workspace;
    QString error;
    bool native = true;
    QVERIFY2(qds::io::DocumentFile::open(QStringLiteral(QDS_TEACUP_MDL_PATH), document, workspace, &error, &native),
        qPrintable(error));
    QVERIFY(!native);
    const ModelElement *heatLoss = document.findByName("Heat Loss to Room");
    QVERIFY(heatLoss);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("teacup.qds"));
    QVERIFY2(qds::io::DocumentFile::save(path, document, workspace, &error), qPrintable(error));
    Document loaded;
    QVERIFY2(qds::io::DocumentFile::open(path, loaded, workspace, &error, &native), qPrintable(error));
    QVERIFY(native);
    QVERIFY(loaded.findByName("Heat Loss to Room"));
    QCOMPARE(loaded.findByName("Heat Loss to Room")->equation(), heatLoss->equation());
    QCOMPARE(loaded.simulationSettings(), document.simulationSettings());
}

void TestMdlFile::loopAnalysis()
{
    Document document = importFile(QStringLiteral(QDS_WFINV_MDL_PATH));
    const ModelElement *workforce = document.findByName("Workforce");
    const ModelElement *hireRate = document.findByName("net hire rate");
    QVERIFY(workforce && hireRate);
    const LoopAnalysisResult result = analyzeLoops(document, workforce->id(), 50, LoopAnalysisSource::Equations, kDefaultViewId);
    QVERIFY(!result.loops.isEmpty());
    bool found = false;
    for (const ModelLoop &loop : result.loops) {
        if (!loop.path.contains(workforce->id()) || !loop.path.contains(hireRate->id()))
            continue;
        found = loop.polarity == LoopPolarity::Negative;
        for (const LoopLink &link : loop.links) {
            if (link.source == workforce->id() && link.target == hireRate->id())
                found = found && link.polarity == LoopPolarity::Negative;
            if (link.source == hireRate->id() && link.target == workforce->id())
                found = found && link.polarity == LoopPolarity::Positive;
        }
    }
    QVERIFY(found);
}

void TestMdlFile::unitAnalysis()
{
    Document document = importFile(QStringLiteral(QDS_WFINV_MDL_PATH));
    const QVector<ModelIssue> issues = validateUnits(document);
    QVERIFY(issues.isEmpty());
}

} // namespace

QObject *createTestMdlFile()
{
    return new TestMdlFile;
}
#include "TestMdlFile.moc"
