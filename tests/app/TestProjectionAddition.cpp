#include "ProjectionAdditionPlan.h"

#include <QtTest>

using namespace qds::core;

namespace {

enum class EndpointState {
    Visible,
    VisibleLocked,
    Hidden,
    Missing
};

struct Fixture {
    Fixture()
    {
        target = document.createView(QStringLiteral("Target"));
        for (int index = 0; index < 2; ++index) {
            stocks[index] = document.createVariable(kDefaultViewId, ElementKind::Stock, {index * 240.0, 0.0});
            clouds[index] = document.createCloud(kDefaultViewId, {index * 240.0, 180.0});
        }
        flows[0] = document.createFlow(kDefaultViewId, stocks[0], stocks[1]);
        flows[1] = document.createFlow(kDefaultViewId, stocks[0], clouds[0]);
        flows[2] = document.createFlow(kDefaultViewId, clouds[0], stocks[0]);
        flows[3] = document.createFlow(kDefaultViewId, clouds[0], clouds[1]);
        connector = document.createConnector(kDefaultViewId, stocks[0], stocks[1]);
        comment = document.createComment(kDefaultViewId, QStringLiteral("Private"), {20.0, 20.0});
    }

    Document document;
    ViewId target = 0;
    EntityId stocks[2] = {};
    EntityId clouds[2] = {};
    EntityId flows[4] = {};
    EntityId connector = 0;
    EntityId comment = 0;
};

void projectEndpoint(Document &document, ViewId viewId, EntityId id, EndpointState state)
{
    if (state == EndpointState::Missing)
        return;
    LayerId layer = document.view(viewId).defaultLayerId();
    if (state != EndpointState::Visible) {
        layer = document.createLayer(viewId, QStringLiteral("Layer %1").arg(id));
        document.setLayerState(viewId, layer, state != EndpointState::Hidden, true,
            state == EndpointState::VisibleLocked);
    }
    ViewProjection projection;
    projection.layerId = layer;
    projection.position = {static_cast<double>(id) * 40.0, 0.0};
    document.applyProjection({viewId, id, projection});
}

ProjectionAdditionRequest requestFor(const Fixture &fixture, ProjectionAdditionOperation operation)
{
    ProjectionAdditionRequest request;
    request.operation = operation;
    request.sourceViewId = operation == ProjectionAdditionOperation::AddSelectionToView
        ? kDefaultViewId : fixture.target;
    request.targetViewId = fixture.target;
    request.targetLayerId = fixture.document.view(fixture.target).defaultLayerId();
    return request;
}

QSet<EntityId> ids(const QVector<EntityId> &values)
{
    return QSet<EntityId>(values.begin(), values.end());
}

void expectPlan(const ProjectionAdditionPlan &plan, const QSet<EntityId> &expectedAdditions,
    const QSet<EntityId> &expectedClouds, bool confirmation)
{
    if (expectedAdditions.isEmpty() && !plan.issues.isEmpty())
        Q_ASSERT(!plan.issues.isEmpty());
    QCOMPARE(ids(plan.additions), expectedAdditions);
    QCOMPARE(plan.automaticClouds, expectedClouds);
    QCOMPARE(plan.confirmationRequired, confirmation);
}

} // namespace

class TestProjectionAddition : public QObject
{
    Q_OBJECT

private slots:
    void showFlowEndpointMatrix();
    void addFlowSelectionAndPromptMatrix();
    void connectorEndpointMatrix();
    void nodeTargetAndLayerMatrix();
    void invalidEmptyAndExistingSelections();
    void privateObjectsAndNoAutomaticConnectors();
};

