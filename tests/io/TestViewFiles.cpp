#include <io/DocumentFile.h>
#include <io/XmileFile.h>

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace qds::core;

namespace {

const DocumentElement *projectedKind(const ViewDefinition &view, ElementKind kind)
{
    for (const DocumentElement *element : view.projectedElements()) {
        if (element->kind() == kind)
            return element;
    }
    return nullptr;
}

}

class TestViewFiles : public QObject
{
    Q_OBJECT

private slots:
    void multipleViewRoundTrip();
    void sliderGroupReferencesFollowNoiseSeedRemapping();
    void monteCarloSettingsRoundTrip();
    void interactiveSimulationSettingsRoundTrip();
    void invalidNativeViews();
    void displayConnectorUpgradeAndImport();
    void invalidNativeCharts();
};

void TestViewFiles::multipleViewRoundTrip()
{
    Document document;
    QVERIFY(document.renameView(kDefaultViewId, QStringLiteral("Main")));
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock, {10.0, 20.0});
    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable, {300.0, 20.0});
    const EntityId cloud = document.createCloud(kDefaultViewId, {300.0, 200.0});
    const EntityId flow = document.createFlow(kDefaultViewId, stock, cloud);
    const EntityId connector = document.createConnector(kDefaultViewId, auxiliary, flow, ConnectorPolarity::Positive);
    const EntityId comment = document.createComment(kDefaultViewId, QStringLiteral("Private note"), {100.0, 300.0});
    document.createLoopIdentifier(kDefaultViewId, LoopKind::Balancing, LoopDirection::Clockwise,
        QStringLiteral("Loop name"), {150.0, 350.0});
    ChartDefinition::Data chartData;
    chartData.type = ChartDefinition::Type::CausesStrip;
    chartData.seriesStyle = ChartDefinition::SeriesStyle::Points;
    chartData.variableNameKey = QStringLiteral("stock1");
    chartData.title = QStringLiteral("Stock history");
    chartData.width = 520.0;
    chartData.height = 380.0;
    chartData.timeRange = ChartDefinition::AxisRange {0.0, 10.0};
    chartData.valueRange = ChartDefinition::AxisRange {0.0, 100.0};
    document.createChart(kDefaultViewId, chartData, {400.0, 300.0});
    QVERIFY(document.setEquation(auxiliary, "2"));
    QVERIFY(document.setModelParameter(auxiliary, true));
    SliderGroupDefinition::Data sliderData;
    sliderData.parameterIds = {auxiliary};
    sliderData.width = 420.0;
    sliderData.height = 200.0;
    document.createSliderGroup(kDefaultViewId, sliderData, {450.0, 300.0});
    document.createSliderGroup(kDefaultViewId, sliderData, {900.0, 300.0});
    QVERIFY(document.setFontStyle(kDefaultViewId, stock, {"Arial", 18}));
    Route sourceRoute = defaultConnectorRoute();
    sourceRoute.manual = true;
    sourceRoute.controlPoints[0].relative.y = -80.0;
    QVERIFY(document.setRoute(kDefaultViewId, connector, sourceRoute));
    const LayerId overlay = document.createLayer(kDefaultViewId, QStringLiteral("Overlay"));
    QVERIFY(document.setElementLayer(kDefaultViewId, stock, overlay));

    const ViewId second = document.duplicateView(kDefaultViewId);
    QVERIFY(second != 0);
    const ViewId empty = document.createView(QStringLiteral("Empty"));
    QVERIFY(empty != 0);
    QVERIFY(document.setPosition(second, stock, {500.0, 600.0}));
    QVERIFY(document.setFontStyle(second, stock, {"Times New Roman", 20}));
    Route secondRoute = sourceRoute;
    secondRoute.locked = true;
    secondRoute.controlPoints[0].relative.y = 120.0;
    QVERIFY(document.setRoute(second, connector, secondRoute));

    qds::io::Workspace workspace;
    workspace.activeViewId = second;
    workspace.customRunDirectory = true;
    workspace.runDirectory = QStringLiteral("results/custom");
    workspace.views = {
        {kDefaultViewId, true, 0.8, {100.0, 120.0}, true, 10, 20},
        {second, true, 1.4, {500.0, 600.0}, true, 30, 40}
    };
    QString error;
    const QByteArray xml = qds::io::DocumentFile::toXml(document, workspace, &error);
    QVERIFY2(!xml.isEmpty(), qPrintable(error));
    QVERIFY(xml.contains("<qds-document version=\"2\">"));
    QCOMPARE(xml.count("<view uid="), 3);
    QCOMPARE(xml.count("<sliderGroup"), 4);
    QVERIFY(xml.contains("<projection ref="));
    QVERIFY(!xml.contains("projected="));

    Document loaded;
    qds::io::Workspace loadedWorkspace;
    QVERIFY2(qds::io::DocumentFile::fromXml(xml, loaded, loadedWorkspace, &error), qPrintable(error));
    QCOMPARE(loaded.views().size(), 3);
    const ViewDefinition &main = *loaded.views()[0];
    const ViewDefinition &copy = *loaded.views()[1];
    const ViewDefinition &loadedEmpty = *loaded.views()[2];
    QCOMPARE(main.name(), QStringLiteral("Main"));
    QCOMPARE(copy.name(), QStringLiteral("Main Copy"));
    QCOMPARE(loadedEmpty.name(), QStringLiteral("Empty"));
    QVERIFY(loadedEmpty.projectedElements().isEmpty());
    QCOMPARE(loadedWorkspace.activeViewId, copy.id());
    QVERIFY(loadedWorkspace.customRunDirectory);
    QCOMPARE(loadedWorkspace.runDirectory, QStringLiteral("results/custom"));
    QCOMPARE(loadedWorkspace.views.size(), 2);
    QCOMPARE(loadedWorkspace.views[0].viewId, main.id());
    QCOMPARE(loadedWorkspace.views[1].viewId, copy.id());
    QCOMPARE(loadedWorkspace.views[1].zoom, 1.4);
    QCOMPARE(loadedWorkspace.views[1].scrollX, 30);

    const ModelElement *loadedStock = loaded.findByName(QStringLiteral("Stock1"));
    QVERIFY(loadedStock);
    QCOMPARE(main.position(loadedStock->id()), Vec2({10.0, 20.0}));
    QCOMPARE(copy.position(loadedStock->id()), Vec2({500.0, 600.0}));
    QCOMPARE(main.fontStyle(loadedStock->id()), (FontStyle {"Arial", 18}));
    QCOMPARE(copy.fontStyle(loadedStock->id()), (FontStyle {"Times New Roman", 20}));
    QCOMPARE(main.findLayer(main.layerId(loadedStock->id()))->name, QStringLiteral("Overlay"));
    QCOMPARE(copy.findLayer(copy.layerId(loadedStock->id()))->name, QStringLiteral("Overlay"));

    const DocumentElement *mainConnector = projectedKind(main, ElementKind::Connector);
    const DocumentElement *copyConnector = projectedKind(copy, ElementKind::Connector);
    QVERIFY(mainConnector && copyConnector);
    QCOMPARE(mainConnector->id(), copyConnector->id());
    QCOMPARE(main.route(mainConnector->id()), sourceRoute);
    QCOMPARE(copy.route(copyConnector->id()), secondRoute);
    QCOMPARE(static_cast<const Connector *>(mainConnector)->polarity(), ConnectorPolarity::Positive);

    const DocumentElement *mainComment = projectedKind(main, ElementKind::Comment);
    const DocumentElement *copyComment = projectedKind(copy, ElementKind::Comment);
    QVERIFY(mainComment && copyComment);
    QVERIFY(mainComment->id() != copyComment->id());
    QCOMPARE(static_cast<const Comment *>(mainComment)->content(), QStringLiteral("Private note"));
    QCOMPARE(static_cast<const Comment *>(copyComment)->content(), QStringLiteral("Private note"));
    const DocumentElement *mainLoop = projectedKind(main, ElementKind::LoopIdentifier);
    const DocumentElement *copyLoop = projectedKind(copy, ElementKind::LoopIdentifier);
    QVERIFY(mainLoop && copyLoop && mainLoop->id() != copyLoop->id());
    QCOMPARE(static_cast<const LoopIdentifier *>(copyLoop)->serial(), 1);
    const DocumentElement *mainChart = projectedKind(main, ElementKind::Chart);
    const DocumentElement *copyChart = projectedKind(copy, ElementKind::Chart);
    QVERIFY(mainChart && copyChart && mainChart->id() != copyChart->id());
    QCOMPARE(static_cast<const ChartDefinition *>(mainChart)->data(), chartData);
    QCOMPARE(static_cast<const ChartDefinition *>(copyChart)->data(), chartData);
    QCOMPARE(main.position(mainChart->id()), Vec2({400.0, 300.0}));
    const ModelElement *loadedAuxiliary = loaded.findByName(QStringLiteral("Variable1"));
    QVERIFY(loadedAuxiliary);
    SliderGroupDefinition::Data loadedSliderData = sliderData;
    loadedSliderData.parameterIds = {loadedAuxiliary->id()};
    int mainSliderCount = 0;
    int copySliderCount = 0;
    for (const DocumentElement *element : main.projectedElements()) {
        if (element->kind() == ElementKind::SliderGroup) {
            ++mainSliderCount;
            QCOMPARE(static_cast<const SliderGroupDefinition *>(element)->data(), loadedSliderData);
        }
    }
    for (const DocumentElement *element : copy.projectedElements()) {
        if (element->kind() == ElementKind::SliderGroup) {
            ++copySliderCount;
            QCOMPARE(static_cast<const SliderGroupDefinition *>(element)->data(), loadedSliderData);
        }
    }
    QCOMPARE(mainSliderCount, 2);
    QCOMPARE(copySliderCount, 2);

    QVERIFY(loaded.findByName(QStringLiteral("Flow1")));
    QVERIFY(loaded.view(main.id()).isProjected(loadedStock->id()));
    const QByteArray secondXml = qds::io::DocumentFile::toXml(loaded, loadedWorkspace, &error);
    QVERIFY2(!secondXml.isEmpty(), qPrintable(error));
    Document reloaded;
    qds::io::Workspace reloadedWorkspace;
    QVERIFY2(qds::io::DocumentFile::fromXml(secondXml, reloaded, reloadedWorkspace, &error), qPrintable(error));
    QCOMPARE(reloaded.views().size(), 3);
    QCOMPARE(reloadedWorkspace, loadedWorkspace);
}

