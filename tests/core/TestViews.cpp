#include <core/Document.h>

#include <QtTest>

using namespace qds::core;

class TestViews : public QObject
{
    Q_OBJECT

private slots:
    void explicitViewProjections();
    void duplicateAndRemoveViews();
    void chartDefinitions();
    void sliderGroupDefinitions();
};

void TestViews::explicitViewProjections()
{
    Document document;
    QCOMPARE(document.views().size(), 1);
    QCOMPARE(document.view(kDefaultViewId).id(), kDefaultViewId);
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock, {10.0, 20.0});
    const ViewId analysis = document.createView(QStringLiteral("Analysis"));
    QVERIFY(analysis != kDefaultViewId);
    const EntityId auxiliary = document.createVariable(analysis, ElementKind::Variable, {100.0, 200.0});
    QVERIFY(!document.view(kDefaultViewId).isProjected(auxiliary));
    QVERIFY(document.view(analysis).isProjected(auxiliary));

    ViewProjection projection;
    projection.position = {30.0, 40.0};
    projection.layerId = document.view(kDefaultViewId).defaultLayerId();
    QVERIFY(document.addProjection(kDefaultViewId, auxiliary, projection));
    QCOMPARE(document.view(kDefaultViewId).projection(auxiliary)->position, Vec2({30.0, 40.0}));
    QCOMPARE(document.view(analysis).projection(auxiliary)->position, Vec2({100.0, 200.0}));
    const LayerId inputs = document.createLayer(analysis, QStringLiteral("Inputs"));
    QVERIFY(document.setElementLayer(analysis, auxiliary, inputs));
    QCOMPARE(document.view(analysis).projection(auxiliary)->layerId, inputs);
    QCOMPARE(document.view(kDefaultViewId).projection(auxiliary)->layerId,
        document.view(kDefaultViewId).defaultLayerId());

    const ElementSnapshot semantic = *document.capture(auxiliary);
    QVERIFY(semantic.id == auxiliary);
    const ElementViewSnapshot viewSnapshot = *document.captureProjection(analysis, auxiliary);
    QCOMPARE(viewSnapshot.viewId, analysis);
    QCOMPARE(viewSnapshot.projection.layerId, inputs);
    QVERIFY(document.rename(auxiliary, QStringLiteral("Shared")));
    QCOMPARE(document.findByName(QStringLiteral("Shared"))->id(), auxiliary);
    QVERIFY(document.removeProjection(analysis, auxiliary));
    QVERIFY(!document.view(analysis).isProjected(auxiliary));
    QVERIFY(document.find(auxiliary));
    QVERIFY(document.applyProjection(viewSnapshot));
    QCOMPARE(document.view(analysis).projection(auxiliary)->layerId, inputs);
}

void TestViews::duplicateAndRemoveViews()
{
    Document document;
    const EntityId first = document.createVariable(kDefaultViewId, ElementKind::Variable, {0.0, 0.0});
    const EntityId second = document.createVariable(kDefaultViewId, ElementKind::Variable, {200.0, 0.0});
    const EntityId connector = document.createConnector(kDefaultViewId, first, second);
    const EntityId comment = document.createComment(kDefaultViewId, QStringLiteral("Note"), {20.0, 30.0});
    const LayerId overlay = document.createLayer(kDefaultViewId, QStringLiteral("Overlay"));
    QVERIFY(document.setElementLayer(kDefaultViewId, first, overlay));
    const ViewId copy = document.duplicateView(kDefaultViewId);
    QVERIFY(copy != kDefaultViewId);
    QCOMPARE(document.views().size(), 2);
    QVERIFY(document.view(copy).isProjected(first));
    QVERIFY(document.view(copy).isProjected(connector));
    QVERIFY(document.findConnector(first, second) == connector);
    QSet<LayerId> copiedLayers;
    QCOMPARE(document.view(copy).layers().size(), document.view(kDefaultViewId).layers().size());
    for (int index = 0; index < document.view(copy).layers().size(); ++index) {
        const LayerData &layer = document.view(copy).layers()[index];
        QVERIFY(!copiedLayers.contains(layer.id));
        copiedLayers.insert(layer.id);
        QCOMPARE(layer.name, document.view(kDefaultViewId).layers()[index].name);
    }
    QVERIFY(copiedLayers.contains(document.view(copy).defaultLayerId()));
    QCOMPARE(document.view(copy).findLayer(document.view(copy).layerId(first))->name, QStringLiteral("Overlay"));

    EntityId copiedComment = 0;
    for (const DocumentElement &element : document.elements()) {
        if (element.kind() == ElementKind::Comment && element.id() != comment)
            copiedComment = element.id();
    }
    QVERIFY(copiedComment != 0);
    QVERIFY(document.view(copy).isProjected(copiedComment));
    QVERIFY(!document.view(kDefaultViewId).isProjected(copiedComment));
    const ViewId secondCopy = document.duplicateView(kDefaultViewId);
    QVERIFY(secondCopy != 0 && secondCopy != copy);
    QCOMPARE(document.view(secondCopy).name(), QStringLiteral("Default Copy 2"));
    QVERIFY(document.removeView(secondCopy));

    QVERIFY(document.removeProjection(kDefaultViewId, connector));
    QVERIFY(document.find(connector));
    QVERIFY(document.view(copy).isProjected(connector));
    QVERIFY(document.removeView(copy));
    QVERIFY(document.find(first));
    QVERIFY(!document.find(copiedComment));
    QVERIFY(!document.find(connector));
    QVERIFY(!document.removeView(kDefaultViewId));
}

