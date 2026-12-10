#pragma once

#include <core/simulation/Simulation.h>

#include <QByteArray>
#include <QString>
#include <QVector>

#include <optional>

namespace qds::io {

struct RunFileDiscovery {
    QString filePath;
    QString suggestedName;
    QByteArray contentHash;
    QString diagnostic;
};

class RunFile
{
public:
    static QString encodedFileName(const QString &runName);
    static std::optional<QString> decodedRunName(const QString &fileName);
    static bool write(const QString &fileName, const core::SimulationRun &run, QString *errorMessage = nullptr);
    static std::optional<core::SimulationRun> read(const QString &fileName, QString *errorMessage = nullptr);
    static QVector<RunFileDiscovery> scan(const QString &directory, QString *errorMessage = nullptr);
};

} // namespace qds::io