void TestViewFiles::sliderGroupReferencesFollowNoiseSeedRemapping()
{
    Document document;
    const EntityId rate = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(rate, QStringLiteral("rate"));
    document.setEquation(rate, QStringLiteral("2"));
    QVERIFY(document.setModelParameter(rate, true));
    const EntityId lookup = document.createLookup(kDefaultViewId);
    document.rename(lookup, QStringLiteral("scale"));
    const auto definition = LookupDefinition::create({0.0, 1.0}, {2.0, 2.0}, LookupKind::Continuous);
    QVERIFY(definition && document.setLookup(lookup, *definition));
    QVERIFY(document.setModelParameter(lookup, true));
    QVERIFY(document.setNoiseSeed(12345));
    SliderGroupDefinition::Data data;
    data.parameterIds = {rate, lookup};
    QVERIFY(document.createSliderGroup(kDefaultViewId, data) != 0);

    QString error;
    const QByteArray xml = qds::io::DocumentFile::toXml(document, {}, &error);
    QVERIFY2(!xml.isEmpty(), qPrintable(error));
    Document loaded;
    qds::io::Workspace workspace;
    QVERIFY2(qds::io::DocumentFile::fromXml(xml, loaded, workspace, &error), qPrintable(error));
    const ModelElement *loadedRate = loaded.findByName(QStringLiteral("rate"));
    const ModelElement *loadedLookup = loaded.findByName(QStringLiteral("scale"));
    QVERIFY(loadedRate && loadedLookup);
    QCOMPARE(loaded.noiseSeed(), std::optional<quint32>(12345));
    const DocumentElement *panel = projectedKind(loaded.view(kDefaultViewId), ElementKind::SliderGroup);
    QVERIFY(panel);
    QCOMPARE(static_cast<const SliderGroupDefinition *>(panel)->data().parameterIds,
        (QVector<EntityId> {loadedRate->id(), loadedLookup->id()}));
}

