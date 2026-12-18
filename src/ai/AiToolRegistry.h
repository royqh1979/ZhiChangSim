#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QStringList>

namespace qds::ai {

class AiToolRegistry
{
public:
    AiToolRegistry();

    const QJsonArray &tools() const { return m_tools; }
    QStringList toolNames() const;
    bool isValid() const { return m_valid; }
    const QString &errorString() const { return m_errorString; }
    int resourceReadCount() const { return m_resourceReadCount; }

private:
    bool load();
    bool loadSchemas(const QString &path, QJsonObject *input, QJsonObject *output);
    bool attachDefinitions(QJsonObject *schema);
    bool collectDefinitions(const QJsonValue &value, const QJsonObject &available,
        QJsonObject *used, QSet<QString> *visiting);

    QJsonArray m_tools;
    QJsonObject m_commonDefinitions;
    bool m_valid = false;
    QString m_errorString;
    int m_resourceReadCount = 0;
};

} // namespace qds::ai
