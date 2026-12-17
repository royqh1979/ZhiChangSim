#pragma once

#include <core/Document.h>
#include <core/Validation.h>

#include <QSet>
#include <QVector>

enum class ProjectionAdditionOperation {
    AddSelectionToView,
    AddNodeToCurrentView,
    ShowFlowInCurrentView
};

struct ProjectionAdditionRequest {
    ProjectionAdditionOperation operation = ProjectionAdditionOperation::AddSelectionToView;
    qds::core::ViewId sourceViewId = 0;
    qds::core::ViewId targetViewId = 0;
    qds::core::LayerId targetLayerId = 0;
    QVector<qds::core::EntityId> selectedIds;
};

struct ProjectionAdditionPlan {
    QVector<qds::core::EntityId> additions;
    QSet<qds::core::EntityId> automaticClouds;
    QSet<qds::core::EntityId> privateSources;
    QVector<qds::core::ModelIssue> issues;
    bool confirmationRequired = false;

    bool hasChanges() const { return !additions.isEmpty(); }
};

ProjectionAdditionPlan buildProjectionAdditionPlan(const qds::core::Document &document,
    const ProjectionAdditionRequest &request);
