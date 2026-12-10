#include <core/UnitAnalysis.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTextStream>

using namespace qds::core;

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    const int iterations = argc > 1 ? qMax(1, QString::fromLocal8Bit(argv[1]).toInt()) : 100;
    Document document;
    document.setSimulationSettings({0.0, 100.0, 1.0, 1.0, IntegrationMethod::Euler, "Month"});
    for (int index = 0; index < 500; ++index) {
        const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.setUnit(id, "kg*m/s^2");
        if (index == 0)
            document.setEquation(id, "1");
        else
            document.setEquation(id, QStringLiteral("Variable%1 * 2 + DELAY(Variable%1,TIME STEP,0)").arg(index));
    }

    QElapsedTimer timer;
    timer.start();
    quint64 issueChecksum = 0;
    for (int index = 0; index < iterations; ++index)
        issueChecksum += validateUnits(document).size();
    const qint64 elapsed = timer.nsecsElapsed();
    QTextStream output(stdout);
    output << "operation,count,total_ms,per_operation_us,variables,issue_checksum\n";
    output << "validate_units," << iterations << ',' << QString::number(elapsed / 1e6, 'f', 3) << ','
           << QString::number(elapsed / 1000.0 / iterations, 'f', 3) << ",500," << issueChecksum << '\n';
    return issueChecksum == 0 ? 0 : 2;
}
