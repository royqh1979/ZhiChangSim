#include <io/ExperimentExport.h>

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

using namespace qds::core;

namespace qds::io {
namespace {

void setError(QString *errorMessage, const QString &message)
{
    if (errorMessage)
        *errorMessage = message;
}

QString number(double value)
{
    return QString::number(value, 'g', 17);
}

QString statusName(SimulationRunStatus status)
{
    switch (status) {
    case SimulationRunStatus::Completed: return QStringLiteral("completed");
    case SimulationRunStatus::Cancelled: return QStringLiteral("cancelled");
    case SimulationRunStatus::Failed: return QStringLiteral("failed");
    }
    return QStringLiteral("failed");
}

QByteArray csvField(const QString &value)
{
    if (!value.contains(QChar(',')) && !value.contains(QChar('"')) && !value.contains(QChar('\n'))
        && !value.contains(QChar('\r')))
        return value.toUtf8();
    QString escaped = value;
    escaped.replace(QStringLiteral("\""), QStringLiteral("\"\""));
    return QByteArray("\"") + escaped.toUtf8() + QByteArray("\"");
}

class CsvFile
{
public:
    bool open(const QString &path, QString *errorMessage)
    {
        m_file.setFileName(path);
        if (m_file.open(QIODevice::WriteOnly))
            return true;
        setError(errorMessage, QStringLiteral("Could not open %1: %2").arg(path, m_file.errorString()));
        return false;
    }

    bool writeRow(const QStringList &fields, QString *errorMessage)
    {
        QByteArray row;
        for (int index = 0; index < fields.size(); ++index) {
            if (index > 0)
                row.append(',');
            row.append(csvField(fields[index]));
        }
        row.append("\r\n");
        if (m_file.write(row) == row.size())
            return true;
        setError(errorMessage, QStringLiteral("Could not write %1: %2").arg(m_file.fileName(), m_file.errorString()));
        return false;
    }

    bool commit(QString *errorMessage)
    {
        if (m_file.commit())
            return true;
        setError(errorMessage, QStringLiteral("Could not save %1: %2").arg(m_file.fileName(), m_file.errorString()));
        return false;
    }

private:
    QSaveFile m_file;
};

bool writeCases(const QString &path, const ExperimentSpec &spec, const ExperimentResult &result,
    QString *errorMessage)
{
    CsvFile file;
    if (!file.open(path, errorMessage))
        return false;
    QStringList headers {QStringLiteral("case_index"), QStringLiteral("status"), QStringLiteral("case_run_seed")};
    for (const ExperimentParameter &parameter : spec.parameters)
        headers.push_back(QStringLiteral("parameter:") + parameter.nameKey);
    for (const ExperimentLookupParameter &parameter : spec.lookupParameters) {
        headers.push_back(QStringLiteral("lookup:") + parameter.nameKey);
        headers.push_back(QStringLiteral("lookup-name:") + parameter.nameKey);
    }
    for (const QString &target : spec.targets)
        headers.push_back(QStringLiteral("target:") + target);
    if (!file.writeRow(headers, errorMessage))
        return false;
    for (const ExperimentCase &item : result.cases) {
        QStringList row {QString::number(item.caseIndex), statusName(item.status), QString::number(item.caseRunSeed)};
        for (const ExperimentParameter &parameter : spec.parameters)
            row.push_back(number(item.values.value(parameter.nameKey)));
        for (const ExperimentLookupParameter &parameter : spec.lookupParameters) {
            const SimulationRunLookupChoice *selected = nullptr;
            for (const SimulationRunLookupChoice &choice : item.lookupChoices) {
                if (choice.lookupNameKey == parameter.nameKey)
                    selected = &choice;
            }
            row.push_back(selected ? selected->choiceKey : QString());
            row.push_back(selected ? selected->choiceDisplayName : QString());
        }
        for (const QString &target : spec.targets) {
            row.push_back(item.status == SimulationRunStatus::Completed && item.summaries.contains(target)
                ? number(item.summaries.value(target).finalValue) : QString());
        }
        if (!file.writeRow(row, errorMessage))
            return false;
    }
    return file.commit(errorMessage);
}

bool writeSummary(const QString &path, const DistributionResult &distribution, QString *errorMessage)
{
    CsvFile file;
    if (!file.open(path, errorMessage))
        return false;
    if (!file.writeRow({QStringLiteral("target"), QStringLiteral("display_name"), QStringLiteral("unit"),
            QStringLiteral("count"), QStringLiteral("mean"), QStringLiteral("standard_deviation"),
            QStringLiteral("standard_error"), QStringLiteral("minimum"), QStringLiteral("p05"),
            QStringLiteral("p25"), QStringLiteral("p50"), QStringLiteral("p75"), QStringLiteral("p95"),
            QStringLiteral("maximum")}, errorMessage))
        return false;
    for (const TargetDistribution &target : distribution.targets) {
        const DistributionStatistics &stats = target.finalStatistics;
        if (!file.writeRow({target.nameKey, target.displayName, target.unit, QString::number(stats.count),
                number(stats.mean), number(stats.standardDeviation), number(stats.standardError),
                number(stats.minimum), number(stats.p05), number(stats.p25), number(stats.p50),
                number(stats.p75), number(stats.p95), number(stats.maximum)}, errorMessage))
            return false;
    }
    return file.commit(errorMessage);
}

bool writeTimeBands(const QString &path, const DistributionResult &distribution, QString *errorMessage)
{
    CsvFile file;
    if (!file.open(path, errorMessage))
        return false;
    if (!file.writeRow({QStringLiteral("target"), QStringLiteral("time"), QStringLiteral("count"),
            QStringLiteral("mean"), QStringLiteral("p05"), QStringLiteral("p25"), QStringLiteral("p50"),
            QStringLiteral("p75"), QStringLiteral("p95")}, errorMessage))
        return false;
    for (const TargetDistribution &target : distribution.targets) {
        for (const DistributionTimePoint &point : target.timePoints) {
            if (!file.writeRow({target.nameKey, number(point.time), QString::number(point.count),
                    number(point.mean), number(point.p05), number(point.p25), number(point.p50),
                    number(point.p75), number(point.p95)}, errorMessage))
                return false;
        }
    }
    return file.commit(errorMessage);
}

} // namespace

bool exportMonteCarloCsv(const QString &fileName, const ExperimentSpec &spec, const ExperimentResult &result,
    const DistributionResult &distribution, QString *errorMessage)
{
    if (result.cases.isEmpty()) {
        setError(errorMessage, QStringLiteral("No Monte Carlo cases to export."));
        return false;
    }
    const QFileInfo selected(fileName);
    const QString baseName = selected.suffix().compare(QStringLiteral("csv"), Qt::CaseInsensitive) == 0
        ? selected.completeBaseName() : selected.fileName();
    if (baseName.isEmpty()) {
        setError(errorMessage, QStringLiteral("The export file name is empty."));
        return false;
    }
    const QString base = selected.absoluteDir().filePath(baseName);
    return writeCases(base + QStringLiteral("-cases.csv"), spec, result, errorMessage)
        && writeSummary(base + QStringLiteral("-summary.csv"), distribution, errorMessage)
        && writeTimeBands(base + QStringLiteral("-time-bands.csv"), distribution, errorMessage);
}

} // namespace qds::io
