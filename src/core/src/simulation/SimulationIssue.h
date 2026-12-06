#pragma once

#include <core/Validation.h>

namespace qds::core {

struct SimulationIssue {
    EntityId entityId = 0;
    IssueSeverity severity = IssueSeverity::Error;
    QString message;
    QString code;
    SourceSpan span;
    QString symbolName;
};

} // namespace qds::core
