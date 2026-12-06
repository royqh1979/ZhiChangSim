#include <core/SimulationSettings.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace qds::core {
namespace {

constexpr double maximumStepCount = 10000000.0;
constexpr double maximumSavedPointCount = 10000000.0;

bool nearInteger(double value)
{
    return std::abs(value - std::round(value))
        <= std::numeric_limits<double>::epsilon() * std::max(1.0, std::abs(value)) * 8.0;
}

} // namespace

SimulationSettings::SimulationSettings(double initialTime, double finalTime, double timeStep, double savePeriod,
    IntegrationMethod integrationMethod, QString timeUnit, bool savePerTimeStep)
    : m_initialTime(initialTime)
    , m_finalTime(finalTime)
    , m_timeStep(timeStep)
    , m_savePeriod(savePeriod)
    , m_integrationMethod(integrationMethod)
    , m_timeUnit(std::move(timeUnit))
    , m_savePerTimeStep(savePerTimeStep)
{
}

bool SimulationSettings::isValid() const
{
    if (!std::isfinite(m_initialTime) || !std::isfinite(m_finalTime) || !std::isfinite(m_timeStep)
        || !std::isfinite(m_savePeriod) || m_finalTime < m_initialTime || m_timeStep <= 0.0
        || m_savePeriod < m_timeStep) {
        return false;
    }
    if (m_integrationMethod != IntegrationMethod::Euler && m_integrationMethod != IntegrationMethod::RungeKutta4)
        return false;
    if (m_savePerTimeStep && m_savePeriod != m_timeStep)
        return false;
    const double saveRatio = m_savePeriod / m_timeStep;
    if (!std::isfinite(saveRatio) || !nearInteger(saveRatio))
        return false;
    const double stepCount = (m_finalTime - m_initialTime) / m_timeStep;
    const double savedPointCount = (m_finalTime - m_initialTime) / m_savePeriod;
    return std::isfinite(stepCount) && std::isfinite(savedPointCount)
        && stepCount <= maximumStepCount && savedPointCount <= maximumSavedPointCount;
}

bool SimulationSettings::operator==(const SimulationSettings &other) const
{
    return m_initialTime == other.m_initialTime && m_finalTime == other.m_finalTime && m_timeStep == other.m_timeStep
        && m_savePeriod == other.m_savePeriod && m_integrationMethod == other.m_integrationMethod
        && m_timeUnit == other.m_timeUnit && m_savePerTimeStep == other.m_savePerTimeStep;
}

} // namespace qds::core
