#include <core/Document.h>

#include <QtTest>

using namespace qds::core;

class TestViews : public QObject
{
    Q_OBJECT

private slots:
    void explicitViewProjections();
    void duplicateAndRemoveViews();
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

QObject *createTestViews()
{
    return new TestViews;
}

#include "TestViews.moc"