void TestViewFiles::monteCarloSettingsRoundTrip()
{
    Document document;
    const EntityId rate = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId tail = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId pdf = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId observed = document.createVariable(kDefaultViewId, ElementKind::Variable);
    const EntityId scenario = document.createLookup(kDefaultViewId);
    document.rename(rate, "rate");
    document.rename(tail, "tail");
    document.rename(pdf, "pdf");
    document.rename(observed, "observed");
    document.rename(scenario, "scenario");
    document.setEquation(rate, "2");
    QVERIFY(document.setModelParameter(rate, true));
    document.setEquation(tail, "3");
    QVERIFY(document.setModelParameter(tail, true));
    document.setEquation(observed, "4");
    QVERIFY(document.setModelParameter(observed, true));
    const auto definition = LookupDefinition::create({0.0, 1.0, 2.0}, {0.0, 1.0, 0.0}, LookupKind::Continuous);
    QVERIFY(definition);
    QVERIFY(document.setLookup(pdf, definition));
    const auto highDefinition = LookupDefinition::create({0.0, 1.0, 2.0}, {0.0, 2.0, 0.0}, LookupKind::Continuous);
    QVERIFY(highDefinition);
    const auto scenarioAlternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("low"), QStringLiteral("Low"), *definition),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *highDefinition)}, QStringLiteral("low"));
    QVERIFY(scenarioAlternatives);
    QVERIFY(document.setLookupAlternatives(scenario, *scenarioAlternatives));
    QVERIFY(document.setModelParameter(scenario, true));
    MonteCarloSettings settings;
    settings.sampleCount = 1234;
    settings.parameters.insert(QStringLiteral("rate"),
        DistributionSpec {DistributionKind::Normal, {1.0, 0.25}, std::nullopt, 0.0, 2.0});
    DistributionSpec reference;
    reference.kind = DistributionKind::PiecewisePdf;
    reference.parameters = {1.5, -0.5};
    reference.table = DistributionLookupReference {QStringLiteral("pdf")};
    settings.parameters.insert(QStringLiteral("tail"), reference);
    DistributionSpec inlineTable;
    inlineTable.kind = DistributionKind::Ecdf;
    inlineTable.parameters = {1.0, 0.0};
    inlineTable.table = DistributionTable {{1.0, 2.0, 4.0}, {0.25, 0.75, 1.0}};
    settings.parameters.insert(QStringLiteral("observed"), inlineTable);
    settings.lookupParameters.insert(QStringLiteral("scenario"), LookupChoiceDistributionSpec {
        WeightedLookupChoices {{QStringLiteral("low"), 3.0}, {QStringLiteral("high"), 1.0}}});
    QVERIFY(document.setMonteCarloSettings(settings));
    QVERIFY(document.rename(scenario, "scenario renamed"));
    LookupChoiceDistributionSpec renamedChoices = settings.lookupParameters.take(QStringLiteral("scenario"));
    settings.lookupParameters.insert(QStringLiteral("scenario_renamed"), renamedChoices);

    QString error;
    const QByteArray xml = qds::io::DocumentFile::toXml(document, {}, &error);
    QVERIFY2(!xml.isEmpty(), qPrintable(error));
    QVERIFY(xml.contains("<monte-carlo sample-count=\"1234\">"));
    QVERIFY(xml.contains("lookup=\"pdf\""));
    QVERIFY(xml.contains("kind=\"piecewise-pdf\""));
    QVERIFY(xml.contains("kind=\"ecdf\""));
    QVERIFY(xml.contains("table-x=\"1,2,4\""));
    QVERIFY(xml.contains("table-y=\"0.25,0.75,1\""));
    QVERIFY(xml.contains("lookup-parameter name=\"scenario_renamed\" kind=\"weighted\""));
    QVERIFY(xml.contains("choice key=\"low\" weight=\"3\""));
    QVERIFY(xml.contains("choice key=\"high\" weight=\"1\""));
    QVERIFY(!xml.contains("design-seed"));
    Document loaded;
    qds::io::Workspace workspace;
    QVERIFY2(qds::io::DocumentFile::fromXml(xml, loaded, workspace, &error), qPrintable(error));
    QCOMPARE(loaded.monteCarloSettings(), settings);
    QByteArray legacy = xml;
    legacy.replace("kind=\"piecewise-pdf\"", "kind=\"lookup\"");
    Document legacyLoaded;
    QVERIFY2(qds::io::DocumentFile::fromXml(legacy, legacyLoaded, workspace, &error), qPrintable(error));
    QCOMPARE(legacyLoaded.monteCarloSettings(), settings);
    Document moved = std::move(loaded);
    QCOMPARE(moved.monteCarloSettings(), settings);
    moved.clear();
    QCOMPARE(moved.monteCarloSettings(), MonteCarloSettings {});

    QByteArray invalid = xml;
    invalid.replace("parameter name=\"rate\"", "parameter name=\"missing\"");
    Document rejected;
    QVERIFY(!qds::io::DocumentFile::fromXml(invalid, rejected, workspace, &error));
    invalid = xml;
    invalid.replace("lookup=\"pdf\"", "lookup=\"missing\"");
    QVERIFY(!qds::io::DocumentFile::fromXml(invalid, rejected, workspace, &error));

    const QByteArray defaults = qds::io::DocumentFile::toXml(Document(), {}, &error);
    QVERIFY(defaults.contains("<monte-carlo sample-count=\"10000\""));
}

