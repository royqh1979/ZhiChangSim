#include <core/SimulationAssertions.h>

namespace qds::core {

ConditionalAssertion::ConditionalAssertion(QString displayName, QString nameKey, bool enabled,
    Formula precondition, std::vector<Formula> consequences)
    : m_displayName(std::move(displayName))
    , m_nameKey(std::move(nameKey))
    , m_enabled(enabled)
    , m_precondition(std::move(precondition))
    , m_consequences(std::move(consequences))
{
}

ConditionalAssertionData ConditionalAssertion::data() const
{
    ConditionalAssertionData result;
    result.displayName = m_displayName;
    result.enabled = m_enabled;
    result.precondition = m_precondition.source();
    for (const Formula &consequence : m_consequences)
        result.consequences.push_back(consequence.source());
    return result;
}

} // namespace qds::core
