#pragma once

#include <DocumentEditor.h>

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
    const QString &workspaceRoot() const { return m_workspaceRoot; }

private:
    struct Cursor {
        QString kind;
        int offset = 0;
    };
    struct Session {
        std::unique_ptr<DocumentEditor> editor;
        QHash<QString, Cursor> cursors;
    };

    AiToolResult createDocument();
    AiToolResult openDocument(const QJsonObject &arguments);
    AiToolResult describeDocument(const QJsonObject &arguments);
    AiToolResult listElements(const QJsonObject &arguments);
    AiToolResult getElement(const QJsonObject &arguments);
    AiToolResult editDocument(const QJsonObject &arguments);
    AiToolResult validateDocument(const QJsonObject &arguments);
    AiToolResult saveDocument(const QJsonObject &arguments);
    AiToolResult closeDocument(const QJsonObject &arguments);

    Session *session(const QJsonObject &arguments, AiToolResult *error) const;
    QString resolvePath(const QString &path, bool mustExist, AiToolResult *error) const;
    QJsonObject summary(const QString &id, const Session &session) const;
    AiToolResult success(QJsonObject data = {}) const;
    AiToolResult failure(const QString &code, const QString &message, QJsonObject details = {}) const;

    QString m_workspaceRoot;
    QHash<QString, std::shared_ptr<Session>> m_sessions;
};

} // namespace qds::ai