void TestViewFiles::interactiveSimulationSettingsRoundTrip()
{
    Document document;
    const EntityId input = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(input, "input");
    document.setEquation(input, "1");
    QString error;
    QByteArray xml = qds::io::DocumentFile::toXml(document, {}, &error);
    QVERIFY2(!xml.isEmpty(), qPrintable(error));
    QVERIFY(xml.contains("save-per-time-step=\"false\""));
    QVERIFY(xml.contains("time-unit=\"\""));
    QVERIFY(xml.contains("<interactive-simulation checkpoint-interval=\"1024\""));
    QVERIFY(!xml.contains(" interactive=\""));
    QVERIFY(xml.contains("<monte-carlo sample-count=\"10000\""));
    QVERIFY(xml.contains("run-directory-mode=\"default\""));
    QVERIFY(xml.contains("run-directory=\"\""));

    qds::io::Workspace workspace;
    Document loaded;
    QVERIFY2(qds::io::DocumentFile::fromXml(xml, loaded, workspace, &error), qPrintable(error));
    QCOMPARE(loaded.interactiveSimulationSettings(), InteractiveSimulationSettings {});
    QCOMPARE(loaded.simulationSettings(), SimulationSettings {});
    QCOMPARE(loaded.monteCarloSettings(), MonteCarloSettings {});

    QVERIFY(document.setInteractiveSimulationSettings(InteractiveSimulationSettings(0)));
    xml = qds::io::DocumentFile::toXml(document, {}, &error);
    QVERIFY(xml.contains("<interactive-simulation checkpoint-interval=\"0\""));
    QVERIFY(qds::io::DocumentFile::fromXml(xml, loaded, workspace, &error));
    QCOMPARE(loaded.interactiveSimulationSettings().checkpointIntervalSteps(), quint64(0));

    QByteArray legacy = xml;
    const int elementStart = legacy.indexOf("<interactive-simulation");
    QVERIFY(elementStart >= 0);
    const int elementEnd = legacy.indexOf("/>", elementStart);
    QVERIFY(elementEnd >= 0);
    legacy.remove(elementStart, elementEnd + 2 - elementStart);
    QVERIFY(qds::io::DocumentFile::fromXml(legacy, loaded, workspace, &error));
    QCOMPARE(loaded.interactiveSimulationSettings(), InteractiveSimulationSettings {});

    QByteArray invalid = xml;
    invalid.replace("checkpoint-interval=\"0\"", "checkpoint-interval=\"10000001\"");
    QVERIFY(!qds::io::DocumentFile::fromXml(invalid, loaded, workspace, &error));
}

