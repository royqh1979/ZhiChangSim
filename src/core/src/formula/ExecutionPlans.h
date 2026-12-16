#pragma once

#include <core/formula/Evaluation.h>

namespace qds::core {

struct CachedValuePlan {
    std::size_t count = 1;
    std::size_t base = 0;
    QVector<QString> dimensions;
    QVector<std::size_t> shape;
    bool shapeLocked = false;
};

class IntegratedStateNode;

struct IntegratedStatePlan {
    EntityId owner = 0;
    const IntegratedStateNode *call = nullptr;
    StateSlot ownerSlot = 0;
    std::size_t count = 1;
    std::size_t base = 0;
    QVector<QString> dimensions;
    QVector<std::size_t> shape;
    bool shapeLocked = false;
};

class DepreciationNode;

struct DepreciationPlan {
    EntityId owner = 0;
    const DepreciationNode *call = nullptr;
    StateSlot ownerSlot = 0;
    std::size_t count = 1;
    QVector<QString> dimensions;
    QVector<std::size_t> shape;
};

struct DepreciationElementState {
    QVector<double> schedule;
    QVector<double> weights;
    QVector<double> assets;
    double fiscalPeriod = 0.0;
    double nextBoundary = 0.0;
    double currentInvestment = 0.0;
    double input = 0.0;
    double assetRate = 0.0;
    bool initialized = false;
};

struct DepreciationState {
    QVector<DepreciationElementState> elements;
};

class IrrNode;

struct IrrPlan {
    EntityId owner = 0;
    const IrrNode *call = nullptr;
    StateSlot ownerSlot = 0;
    std::size_t count = 1;
    QVector<QString> dimensions;
    QVector<std::size_t> shape;
};

struct IrrElementState {
    QVector<double> fiscalCash;
    double fiscalPeriod = 0.0;
    double initialAmount = 0.0;
    double initialTime = 0.0;
    double anchorTime = 0.0;
    double nextBoundary = 0.0;
    double currentCash = 0.0;
    double input = 0.0;
    double output = 0.0;
    bool initialized = false;
    bool outputValid = false;
};

struct IrrState {
    QVector<IrrElementState> elements;
};

class ArrayShiftNode;

struct ArrayShiftPlan {
    EntityId owner = 0;
    EntityId target = 0;
    const ArrayShiftNode *call = nullptr;
    StateSlot ownerSlot = 0;
    StateSlot targetSlot = 0;
    bool targetIntegrated = false;
    std::size_t count = 1;
    std::size_t base = 0;
    QVector<QString> dimensions;
    QVector<std::size_t> shape;
    QVector<QString> targetDimensions;
    QVector<std::size_t> targetShape;
};

class DelayNode;

struct DelayPlan {
    static constexpr int maximumOrder = 64;

    DelayKind kind = DelayKind::Material;
    std::size_t count = 1;
    std::size_t base = 0;
    int order = 1;
    bool initializeOrder = false;
    bool discrete = false;
    bool pipeline = false;
    QVector<QString> dimensions;
    QVector<std::size_t> shape;
    bool shapeLocked = false;
    Value timeArgument = 0.0;
    bool timeArgumentValid = false;
    EntityId owner = 0;
    StateSlot ownerSlot = 0;
    const DelayNode *call = nullptr;
};

class ConveyorStateNode;
class LookupDefinition;
class QueueStateNode;

struct ConveyorStatePlan {
    static constexpr int maximumOrder = 64;

    EntityId owner = 0;
    const ConveyorStateNode *call = nullptr;
    StateSlot ownerSlot = 0;
    std::size_t profileLookup = 0;
    std::size_t count = 1;
    std::size_t base = 0;
    QVector<QString> dimensions;
    QVector<std::size_t> shape;
    Value timeArgument = 0.0;
    bool timeArgumentValid = false;
};

struct QueueStatePlan {
    static constexpr std::size_t maximumAgeBins = 100000;

    EntityId owner = 0;
    const QueueStateNode *call = nullptr;
    StateSlot ownerSlot = 0;
    std::optional<std::size_t> profileLookup;
    std::size_t count = 1;
    std::size_t base = 0;
    QVector<QString> dimensions;
    QVector<std::size_t> shape;
};

struct DelayBatchState {
    double backlog = 0.0;
    double activeAmount = 0.0;
    double completionTime = 0.0;
    double outputAmount = 0.0;
};

struct DataLayout {
    EntityId owner = 0;
    StateSlot ownerSlot = 0;
    QString nameKey;
    QVector<QString> dimensions;
    QVector<std::size_t> shape;
    DataInterpolationMode interpolationMode = DataInterpolationMode::Interpolate;
};

} // namespace qds::core
