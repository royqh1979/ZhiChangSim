#include "ProjectionAdditionPlan.h"

#include <QObject>

#include <algorithm>

using namespace qds::core;

namespace {

const ViewDefinition *findView(const Document &document, ViewId id)
{
    for (const ViewDefinition *view : document.views()) {
        if (view->id() == id)
            return view;
    }
    return nullptr;
}

bool privateElement(ElementKind kind)
{
    return kind == ElementKind::Comment || kind == ElementKind::LoopIdentifier
        || kind == ElementKind::Chart || kind == ElementKind::SliderGroup;
}

bool visibleProjection(const ViewDefinition &view, EntityId id)
{
    const LayerData *layer = view.findLayer(view.layerId(id));
    return view.isProjected(id) && layer && layer->visible;
}

void addIssue(ProjectionAdditionPlan &plan, const QString &code, const QString &message)
{
    plan.issues.push_back({QString(), IssueSeverity::Error, message, code, {}});
}

void reject(ProjectionAdditionPlan &plan)
{
    plan.additions.clear();
    plan.automaticClouds.clear();
    plan.privateSources.clear();
    plan.confirmationRequired = false;
}

bool supportedNode(ElementKind kind)
{
    return kind == ElementKind::Stock || kind == ElementKind::Variable || kind == ElementKind::Lookup
        || kind == ElementKind::Data;
}

} // namespace

ProjectionAdditionPlan buildProjectionAdditionPlan(const Document &document, const ProjectionAdditionRequest &request)
{
    ProjectionAdditionPlan plan;
    const ViewDefinition *source = findView(document, request.sourceViewId);
    const ViewDefinition *target = findView(document, request.targetViewId);
    if (!source || !target || request.selectedIds.isEmpty()
        || (request.operation == ProjectionAdditionOperation::AddSelectionToView && request.sourceViewId == request.targetViewId)
        || (request.operation != ProjectionAdditionOperation::AddSelectionToView && request.selectedIds.size() != 1)) {
        addIssue(plan, QStringLiteral("invalid-projection-addition"),
            QObject::tr("The projection addition request is invalid."));
        return plan;
    }

    QSet<EntityId> selected;
    for (EntityId id : request.selectedIds) {
        if (selected.contains(id))
            continue;
        const DocumentElement *element = document.find(id);
        if (!element
            || (request.operation == ProjectionAdditionOperation::AddSelectionToView && !source->isProjected(id))) {
            addIssue(plan, QStringLiteral("invalid-projection-addition"),
                QObject::tr("A selected element is missing or is not projected in the source View."));
            return plan;
        }
        selected.insert(id);
        if (request.operation == ProjectionAdditionOperation::AddNodeToCurrentView && !supportedNode(element->kind())) {
            addIssue(plan, QStringLiteral("invalid-projection-addition"),
                QObject::tr("Only Stock, Variable, Lookup, and Data can be added as nodes."));
            return plan;
        }
        if (request.operation == ProjectionAdditionOperation::ShowFlowInCurrentView && element->kind() != ElementKind::Flow) {
            addIssue(plan, QStringLiteral("invalid-projection-addition"),
                QObject::tr("Show in Current View requires a Flow."));
            return plan;
        }
        if (privateElement(element->kind()))
            plan.privateSources.insert(id);
        if (privateElement(element->kind()) || !target->isProjected(id))
            plan.additions.push_back(id);
    }
    if (plan.additions.isEmpty())
        return plan;

    const LayerData *targetLayer = target->findLayer(request.targetLayerId);
    if (!targetLayer || !targetLayer->visible || targetLayer->locked)
        addIssue(plan, QStringLiteral("invalid-target-layer"),
            QObject::tr("The target View's active Layer must be visible and unlocked."));

    for (EntityId id : plan.additions) {
        const DocumentElement *element = document.find(id);
        if (!element || plan.privateSources.contains(id))
            continue;
        QVector<EntityId> endpoints;
        const bool flow = element->kind() == ElementKind::Flow;
        if (flow) {
            const auto *definition = static_cast<const Flow *>(element);
            endpoints = {definition->endpoints().from, definition->endpoints().to};
        } else if (element->kind() == ElementKind::Connector) {
            const auto *definition = static_cast<const Connector *>(element);
            endpoints = {definition->from(), definition->to()};
        }
        if (endpoints.isEmpty())
            continue;
        bool flowNeedsConfirmation = false;
        for (EntityId endpoint : endpoints) {
            const DocumentElement *definition = document.find(endpoint);
            if (!definition) {
                addIssue(plan, QStringLiteral("missing-projection-endpoint"),
                    QObject::tr("A relation endpoint no longer exists."));
                continue;
            }
            const bool cloud = definition->kind() == ElementKind::Cloud;
            if (cloud && target->isProjected(endpoint))
                continue;
            if (!cloud && target->isProjected(endpoint)) {
                if (!visibleProjection(*target, endpoint))
                    addIssue(plan, QStringLiteral("hidden-projection-endpoint"),
                        QObject::tr("A required endpoint is on a hidden Layer in the target View."));
                continue;
            }
            if (selected.contains(endpoint))
                continue;
            if (!cloud) {
                addIssue(plan, QStringLiteral("missing-projection-endpoint"),
                    QObject::tr("Select the required non-Cloud endpoint or add it to the target View first."));
                continue;
            }
            plan.automaticClouds.insert(endpoint);
            flowNeedsConfirmation = true;
        }
        if (flow && flowNeedsConfirmation) {
            for (EntityId endpoint : endpoints) {
                const DocumentElement *definition = document.find(endpoint);
                if (definition && definition->kind() != ElementKind::Cloud && selected.contains(endpoint))
                    plan.confirmationRequired = true;
            }
        }
    }
    for (EntityId cloud : plan.automaticClouds) {
        if (!plan.additions.contains(cloud))
            plan.additions.push_back(cloud);
    }
    if (!plan.issues.isEmpty())
        reject(plan);
    return plan;
}
