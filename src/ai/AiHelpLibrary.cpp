#include "AiHelpLibrary.h"

#include <AppVersion.h>

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#include <algorithm>

namespace {

constexpr int maximumSnippetCharacters = 240;
const QString protocolVersion = QStringLiteral("qds.ai-help/v1");
const QString helpVersion = QStringLiteral(QDS_APPLICATION_VERSION);

QString readUtf8File(const QString &path, bool *ok)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *ok = false;
        return {};
    }
    const QByteArray bytes = file.readAll();
    *ok = !bytes.isEmpty();
    return QString::fromUtf8(bytes);
}

QStringList stringList(const QJsonValue &value)
{
    QStringList result;
    for (const QJsonValue &item : value.toArray())
        result.push_back(item.toString());
    return result;
}

QString safeLeft(const QString &text, int length)
{
    if (text.size() <= length)
        return text;
    int adjusted = length;
    if (adjusted > 0 && adjusted < text.size() && text.at(adjusted - 1).isHighSurrogate())
        --adjusted;
    return text.left(adjusted);
}

struct PendingPage {
    int startBlock = 0;
    QString content;
};

QVector<PendingPage> makePages(const QString &content, int pageCharacterLimit, bool *ok)
{
    QVector<PendingPage> result;
    QVector<QString> blocks;
    const QStringList lines = content.split(QLatin1Char('\n'));
    QString block;
    bool fenced = false;
    for (const QString &line : lines) {
        if (!block.isEmpty())
            block += QLatin1Char('\n');
        block += line;
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QStringLiteral("```")))
            fenced = !fenced;
        if (!fenced && trimmed.isEmpty()) {
            const QString cleaned = block.trimmed();
            if (!cleaned.isEmpty())
                blocks.push_back(cleaned);
            block.clear();
        }
    }
    const QString cleaned = block.trimmed();
    if (!cleaned.isEmpty())
        blocks.push_back(cleaned);
    QString page;
    int startBlock = 0;
    for (int index = 0; index < blocks.size(); ++index) {
        if (blocks[index].size() > pageCharacterLimit) {
            *ok = false;
            return {};
        }
        const int separator = page.isEmpty() ? 0 : 2;
        if (!page.isEmpty() && page.size() + separator + blocks[index].size() > pageCharacterLimit) {
            result.push_back({startBlock, page});
            page.clear();
            startBlock = index;
        }
        if (!page.isEmpty())
            page += QStringLiteral("\n\n");
        page += blocks[index];
    }
    if (!page.isEmpty())
        result.push_back({startBlock, page});
    *ok = !result.isEmpty();
    return result;
}

} // namespace

void initializeHelpResources()
{
    Q_INIT_RESOURCE(ai_help);
}

