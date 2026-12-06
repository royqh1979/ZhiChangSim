#pragma once

#include <QString>
#include <QtGlobal>

namespace qds::core {

enum class IntegrationMethod {
    Euler,
    RungeKutta4
};

class SimulationSettings
{
public:
    SimulationSettings() = default;
    SimulationSettings(double initialTime, double finalTime, double timeStep, double savePeriod,
        IntegrationMethod integrationMethod = IntegrationMethod::Euler, QString timeUnit = {},
        bool savePerTimeStep = false);

    double initialTime() const { return m_initialTime; }
    double finalTime() const { return m_finalTime; }
    double timeStep() const { return m_timeStep; }
    double savePeriod() const { return m_savePeriod; }
    IntegrationMethod integrationMethod() const { return m_integrationMethod; }
    const QString &timeUnit() const { return m_timeUnit; }
    bool savePerTimeStep() const { return m_savePerTimeStep; }

    bool isValid() const;
    bool operator==(const SimulationSettings &other) const;
    bool operator!=(const SimulationSettings &other) const { return !(*this == other); }

private:
    double m_initialTime = 0.0;
    double m_finalTime = 100.0;
    double m_timeStep = 0.25;
    double m_savePeriod = 0.25;
    IntegrationMethod m_integrationMethod = IntegrationMethod::Euler;
    QString m_timeUnit;
    bool m_savePerTimeStep = false;
};

} // namespace qds::core
