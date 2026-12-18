#include <DiagramRenderer.h>

#include <io/DocumentFile.h>

#include <QTemporaryDir>
#include <QtTest>

using namespace qds::core;

namespace {

int nonBackgroundPixels(const QImage &image, const QColor &background)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            count += image.pixelColor(x, y) != background ? 1 : 0;
    }
    return count;
}

Document model()
{
    Document document;
    const EntityId stock = document.createVariable(kDefaultViewId, ElementKind::Stock, {0.0, 0.0});
    document.rename(stock, "Inventory");
    document.setInitialEquation(stock, "10");
    const EntityId cloud = document.createCloud(kDefaultViewId, {-220.0, 0.0});
    const EntityId flow = document.createFlow(kDefaultViewId, cloud, stock);
    document.rename(flow, "Inflow");
    document.setEquation(flow, "5");
    const EntityId rate = document.createVariable(kDefaultViewId, ElementKind::Variable, {0.0, -160.0});
    document.rename(rate, "Rate");
    document.setEquation(rate, "2");
    document.setModelParameter(rate, true);
    const EntityId connector = document.createConnector(kDefaultViewId, rate, stock, ConnectorPolarity::Positive);
    document.setConnectorAnnotations(connector, ConnectorPolarity::Positive, true);
    document.setRoute(kDefaultViewId, connector, Route {RouteMode::Bezier, {{{0.5, 40.0}, false}}, true, false});
    document.createComment(kDefaultViewId, "Static model diagram", {0.0, 160.0});
    document.createLoopIdentifier(kDefaultViewId, LoopKind::Balancing, LoopDirection::Clockwise,
        "Inventory control", {250.0, -150.0});
    ChartDefinition::Data chart;
    chart.variableNameKey = QStringLiteral("inventory");
    chart.title = QStringLiteral("Static chart frame");
    document.createChart(kDefaultViewId, chart, {350.0, 50.0});
    SliderGroupDefinition::Data panel;
    panel.parameterIds = {rate};
    panel.width = 260.0;
    panel.height = 80.0;
    document.createSliderGroup(kDefaultViewId, panel, {300.0, 280.0});
    return document;
}

class TestDiagramRenderer : public QObject
{
    Q_OBJECT

private slots:
    void completeModelAndLayers();
    void roundTripAndFiles();
    void selectedRouteUsesButDoesNotDrawEndpoints();
    void openRouteIsNotFilled();
};

void TestDiagramRenderer::completeModelAndLayers()
{
    Document document = model();
    qds::render::DiagramRenderOptions options;
    options.scale = 1.0;
    const qds::render::DiagramRenderResult full = qds::render::renderDocument(document, options);
    QVERIFY(!full.image.isNull());
    QVERIFY(full.elementCount >= 8);
    QCOMPARE(full.routeCount, 2);
    QVERIFY(nonBackgroundPixels(full.image, options.background) > 100);
    const LayerId hidden = document.createLayer(kDefaultViewId, "Hidden");
    QVERIFY(hidden != 0);
    const ModelElement *stock = document.findByName("Inventory");
    QVERIFY(document.setElementLayer(kDefaultViewId, stock->id(), hidden));
    QVERIFY(document.setLayerState(kDefaultViewId, hidden, false, true, false));
    const QImage withoutStock = qds::render::renderDocument(document, options).image;
    QVERIFY(!withoutStock.isNull());
    QVERIFY(withoutStock != full.image);
    options.elementIds = {stock->id()};
    const QImage hiddenSelection = qds::render::renderDocument(document, options).image;
    QVERIFY(!hiddenSelection.isNull());
}

void TestDiagramRenderer::roundTripAndFiles()
{
    Document document = model();
    qds::render::DiagramRenderOptions options;
    options.scale = 0.5;
    const QImage original = qds::render::renderDocument(document, options).image;
    QString error;
    const QByteArray xml = qds::io::DocumentFile::toXml(document, {}, &error);
    QVERIFY(!xml.isEmpty());
    Document restored;
    qds::io::Workspace workspace;
    QVERIFY(qds::io::DocumentFile::fromXml(xml, restored, workspace, &error));
    const QImage copy = qds::render::renderDocument(restored, options).image;
    QCOMPARE(copy.size(), original.size());
    QCOMPARE(copy, original);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString png = directory.filePath("model.png");
    const QString jpeg = directory.filePath("model.jpg");
    QVERIFY2(qds::render::writeImage(original, png, "png", 90, &error), qPrintable(error));
    QVERIFY2(qds::render::writeImage(original, jpeg, "jpeg", 90, &error), qPrintable(error));
    QCOMPARE(QImage(png).size(), original.size());
    QCOMPARE(QImage(jpeg).size(), original.size());
}

void TestDiagramRenderer::selectedRouteUsesButDoesNotDrawEndpoints()
{
    Document document;
    const EntityId left = document.createVariable(kDefaultViewId, ElementKind::Variable, {0.0, 0.0});
    const EntityId right = document.createVariable(kDefaultViewId, ElementKind::Variable, {300.0, 0.0});
    document.rename(left, "Left endpoint");
    document.rename(right, "Right endpoint");
    const EntityId connector = document.createConnector(kDefaultViewId, left, right);
    qds::render::DiagramRenderOptions options;
    options.elementIds = {connector};
    options.scale = 1.0;
    const qds::render::DiagramRenderResult result = qds::render::renderDocument(document, options);
    QCOMPARE(result.elementCount, 1);
    QCOMPARE(result.routeCount, 1);
    QVERIFY(nonBackgroundPixels(result.image, options.background) > 10);
}

void TestDiagramRenderer::openRouteIsNotFilled()
{
    Document document;
    const EntityId left = document.createVariable(kDefaultViewId, ElementKind::Variable, {0.0, 0.0});
    const EntityId right = document.createVariable(kDefaultViewId, ElementKind::Variable, {300.0, 0.0});
    document.rename(left, "Left");
    document.rename(right, "Right");
    const EntityId connector = document.createConnector(kDefaultViewId, left, right);
    document.setRoute(kDefaultViewId, connector, Route {RouteMode::Bezier, {{{0.5, 100.0}, false}}, true, false});
    qds::render::DiagramRenderOptions options;
    options.scale = 1.0;
    const qds::render::DiagramRenderResult result = qds::render::renderDocument(document, options);
    const QPointF scenePoint(150.0, 25.0);
    const QPoint pixel = ((scenePoint - result.contentBounds.topLeft())
        * (result.image.width() / result.contentBounds.width())).toPoint();
    QCOMPARE(result.image.pixelColor(pixel), options.background);
}

} // namespace

QTEST_MAIN(TestDiagramRenderer)
#include "TestDiagramRenderer.moc"
