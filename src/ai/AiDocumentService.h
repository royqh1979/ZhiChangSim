#pragma once

#include "AiHelpLibrary.h"

#include <DocumentEditor.h>
#include <RunCoordinator.h>
#include <core/experiment/Distribution.h>

#include <QHash>
#include <QJsonObject>
#include <QString>

#include <memory>

namespace qds::ai {

struct AiToolResult {
    QJsonObject data;

    bool succeeded() const { return !data.contains(QStringLiteral("error")); }
};

class AiDocumentService
{
public:
    explicit AiDocumentService(QString workspaceRoot);

    AiToolResult call(const QString &name, const QJsonObject &arguments);
    bool cancelRun(const QString &documentId);
    const QString &workspaceRoot() const { return m_workspaceRoot; }

private:
    struct Cursor {
        QString kind;
        int offset = 0;
    };
    struct StoredRun {
        QString id;
        std::shared_ptr<const qds::core::SimulationRun> run;
        std::shared_ptr<const qds::analysis::RunRequest> request;
    };
    struct StoredExperiment {
        QString id;
        std::shared_ptr<const qds::core::ExperimentResult> result;
        qds::core::ExperimentSpec spec;
        qds::core::DistributionResult distribution;
        quint64 definitionRevision = 0;
    };
    struct StoredSensitivity {
        QString id;
        std::shared_ptr<const qds::core::SensitivityResult> result;
        quint64 definitionRevision = 0;
    };
    struct Session {
        std::unique_ptr<DocumentEditor> editor;
        std::unique_ptr<qds::analysis::RunCoordinator> coordinator;
        QHash<QString, Cursor> cursors;
        QHash<QString, StoredRun> runs;
        QHash<QString, StoredExperiment> experiments;
        QHash<QString, StoredSensitivity> sensitivities;
    };

    AiToolResult listHelpTopics(const QJsonObject &arguments);
    AiToolResult getHelp(const QJsonObject &arguments);
    AiToolResult createDocument();
    AiToolResult openDocument(const QJsonObject &arguments);
    AiToolResult describeDocument(const QJsonObject &arguments);
    AiToolResult listElements(const QJsonObject &arguments);
    AiToolResult getElement(const QJsonObject &arguments);
    AiToolResult editDocument(const QJsonObject &arguments);
    AiToolResult validateDocument(const QJsonObject &arguments);
    AiToolResult saveDocument(const QJsonObject &arguments);
    AiToolResult closeDocument(const QJsonObject &arguments);
    AiToolResult runSimulation(const QJsonObject &arguments);
    AiToolResult listRuns(const QJsonObject &arguments);
    AiToolResult describeRun(const QJsonObject &arguments);
    AiToolResult getRunSeries(const QJsonObject &arguments);
    AiToolResult deleteRun(const QJsonObject &arguments);
    AiToolResult runMonteCarlo(const QJsonObject &arguments);
    AiToolResult describeMonteCarlo(const QJsonObject &arguments);
    AiToolResult getMonteCarloCases(const QJsonObject &arguments);
    AiToolResult deleteMonteCarlo(const QJsonObject &arguments);
    AiToolResult runSensitivity(const QJsonObject &arguments);
    AiToolResult describeSensitivity(const QJsonObject &arguments);
    AiToolResult deleteSensitivity(const QJsonObject &arguments);
    AiToolResult analyzeCauses(const QJsonObject &arguments);
    AiToolResult analyzeCausalChain(const QJsonObject &arguments);
    AiToolResult analyzeLoops(const QJsonObject &arguments);
    AiToolResult checkUnits(const QJsonObject &arguments);
    AiToolResult renderModelImage(const QJsonObject &arguments);

    Session *session(const QJsonObject &arguments, AiToolResult *error) const;
    QString resolvePath(const QString &path, bool mustExist, AiToolResult *error) const;
    QJsonObject summary(const QString &id, const Session &session) const;
    AiToolResult success(QJsonObject data = {},
        const QString &protocolVersion = QStringLiteral("qds.ai-editing/v1")) const;
    AiToolResult failure(const QString &code, const QString &message, QJsonObject details = {}) const;

    QString m_workspaceRoot;
    AiHelpLibrary m_help;
    QHash<QString, std::shared_ptr<Session>> m_sessions;
};

} // namespace qds::ai