void TestProjectionAddition::showFlowEndpointMatrix()
{
    int cases = 0;
    for (int topology = 0; topology < 4; ++topology) {
        for (int firstRaw = 0; firstRaw < 4; ++firstRaw) {
            for (int secondRaw = 0; secondRaw < 4; ++secondRaw) {
                Fixture fixture;
                const EntityId flowId = fixture.flows[topology];
                const auto *flow = static_cast<const Flow *>(fixture.document.find(flowId));
                const bool firstCloud = fixture.document.find(flow->endpoints().from)->kind() == ElementKind::Cloud;
                const bool secondCloud = fixture.document.find(flow->endpoints().to)->kind() == ElementKind::Cloud;
                projectEndpoint(fixture.document, fixture.target, flow->endpoints().from, EndpointState::Missing);
                const auto first = static_cast<EndpointState>(firstRaw);
                const auto second = static_cast<EndpointState>(secondRaw);
                projectEndpoint(fixture.document, fixture.target, flow->endpoints().from, first);
                projectEndpoint(fixture.document, fixture.target, flow->endpoints().to, second);
                ProjectionAdditionRequest request = requestFor(fixture, ProjectionAdditionOperation::ShowFlowInCurrentView);
                request.selectedIds = {flowId};
                const ProjectionAdditionPlan plan = buildProjectionAdditionPlan(fixture.document, request);
                const auto valid = [](EndpointState state, bool cloud) {
                    return cloud || state == EndpointState::Visible || state == EndpointState::VisibleLocked;
                };
                const bool success = valid(first, firstCloud) && valid(second, secondCloud);
                if (!success) {
                    QVERIFY(!plan.issues.isEmpty());
                    QVERIFY(plan.additions.isEmpty());
                } else {
                    QVERIFY(plan.issues.isEmpty());
                    QSet<EntityId> expected {flowId};
                    QSet<EntityId> clouds;
                    if (firstCloud && first == EndpointState::Missing)
                        clouds.insert(flow->endpoints().from);
                    if (secondCloud && second == EndpointState::Missing)
                        clouds.insert(flow->endpoints().to);
                    expected.unite(clouds);
                    expectPlan(plan, expected, clouds, false);
                }
                ++cases;
            }
        }
    }
    QCOMPARE(cases, 64);
}

void TestProjectionAddition::addFlowSelectionAndPromptMatrix()
{
    int cases = 0;
    for (int topology = 0; topology < 4; ++topology) {
        for (int firstRaw = 0; firstRaw < 4; ++firstRaw) {
            for (int secondRaw = 0; secondRaw < 4; ++secondRaw) {
                for (int selectionMode = 0; selectionMode < 3; ++selectionMode) {
                    Fixture fixture;
                    const EntityId flowId = fixture.flows[topology];
                    const auto *flow = static_cast<const Flow *>(fixture.document.find(flowId));
                    const bool firstCloud = fixture.document.find(flow->endpoints().from)->kind() == ElementKind::Cloud;
                    const bool secondCloud = fixture.document.find(flow->endpoints().to)->kind() == ElementKind::Cloud;
                    const auto first = static_cast<EndpointState>(firstRaw);
                    const auto second = static_cast<EndpointState>(secondRaw);
                    projectEndpoint(fixture.document, fixture.target, flow->endpoints().from, first);
                    projectEndpoint(fixture.document, fixture.target, flow->endpoints().to, second);
                    ProjectionAdditionRequest request = requestFor(fixture, ProjectionAdditionOperation::AddSelectionToView);
                    request.selectedIds = {flowId};
                    if (selectionMode > 0) {
                        if (!firstCloud)
                            request.selectedIds.push_back(flow->endpoints().from);
                        if (!secondCloud)
                            request.selectedIds.push_back(flow->endpoints().to);
                    }
                    if (selectionMode == 2) {
                        if (firstCloud)
                            request.selectedIds.push_back(flow->endpoints().from);
                        if (secondCloud)
                            request.selectedIds.push_back(flow->endpoints().to);
                    }
                    const ProjectionAdditionPlan plan = buildProjectionAdditionPlan(fixture.document, request);
                    const auto valid = [selectionMode](EndpointState state, bool cloud) {
                        return cloud || state == EndpointState::Visible || state == EndpointState::VisibleLocked
                            || (selectionMode > 0 && state == EndpointState::Missing);
                    };
                    const bool success = valid(first, firstCloud) && valid(second, secondCloud);
                    if (!success) {
                        QVERIFY(!plan.issues.isEmpty());
                        QVERIFY(plan.additions.isEmpty());
                    } else {
                        QSet<EntityId> expected;
                        QSet<EntityId> clouds;
                        for (EntityId id : request.selectedIds) {
                            if (!fixture.document.view(fixture.target).isProjected(id))
                                expected.insert(id);
                        }
                        if (firstCloud && first == EndpointState::Missing && !request.selectedIds.contains(flow->endpoints().from))
                            clouds.insert(flow->endpoints().from);
                        if (secondCloud && second == EndpointState::Missing && !request.selectedIds.contains(flow->endpoints().to))
                            clouds.insert(flow->endpoints().to);
                        expected.unite(clouds);
                        expectPlan(plan, expected, clouds,
                            selectionMode == 1 && topology != 3 && !clouds.isEmpty());
                    }
                    ++cases;
                }
            }
        }
    }
    QCOMPARE(cases, 192);
}