void TestViewFiles::invalidNativeViews()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock, {10.0, 20.0});
    const EntityId auxiliary = document.createVariable(kDefaultViewId, ElementKind::Variable, {200.0, 20.0});
    document.createConnector(kDefaultViewId, auxiliary, stock);
    const EntityId comment = document.createComment(kDefaultViewId, QStringLiteral("Note"), {50.0, 100.0});
    const ViewId second = document.duplicateView(kDefaultViewId);
    qds::io::Workspace workspace;
    workspace.activeViewId = second;
    workspace.views.push_back({second, true, 1.2, {20.0, 30.0}});
    QString error;
    const QByteArray xml = qds::io::DocumentFile::toXml(document, workspace, &error);
    QVERIFY(!xml.isEmpty());

    const auto expectInvalid = [&xml](const QByteArray &candidate) {
        Document target;
        qds::io::Workspace targetWorkspace;
        QString message;
        QVERIFY2(!qds::io::DocumentFile::fromXml(candidate, target, targetWorkspace, &message), qPrintable(candidate));
        QVERIFY(!message.isEmpty());
    };

    QByteArray invalid = xml;
    invalid.replace(QStringLiteral("view uid=\"%1\"").arg(second).toUtf8(), "view uid=\"1\"");
    expectInvalid(invalid);
    invalid = xml;
    invalid.replace("active-view=\"" + QByteArray::number(second) + "\"", "active-view=\"999\"");
    expectInvalid(invalid);
    invalid = xml;
    invalid.replace("<projection ref=\"" + QByteArray::number(static_cast<qulonglong>(stock)) + "\"", "<projection ref=\"999\"");
    expectInvalid(invalid);
    invalid = xml;
    invalid.replace("<comment uid=\"" + QByteArray::number(static_cast<qulonglong>(comment)) + "\"",
        "<comment uid=\"" + QByteArray::number(static_cast<qulonglong>(stock)) + "\"");
    expectInvalid(invalid);
    invalid = xml;
    const int viewsBegin = invalid.indexOf("<views>");
    const int viewsEnd = invalid.indexOf("</views>");
    QVERIFY(viewsBegin >= 0 && viewsEnd > viewsBegin);
    invalid.remove(viewsBegin + int(QByteArray("<views>").size()), viewsEnd - viewsBegin - int(QByteArray("<views>").size()));
    expectInvalid(invalid);

    invalid = xml;
    const int secondBegin = invalid.indexOf("<view uid=\"" + QByteArray::number(second) + "\"");
    const int secondEnd = invalid.indexOf("</view>", secondBegin);
    QVERIFY(secondBegin >= 0 && secondEnd > secondBegin);
    const QByteArray privateReference = "<projection ref=\"" + QByteArray::number(static_cast<qulonglong>(comment))
        + "\" layer-id=\"" + QByteArray::number(document.view(second).defaultLayerId())
        + "\" x=\"0\" y=\"0\"/>";
    invalid.insert(secondEnd, privateReference);
    expectInvalid(invalid);
}

