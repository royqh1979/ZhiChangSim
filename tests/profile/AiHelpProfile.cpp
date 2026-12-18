#include <AiHelpLibrary.h>

#include <QElapsedTimer>
#include <QJsonArray>
#include <QTextStream>

using namespace qds::ai;

int main(int argc, char **argv)
{
    const int repetitions = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 1000;
    if (repetitions <= 0)
        return 2;
    QElapsedTimer timer;
    timer.start();
    AiHelpLibrary library;
    const qint64 indexNs = timer.nsecsElapsed();
    if (!library.isValid()) {
        QTextStream(stderr) << library.errorString() << '\n';
        return 3;
    }
    const int initialReads = library.markdownReadCount();
    const int topicCount = library.topicCount();
    const int contentCharacters = library.contentCharacterCount();
    const int retainedBytes = library.retainedByteEstimate();
    const QStringList queries {QStringLiteral("random uniform"), QStringLiteral("stock"),
        QStringLiteral("monte carlo"), QStringLiteral("causal"), QStringLiteral("array")};
    quint64 checksum = 0;
    timer.restart();
    for (int index = 0; index < repetitions; ++index) {
        const QString language = index % 5 == 2 ? QStringLiteral("zh-CN") : QStringLiteral("en");
        const AiHelpResult result = library.listTopics({{QStringLiteral("language"), language},
            {QStringLiteral("query"), queries[index % queries.size()]}});
        if (!result.succeeded())
            return 4;
        checksum += result.data.value(QStringLiteral("items")).toArray().size();
        checksum += result.data.value(QStringLiteral("total")).toInt();
    }
    const qint64 queryNs = timer.nsecsElapsed();
    if (library.markdownReadCount() != initialReads)
        return 5;

    timer.restart();
    AiHelpLibrary pagedLibrary(2500);
    const qint64 smallPageIndexNs = timer.nsecsElapsed();
    if (!pagedLibrary.isValid())
        return 6;
    int pageReads = 0;
    int maximumPageCharacters = 0;
    timer.restart();
    for (int index = 0; index < repetitions; ++index) {
        AiHelpResult page = pagedLibrary.getHelp({{QStringLiteral("topicId"), QStringLiteral("functions.random")}});
        while (page.succeeded()) {
            const QString content = page.data.value(QStringLiteral("content")).toString();
            checksum += content.size();
            maximumPageCharacters = qMax(maximumPageCharacters, content.size());
            ++pageReads;
            if (page.data.value(QStringLiteral("nextCursor")).isNull())
                break;
            page = pagedLibrary.getHelp({{QStringLiteral("topicId"), QStringLiteral("functions.random")},
                {QStringLiteral("cursor"), page.data.value(QStringLiteral("nextCursor"))}});
        }
        if (!page.succeeded())
            return 7;
    }
    const qint64 pageNs = timer.nsecsElapsed();
    if (pagedLibrary.markdownReadCount() != initialReads)
        return 8;

    QTextStream out(stdout);
    out << "phase,count,total_ms,per_call_us,checksum,topics,markdown_reads,content_chars,retained_bytes,max_page_chars\n";
    out << "index,1," << indexNs / 1.0e6 << ',' << indexNs / 1000.0 << ",0," << topicCount << ','
        << initialReads << ',' << contentCharacters << ',' << retainedBytes << ",0\n";
    out << "query," << repetitions << ',' << queryNs / 1.0e6 << ',' << queryNs / 1000.0 / repetitions << ','
        << checksum << ',' << topicCount << ',' << library.markdownReadCount() << ',' << contentCharacters << ','
        << retainedBytes << ",0\n";
    out << "small_page_index,1," << smallPageIndexNs / 1.0e6 << ',' << smallPageIndexNs / 1000.0 << ",0,"
        << topicCount << ',' << pagedLibrary.markdownReadCount() << ',' << contentCharacters << ','
        << retainedBytes << ",2500\n";
    out << "paginated_get," << pageReads << ',' << pageNs / 1.0e6 << ',' << pageNs / 1000.0 / pageReads << ','
        << checksum << ',' << topicCount << ',' << pagedLibrary.markdownReadCount() << ',' << contentCharacters << ','
        << retainedBytes << ',' << maximumPageCharacters << '\n';
    return 0;
}