namespace qds::ai {

AiHelpLibrary::AiHelpLibrary(int pageCharacterLimit)
    : m_pageCharacterLimit(pageCharacterLimit)
{
    initializeHelpResources();
    if (pageCharacterLimit < 1 || pageCharacterLimit > 12000) {
        m_errorString = QStringLiteral("AI Help page size must be from 1 to 12000 characters.");
        return;
    }
    m_valid = load();
}

QJsonObject AiHelpLibrary::commonFields() const
{
    return {{QStringLiteral("protocolVersion"), protocolVersion},
        {QStringLiteral("helpVersion"), helpVersion}};
}

AiHelpResult AiHelpLibrary::error(const QString &code, const QString &message) const
{
    QJsonObject result = commonFields();
    result.insert(QStringLiteral("error"), QJsonObject {{QStringLiteral("code"), code},
        {QStringLiteral("message"), message}, {QStringLiteral("details"), QJsonObject {}},
        {QStringLiteral("retryable"), code == QStringLiteral("stale_cursor")}});
    return {result};
}

AiHelpResult AiHelpLibrary::invalidArguments(const QString &message) const
{
    return error(QStringLiteral("invalid_arguments"), message);
}

bool AiHelpLibrary::readLocalizedTopic(const QJsonObject &topic, const QString &language,
    LocalizedTopic *target)
{
    const QJsonObject localized = topic.value(language).toObject();
    const QString path = localized.value(QStringLiteral("path")).toString();
    bool ok = false;
    target->content = readUtf8File(QStringLiteral(":/ai-help/") + path, &ok);
    if (!ok) {
        m_errorString = QStringLiteral("Missing AI Help topic: %1").arg(path);
        return false;
    }
    ++m_markdownReadCount;
    m_contentCharacterCount += target->content.size();
    target->title = localized.value(QStringLiteral("title")).toString();
    target->summary = localized.value(QStringLiteral("summary")).toString();
    target->keywords = stringList(localized.value(QStringLiteral("keywords")));
    if (target->title.isEmpty() || target->summary.isEmpty() || target->content.trimmed().isEmpty()) {
        m_errorString = QStringLiteral("Empty AI Help topic metadata or content: %1").arg(path);
        return false;
    }
    const QVector<PendingPage> pages = makePages(target->content, m_pageCharacterLimit, &ok);
    if (!ok) {
        m_errorString = QStringLiteral("AI Help topic has an invalid or oversized Markdown block: %1").arg(path);
        return false;
    }
    for (const PendingPage &page : pages)
        target->pages.push_back({page.startBlock, page.content});
    target->searchText = target->title + QLatin1Char('\n') + target->summary + QLatin1Char('\n')
        + target->keywords.join(QLatin1Char('\n')) + QLatin1Char('\n') + target->content;
    return true;
}

bool AiHelpLibrary::load()
{
    bool ok = false;
    const QString index = readUtf8File(QStringLiteral(":/ai-help/topics.json"), &ok);
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(index.toUtf8(), &parseError);
    if (!ok || parseError.error != QJsonParseError::NoError || !document.isObject()) {
        m_errorString = QStringLiteral("The AI Help topic index is unavailable or malformed.");
        return false;
    }
    const QJsonArray topics = document.object().value(QStringLiteral("topics")).toArray();
    if (topics.isEmpty()) {
        m_errorString = QStringLiteral("The AI Help topic index is empty.");
        return false;
    }
    for (const QJsonValue &value : topics) {
        const QJsonObject object = value.toObject();
        Topic topic;
        topic.id = object.value(QStringLiteral("topicId")).toString();
        if (topic.id.isEmpty() || m_topicIndexes.contains(topic.id)) {
            m_errorString = QStringLiteral("AI Help topic IDs must be nonempty and unique.");
            return false;
        }
        topic.relatedTools = stringList(object.value(QStringLiteral("relatedTools")));
        topic.relatedExamples = stringList(object.value(QStringLiteral("relatedExamples")));
        for (const QString &language : {QStringLiteral("en"), QStringLiteral("zh-CN")}) {
            LocalizedTopic localized;
            if (!readLocalizedTopic(object, language, &localized))
                return false;
            topic.languages.insert(language, localized);
        }
        m_topicIndexes.insert(topic.id, m_topics.size());
        m_topics.push_back(topic);
    }
    return true;
}

QString AiHelpLibrary::concatenatedContent(const QString &language) const
{
    QString result;
    for (const Topic &topic : m_topics)
        result += topic.languages.value(language).content + QLatin1Char('\n');
    return result;
}

AiHelpResult AiHelpLibrary::listTopics(const QJsonObject &arguments) const
{
    if (!m_valid)
        return error(QStringLiteral("help_unavailable"), QStringLiteral("AI Help is unavailable."));
    const QJsonValue languageValue = arguments.value(QStringLiteral("language"));
    const QString language = languageValue.isUndefined() ? QStringLiteral("en") : languageValue.toString();
    if (language != QStringLiteral("en") && language != QStringLiteral("zh-CN"))
        return invalidArguments(QStringLiteral("Language must be en or zh-CN."));
    if (!languageValue.isUndefined() && !languageValue.isString())
        return invalidArguments(QStringLiteral("Language must be a string."));
    const QJsonValue queryValue = arguments.value(QStringLiteral("query"));
    if (!queryValue.isUndefined() && !queryValue.isString())
        return invalidArguments(QStringLiteral("Query must be a string."));
    const QString query = queryValue.toString().trimmed();
    int limit = 20;
    const QJsonValue limitValue = arguments.value(QStringLiteral("limit"));
    if (!limitValue.isUndefined()) {
        if (!limitValue.isDouble() || limitValue.toDouble() != limitValue.toInt())
            return invalidArguments(QStringLiteral("Limit must be an integer from 1 to 50."));
        limit = limitValue.toInt();
        if (limit < 1 || limit > 50)
            return invalidArguments(QStringLiteral("Limit must be an integer from 1 to 50."));
    }
    struct Match {
        int topicIndex = 0;
        int score = 0;
        QString snippet;
    };
    QVector<Match> matches;
    const QStringList terms = query.toCaseFolded().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    for (int index = 0; index < m_topics.size(); ++index) {
        const Topic &topic = m_topics[index];
        const LocalizedTopic &localized = topic.languages[language];
        int score = 0;
        bool matched = true;
        for (const QString &term : terms) {
            const QString title = localized.title.toCaseFolded();
            const QString summary = localized.summary.toCaseFolded();
            const QString keywords = localized.keywords.join(QLatin1Char(' ')).toCaseFolded();
            if (!localized.searchText.toCaseFolded().contains(term) && !topic.id.toCaseFolded().contains(term)) {
                matched = false;
                break;
            }
            if (title.contains(term)) score += 100;
            if (keywords.contains(term)) score += 60;
            if (summary.contains(term)) score += 40;
            if (topic.id.toCaseFolded().contains(term)) score += 30;
            if (localized.content.toCaseFolded().contains(term)) score += 10;
        }
        if (!matched)
            continue;
        QString snippet = localized.summary;
        if (!terms.isEmpty()) {
            const QStringList lines = localized.content.split(QLatin1Char('\n'));
            for (const QString &line : lines) {
                if (line.toCaseFolded().contains(terms.first())) {
                    snippet = safeLeft(line.trimmed(), maximumSnippetCharacters);
                    if (line.trimmed().size() > snippet.size())
                        snippet += QChar(0x2026);
                    break;
                }
            }
        }
        matches.push_back({index, score, snippet});
    }
    std::sort(matches.begin(), matches.end(), [this](const Match &left, const Match &right) {
        if (left.score != right.score)
            return left.score > right.score;
        return m_topics[left.topicIndex].id < m_topics[right.topicIndex].id;
    });
    QJsonArray items;
    const int count = std::min(limit, matches.size());
    for (int index = 0; index < count; ++index) {
        const Match &match = matches[index];
        const Topic &topic = m_topics[match.topicIndex];
        const LocalizedTopic &localized = topic.languages[language];
        items.push_back(QJsonObject {{QStringLiteral("topicId"), topic.id},
            {QStringLiteral("title"), localized.title}, {QStringLiteral("summary"), localized.summary},
            {QStringLiteral("snippet"), match.snippet},
            {QStringLiteral("relatedTools"), QJsonArray::fromStringList(topic.relatedTools)},
            {QStringLiteral("relatedExamples"), QJsonArray::fromStringList(topic.relatedExamples)}});
    }
    QJsonObject result = commonFields();
    result.insert(QStringLiteral("items"), items);
    result.insert(QStringLiteral("total"), matches.size());
    return {result};
}

QString AiHelpLibrary::makeCursor(const QString &topicId, const QString &language, int block) const
{
    const QJsonObject payload {{QStringLiteral("helpVersion"), helpVersion},
        {QStringLiteral("topicId"), topicId}, {QStringLiteral("language"), language},
        {QStringLiteral("block"), block}};
    const QByteArray encodedPayload = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    const QByteArray signature = QCryptographicHash::hash(encodedPayload + QByteArrayLiteral("/qds.ai-help/v1"),
        QCryptographicHash::Sha256).toHex();
    const QJsonObject envelope {{QStringLiteral("payload"), payload},
        {QStringLiteral("signature"), QString::fromLatin1(signature)}};
    return QString::fromLatin1(QJsonDocument(envelope).toJson(QJsonDocument::Compact).toBase64(QByteArray::Base64UrlEncoding));
}

bool AiHelpLibrary::cursorBlock(const QString &cursor, const QString &topicId, const QString &language,
    int *block) const
{
    const QJsonDocument document = QJsonDocument::fromJson(QByteArray::fromBase64(cursor.toLatin1(), QByteArray::Base64UrlEncoding));
    const QJsonObject envelope = document.object();
    const QJsonObject payload = envelope.value(QStringLiteral("payload")).toObject();
    const QByteArray encodedPayload = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    const QByteArray expected = QCryptographicHash::hash(encodedPayload + QByteArrayLiteral("/qds.ai-help/v1"),
        QCryptographicHash::Sha256).toHex();
    if (envelope.value(QStringLiteral("signature")).toString().toLatin1() != expected
        || payload.value(QStringLiteral("helpVersion")).toString() != helpVersion
        || payload.value(QStringLiteral("topicId")).toString() != topicId
        || payload.value(QStringLiteral("language")).toString() != language
        || !payload.value(QStringLiteral("block")).isDouble())
        return false;
    *block = payload.value(QStringLiteral("block")).toInt(-1);
    return *block >= 0;
}

AiHelpResult AiHelpLibrary::getHelp(const QJsonObject &arguments) const
{
    if (!m_valid)
        return error(QStringLiteral("help_unavailable"), QStringLiteral("AI Help is unavailable."));
    const QJsonValue languageValue = arguments.value(QStringLiteral("language"));
    const QString language = languageValue.isUndefined() ? QStringLiteral("en") : languageValue.toString();
    if ((language != QStringLiteral("en") && language != QStringLiteral("zh-CN"))
        || (!languageValue.isUndefined() && !languageValue.isString()))
        return invalidArguments(QStringLiteral("Language must be en or zh-CN."));
    const QJsonValue topicValue = arguments.value(QStringLiteral("topicId"));
    if (!topicValue.isString() || topicValue.toString().isEmpty())
        return invalidArguments(QStringLiteral("A topicId string is required."));
    const QString topicId = topicValue.toString();
    const auto found = m_topicIndexes.constFind(topicId);
    if (found == m_topicIndexes.constEnd())
        return error(QStringLiteral("unknown_help_topic"), QStringLiteral("Unknown AI Help topic."));
    const Topic &topic = m_topics[*found];
    const LocalizedTopic &localized = topic.languages[language];
    int block = 0;
    const QJsonValue cursorValue = arguments.value(QStringLiteral("cursor"));
    if (!cursorValue.isUndefined() && !cursorValue.isNull()) {
        if (!cursorValue.isString() || !cursorBlock(cursorValue.toString(), topicId, language, &block))
            return error(QStringLiteral("stale_cursor"), QStringLiteral("The AI Help cursor is invalid or stale."));
    }
    int pageIndex = -1;
    for (int index = 0; index < localized.pages.size(); ++index) {
        if (localized.pages[index].startBlock == block) {
            pageIndex = index;
            break;
        }
    }
    if (pageIndex < 0)
        return error(QStringLiteral("stale_cursor"), QStringLiteral("The AI Help cursor is invalid or stale."));
    QJsonValue nextCursor = QJsonValue::Null;
    if (pageIndex + 1 < localized.pages.size())
        nextCursor = makeCursor(topicId, language, localized.pages[pageIndex + 1].startBlock);
    QJsonObject result = commonFields();
    result.insert(QStringLiteral("topicId"), topicId);
    result.insert(QStringLiteral("language"), language);
    result.insert(QStringLiteral("title"), localized.title);
    result.insert(QStringLiteral("format"), QStringLiteral("markdown"));
    result.insert(QStringLiteral("content"), localized.pages[pageIndex].content);
    result.insert(QStringLiteral("nextCursor"), nextCursor);
    result.insert(QStringLiteral("relatedTools"), QJsonArray::fromStringList(topic.relatedTools));
    result.insert(QStringLiteral("relatedExamples"), QJsonArray::fromStringList(topic.relatedExamples));
    return {result};
}

} // namespace qds::ai