void TestViewFiles::displayConnectorUpgradeAndImport()
{
    const QByteArray legacy(
        "<qds-document version=\"1\"><model>"
        "<variable uid=\"1\" name=\"A\" x=\"0\" y=\"0\"><eqn>1</eqn></variable>"
        "</model><diagram>"
        "<comment uid=\"2\" x=\"100\" y=\"100\">Note</comment>"
        "<connector uid=\"3\" from=\"2\" to=\"1\" x=\"0\" y=\"0\" mode=\"bezier\"/>"
        "</diagram><workspace zoom=\"1.5\" center-x=\"20\" center-y=\"30\"/></qds-document>");
    Document upgraded;
    qds::io::Workspace workspace;
    QString error;
    QVERIFY2(qds::io::DocumentFile::fromXml(legacy, upgraded, workspace, &error), qPrintable(error));
    QVERIFY(upgraded.findByName(QStringLiteral("A")));
    QVERIFY(projectedKind(upgraded.view(kDefaultViewId), ElementKind::Comment));
    QVERIFY(!projectedKind(upgraded.view(kDefaultViewId), ElementKind::Connector));
    QCOMPARE(workspace.activeViewId, kDefaultViewId);
    QCOMPARE(workspace.views.size(), 1);
    QCOMPARE(workspace.views.front().zoom, 1.5);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("comment-connector.xmile"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("<xmile><model><variables><aux name=\"A\"><eqn>1</eqn></aux></variables></model>"
        "<views><view><aux name=\"A\" x=\"0\" y=\"0\"/>"
        "<text_box uid=\"20\" name=\"Note\" x=\"100\" y=\"100\"/>"
        "<connector from=\"Note\" to=\"A\"/></view></views></xmile>");
    file.close();
    Document imported;
    QVERIFY2(qds::io::XmileFile::importFile(path, imported, &error), qPrintable(error));
    QVERIFY(imported.findByName(QStringLiteral("A")));
    QVERIFY(projectedKind(imported.view(kDefaultViewId), ElementKind::Comment));
    QVERIFY(!projectedKind(imported.view(kDefaultViewId), ElementKind::Connector));
}

void TestViewFiles::invalidNativeCharts()
{
    Document document;
    ChartDefinition::Data data;
    data.type = ChartDefinition::Type::CausesStrip;
    data.seriesStyle = ChartDefinition::SeriesStyle::Points;
    data.variableNameKey = QStringLiteral("stock1");
    data.width = 520.0;
    data.timeRange = ChartDefinition::AxisRange {0.0, 10.0};
    document.createChart(kDefaultViewId, data);
    qds::io::Workspace workspace;
    QString error;
    const QByteArray xml = qds::io::DocumentFile::toXml(document, workspace, &error);
    QVERIFY(!xml.isEmpty());
    const auto expectInvalid = [&xml](const QByteArray &candidate) {
        Document loaded;
        qds::io::Workspace loadedWorkspace;
        QString message;
        QVERIFY(!qds::io::DocumentFile::fromXml(candidate, loaded, loadedWorkspace, &message));
        QVERIFY(!message.isEmpty());
    };
    QByteArray invalid = xml;
    invalid.replace("width=\"520\"", "width=\"100\"");
    QVERIFY(invalid != xml);
    expectInvalid(invalid);
    invalid = xml;
    invalid.replace("<var key=", "<var key=\"stock1\"/><var key=");
    QVERIFY(invalid != xml);
    expectInvalid(invalid);
    invalid = xml;
    invalid.replace("type=\"causes-strip\"", "type=\"unknown\"");
    QVERIFY(invalid != xml);
    expectInvalid(invalid);
    invalid = xml;
    invalid.replace("series-style=\"points\"", "series-style=\"unknown\"");
    QVERIFY(invalid != xml);
    expectInvalid(invalid);
    invalid = xml;
    invalid.replace("<time-range min=\"0\" max=\"10\"", "<time-range min=\"20\" max=\"10\"");
    QVERIFY(invalid != xml);
    expectInvalid(invalid);

    Document emptyDocument;
    emptyDocument.createChart(kDefaultViewId, {});
    const QByteArray emptyXml = qds::io::DocumentFile::toXml(emptyDocument, workspace, &error);
    QVERIFY(!emptyXml.isEmpty());
    QVERIFY(!emptyXml.contains("<var"));
    Document emptyLoaded;
    QVERIFY2(qds::io::DocumentFile::fromXml(emptyXml, emptyLoaded, workspace, &error), qPrintable(error));
    const DocumentElement *emptyChart = projectedKind(emptyLoaded.view(kDefaultViewId), ElementKind::Chart);
    QVERIFY(emptyChart);
    QVERIFY(static_cast<const ChartDefinition *>(emptyChart)->data().variableNameKey.isEmpty());

    Document sliderDocument;
    const EntityId literal = sliderDocument.createVariable(kDefaultViewId, ElementKind::Variable);
    sliderDocument.setEquation(literal, "2");
    QVERIFY(sliderDocument.setModelParameter(literal, true));
    SliderGroupDefinition::Data sliderData;
    sliderData.parameterIds = {literal};
    sliderDocument.createSliderGroup(kDefaultViewId, sliderData);
    const QByteArray sliderXml = qds::io::DocumentFile::toXml(sliderDocument, workspace, &error);
    QVERIFY(!sliderXml.isEmpty());
    invalid = sliderXml;
    invalid.replace("width=\"320\"", "width=\"100\"");
    QVERIFY(invalid != sliderXml);
    expectInvalid(invalid);
    invalid = sliderXml;
    invalid.replace("<parameter ref=", "<parameter ref=\"2\"/><parameter ref=");
    QVERIFY(invalid != sliderXml);
    expectInvalid(invalid);
    invalid = sliderXml;
    invalid.replace("<parameter ref=", "<parameter ref=\"999\"/><parameter ref=");
    QVERIFY(invalid != sliderXml);
    expectInvalid(invalid);
}

QObject *createTestViewFiles()
{
    return new TestViewFiles;
}

#include "TestViewFiles.moc"
