#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace qds::ai {

struct AiHelpResult {
    QJsonObject data;

    bool succeeded() const { return !data.contains(QStringLiteral("error")); }
};

class AiHelpLibrary
{
public:
    explicit AiHelpLibrary(int pageCharacterLimit = 12000);

    AiHelpResult listTopics(const QJsonObject &arguments) const;
    AiHelpResult getHelp(const QJsonObject &arguments) const;

    bool isValid() const { return m_valid; }
    const QString &errorString() const { return m_errorString; }
    int topicCount() const { return m_topics.size(); }
    int markdownReadCount() const { return m_markdownReadCount; }
    int contentCharacterCount() const { return m_contentCharacterCount; }
    int retainedByteEstimate() const { return m_contentCharacterCount * static_cast<int>(sizeof(QChar)); }
    QString concatenatedContent(const QString &language) const;

private:
    struct Page {
        int startBlock = 0;
        QString content;
    };
    struct LocalizedTopic {
        QString title;
        QString summary;
        QStringList keywords;
        QString content;
        QString searchText;
        QVector<Page> pages;
    };
    struct Topic {
        QString id;
        QStringList relatedTools;
        QStringList relatedExamples;
        QHash<QString, LocalizedTopic> languages;
    };

    bool load();
    bool readLocalizedTopic(const QJsonObject &topic, const QString &language, LocalizedTopic *target);
    AiHelpResult invalidArguments(const QString &message) const;
    AiHelpResult error(const QString &code, const QString &message) const;
    QJsonObject commonFields() const;
    QString makeCursor(const QString &topicId, const QString &language, int block) const;
    bool cursorBlock(const QString &cursor, const QString &topicId, const QString &language, int *block) const;

    QVector<Topic> m_topics;
    QHash<QString, int> m_topicIndexes;
    bool m_valid = false;
    QString m_errorString;
    int m_markdownReadCount = 0;
    int m_contentCharacterCount = 0;
    int m_pageCharacterLimit = 12000;
};

} // namespace qds::ai