void TestViews::chartDefinitions()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock);
    QVERIFY(document.rename(stock, QStringLiteral("Population")));
    ChartDefinition::Data data;
    data.variableNameKey = QStringLiteral("population");
    data.title = QStringLiteral("Population history");
    data.width = 520.0;
    data.height = 380.0;
    data.timeRange = ChartDefinition::AxisRange {0.0, 10.0};
    data.valueRange = ChartDefinition::AxisRange {0.0, 1000.0};
    const EntityId chart = document.createChart(kDefaultViewId, data, {300.0, 200.0});
    QVERIFY(chart != 0);
    QCOMPARE(document.find(chart)->kind(), ElementKind::Chart);
    QCOMPARE(static_cast<const ChartDefinition *>(document.find(chart))->data(), data);
    QCOMPARE(document.view(kDefaultViewId).position(chart), Vec2({300.0, 200.0}));

    const ViewId copy = document.duplicateView(kDefaultViewId);
    QVERIFY(copy != 0);
    EntityId copiedChart = 0;
    for (const DocumentElement *element : document.view(copy).projectedElements()) {
        if (element->kind() == ElementKind::Chart)
            copiedChart = element->id();
    }
    QVERIFY(copiedChart != 0 && copiedChart != chart);
    QVERIFY(document.rename(stock, QStringLiteral("Rabbit Population")));
    QCOMPARE(static_cast<const ChartDefinition *>(document.find(chart))->data().variableNameKey,
        QStringLiteral("rabbit_population"));
    QCOMPARE(static_cast<const ChartDefinition *>(document.find(copiedChart))->data().variableNameKey,
        QStringLiteral("rabbit_population"));

    ChartDefinition::Data updated = data;
    updated.variableNameKey = QStringLiteral("rabbit_population");
    updated.type = ChartDefinition::Type::CausesStrip;
    updated.seriesStyle = ChartDefinition::SeriesStyle::LinePoints;
    updated.width = 640.0;
    updated.timeRange.reset();
    QVERIFY(document.setChart(chart, updated));
    QCOMPARE(document.capture(chart)->chartData, updated);
    QVERIFY(document.apply(*document.capture(copiedChart)));
    QVERIFY(document.removeProjection(kDefaultViewId, chart));
    QVERIFY(!document.find(chart));
    QVERIFY(document.find(copiedChart));
    QVERIFY(document.removeView(copy));
    QVERIFY(!document.find(copiedChart));

    ChartDefinition::Data empty;
    const EntityId emptyChart = document.createChart(kDefaultViewId, empty);
    QVERIFY(emptyChart != 0);
    QVERIFY(static_cast<const ChartDefinition *>(document.find(emptyChart))->data().variableNameKey.isEmpty());

    ChartDefinition::Data invalid = updated;
    invalid.variableNameKey = QStringLiteral(" ");
    QVERIFY(!document.createChart(kDefaultViewId, invalid));
    invalid = updated;
    invalid.width = 100.0;
    QVERIFY(!document.createChart(kDefaultViewId, invalid));
    invalid = updated;
    invalid.valueRange = ChartDefinition::AxisRange {2.0, 1.0};
    QVERIFY(!document.createChart(kDefaultViewId, invalid));
}

