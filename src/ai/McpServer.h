#pragma once

#include "AiDocumentService.h"
#include "AiToolRegistry.h"

#include <QObject>

class QFile;

namespace qds::ai {

class McpServer : public QObject
{
    Q_OBJECT

public:
    explicit McpServer(const QString &workspaceRoot, QObject *parent = nullptr);
    void handleLine(const QByteArray &line);

private:
    enum class Era { Unknown, Legacy, Modern };

    void handleRequest(const QJsonObject &request);
    void writeMessage(const QJsonObject &message);
    void writeResult(const QJsonValue &id, const QJsonObject &result);
    void writeError(const QJsonValue &id, int code, const QString &message);
    QJsonArray tools() const;
    bool isModern(const QJsonObject &request) const;

    AiToolRegistry m_toolRegistry;
    AiDocumentService m_documents;
    Era m_era = Era::Unknown;
    QHash<QString, QString> m_runRequests;
    QSet<QString> m_cancelledRequests;
};

} // namespace qds::ai