void TestProjectionAddition::connectorEndpointMatrix()
{
    int cases = 0;
    for (int firstRaw = 0; firstRaw < 5; ++firstRaw) {
        for (int secondRaw = 0; secondRaw < 5; ++secondRaw) {
            Fixture fixture;
            const auto *connector = static_cast<const Connector *>(fixture.document.find(fixture.connector));
            const EntityId endpoints[2] = {connector->from(), connector->to()};
            ProjectionAdditionRequest request = requestFor(fixture, ProjectionAdditionOperation::AddSelectionToView);
            request.selectedIds = {fixture.connector};
            bool success = true;
            QSet<EntityId> expected {fixture.connector};
            for (int endpoint = 0; endpoint < 2; ++endpoint) {
                const int state = endpoint == 0 ? firstRaw : secondRaw;
                if (state == 0) {
                    request.selectedIds.push_back(endpoints[endpoint]);
                    expected.insert(endpoints[endpoint]);
                } else {
                    projectEndpoint(fixture.document, fixture.target, endpoints[endpoint], static_cast<EndpointState>(state - 1));
                    success = success && state <= 2;
                }
            }
            const ProjectionAdditionPlan plan = buildProjectionAdditionPlan(fixture.document, request);
            if (success)
                expectPlan(plan, expected, {}, false);
            else {
                QVERIFY(!plan.issues.isEmpty());
                QVERIFY(plan.additions.isEmpty());
            }
            ++cases;
        }
    }
    QCOMPARE(cases, 25);
}

void TestProjectionAddition::nodeTargetAndLayerMatrix()
{
    int cases = 0;
    for (const ElementKind kind : {ElementKind::Stock, ElementKind::Variable, ElementKind::Lookup, ElementKind::Data}) {
        for (int targetRaw = 0; targetRaw < 4; ++targetRaw) {
            for (int layerRaw = 0; layerRaw < 3; ++layerRaw) {
                Fixture fixture;
                EntityId id = 0;
                if (kind == ElementKind::Lookup)
                    id = fixture.document.createLookup(kDefaultViewId);
                else
                    id = fixture.document.createVariable(kDefaultViewId, kind);
                projectEndpoint(fixture.document, fixture.target, id, static_cast<EndpointState>(targetRaw));
                const LayerId layer = fixture.document.view(fixture.target).defaultLayerId();
                fixture.document.setLayerState(fixture.target, layer, layerRaw != 1, true, layerRaw == 2);
                ProjectionAdditionRequest request = requestFor(fixture, ProjectionAdditionOperation::AddNodeToCurrentView);
                request.selectedIds = {id};
                const ProjectionAdditionPlan plan = buildProjectionAdditionPlan(fixture.document, request);
                const bool exists = targetRaw != 3;
                if (exists)
                    expectPlan(plan, {}, {}, false);
                else if (layerRaw == 0)
                    expectPlan(plan, {id}, {}, false);
                else {
                    QVERIFY(!plan.issues.isEmpty());
                    QVERIFY(plan.additions.isEmpty());
                }
                ++cases;
            }
        }
    }
    QCOMPARE(cases, 48);
}

void TestProjectionAddition::invalidEmptyAndExistingSelections()
{
    Fixture fixture;
    ProjectionAdditionRequest request = requestFor(fixture, ProjectionAdditionOperation::AddSelectionToView);
    QVERIFY(!buildProjectionAdditionPlan(fixture.document, request).issues.isEmpty());
    request.selectedIds = {999999};
    QVERIFY(!buildProjectionAdditionPlan(fixture.document, request).issues.isEmpty());
    request.targetViewId = kDefaultViewId;
    request.selectedIds = {fixture.stocks[0]};
    QVERIFY(!buildProjectionAdditionPlan(fixture.document, request).issues.isEmpty());

    request = requestFor(fixture, ProjectionAdditionOperation::AddSelectionToView);
    projectEndpoint(fixture.document, fixture.target, fixture.flows[0], EndpointState::Hidden);
    request.selectedIds = {fixture.flows[0]};
    const ProjectionAdditionPlan existing = buildProjectionAdditionPlan(fixture.document, request);
    expectPlan(existing, {}, {}, false);
}

void TestProjectionAddition::privateObjectsAndNoAutomaticConnectors()
{
    Fixture fixture;
    ProjectionAdditionRequest request = requestFor(fixture, ProjectionAdditionOperation::AddSelectionToView);
    request.selectedIds = {fixture.stocks[0], fixture.stocks[1], fixture.comment};
    const ProjectionAdditionPlan plan = buildProjectionAdditionPlan(fixture.document, request);
    QVERIFY(plan.issues.isEmpty());
    QCOMPARE(ids(plan.additions), (QSet<EntityId> {fixture.stocks[0], fixture.stocks[1], fixture.comment}));
    QVERIFY(!plan.additions.contains(fixture.connector));
    QVERIFY(plan.privateSources.contains(fixture.comment));
    QVERIFY(!plan.privateSources.contains(fixture.stocks[0]));
}

QObject *createTestProjectionAddition()
{
    return new TestProjectionAddition;
}

#include "TestProjectionAddition.moc"