void TestViews::sliderGroupDefinitions()
{
    Document document;
    const EntityId rate = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(rate, "rate");
    document.setEquation(rate, "2");
    QVERIFY(document.setModelParameter(rate, true));
    const EntityId coverage = document.createVariable(kDefaultViewId, ElementKind::Variable, {100.0, 0.0});
    document.rename(coverage, "coverage");
    document.setEquation(coverage, "3");
    QVERIFY(document.setModelParameter(coverage, true));
    SliderGroupDefinition::Data data;
    data.parameterIds = {rate, coverage};
    const EntityId first = document.createSliderGroup(kDefaultViewId, data, {300.0, 200.0});
    const EntityId second = document.createSliderGroup(kDefaultViewId, data, {600.0, 200.0});
    QVERIFY(first != 0 && second != 0 && first != second);
    QCOMPARE(document.find(first)->kind(), ElementKind::SliderGroup);
    QCOMPARE(static_cast<const SliderGroupDefinition *>(document.find(first))->data(), data);
    QCOMPARE(static_cast<const SliderGroupDefinition *>(document.find(second))->data(), data);
    QCOMPARE(document.view(kDefaultViewId).position(first), Vec2({300.0, 200.0}));

    const ViewId copy = document.duplicateView(kDefaultViewId);
    QVERIFY(copy != 0);
    QVector<EntityId> copiedGroups;
    for (const DocumentElement *element : document.view(copy).projectedElements()) {
        if (element->kind() == ElementKind::SliderGroup) {
            copiedGroups.push_back(element->id());
            QCOMPARE(static_cast<const SliderGroupDefinition *>(element)->data(), data);
        }
    }
    QCOMPARE(copiedGroups.size(), 2);
    QVERIFY(!copiedGroups.contains(first) && !copiedGroups.contains(second));

    SliderGroupDefinition::Data invalid = data;
    invalid.parameterIds = {rate, rate};
    QVERIFY(!document.createSliderGroup(kDefaultViewId, invalid));
    invalid.parameterIds = {9999};
    QVERIFY(!document.createSliderGroup(kDefaultViewId, invalid));
    invalid = data;
    invalid.width = 100.0;
    QVERIFY(!document.createSliderGroup(kDefaultViewId, invalid));
    invalid = data;
    invalid.height = 20.0;
    QVERIFY(!document.createSliderGroup(kDefaultViewId, invalid));

    QVERIFY(document.setModelParameter(rate, false));
    QVERIFY(document.setEquation(rate, "coverage * 2"));
    QCOMPARE(static_cast<const SliderGroupDefinition *>(document.find(first))->data(), data);
    QVERIFY(document.setEquation(rate, "4"));
    SliderGroupDefinition::Data resized = data;
    resized.width = 420.0;
    resized.height = 220.0;
    QVERIFY(document.setSliderGroup(first, resized));
    QCOMPARE(document.capture(first)->sliderGroupData, resized);
    const ElementSnapshot beforeRemove = *document.capture(first);
    const ElementSnapshot beforeRate = *document.capture(rate);
    document.remove(rate);
    QCOMPARE(static_cast<const SliderGroupDefinition *>(document.find(first))->data().parameterIds,
        (QVector<EntityId> {coverage}));
    QCOMPARE(static_cast<const SliderGroupDefinition *>(document.find(second))->data().parameterIds,
        (QVector<EntityId> {coverage}));
    for (EntityId id : copiedGroups) {
        QCOMPARE(static_cast<const SliderGroupDefinition *>(document.find(id))->data().parameterIds,
            (QVector<EntityId> {coverage}));
    }
    QVERIFY(document.apply(beforeRate));
    QVERIFY(document.apply(beforeRemove));
    QCOMPARE(document.capture(first)->sliderGroupData, resized);
    QVERIFY(document.removeProjection(kDefaultViewId, second));
    QVERIFY(!document.find(second));
    QVERIFY(document.find(first));
}

QObject *createTestViews()
{
    return new TestViews;
}

#include "TestViews.moc"
