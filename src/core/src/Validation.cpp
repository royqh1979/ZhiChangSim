#include <core/Validation.h>
#include <core/formula/Analysis.h>
#include <core/simulation/Simulation.h>

namespace qds::core {

QVector<ModelIssue> validateDocument(const Document &document)
{
    QVector<ModelIssue> issues = analyzeDocument(document).issues();
    issues.append(validateSimulationAssertions(document));
    return issues;
}

} // namespace qds::core
