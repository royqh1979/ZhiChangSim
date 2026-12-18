#include <AiToolRegistry.h>

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QTextStream>

using namespace qds::ai;

int main(int argc, char **argv)
{
    const int repetitions = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 1000;
    if (repetitions <= 0)
        return 2;
    QElapsedTimer timer;
    timer.start();
    AiToolRegistry registry;
    const qint64 indexNs = timer.nsecsElapsed();
    if (!registry.isValid()) {
        QTextStream(stderr) << registry.errorString() << '\n';
        return 3;
    }
    const int initialReads = registry.resourceReadCount();
    const int toolCount = registry.tools().size();
    quint64 checksum = 0;
    qint64 serializedBytes = 0;
    timer.restart();
    for (int index = 0; index < repetitions; ++index) {
        const QJsonArray tools = registry.tools();
        checksum += tools.size();
        const QByteArray json = QJsonDocument(tools).toJson(QJsonDocument::Compact);
        serializedBytes += json.size();
        checksum += json.size();
    }
    const qint64 catalogNs = timer.nsecsElapsed();
    if (registry.resourceReadCount() != initialReads)
        return 4;
    QTextStream out(stdout);
    out << "phase,count,total_ms,per_call_us,checksum,tools,resource_reads,json_bytes\n";
    out << "index,1," << indexNs / 1.0e6 << ',' << indexNs / 1000.0 << ",0," << toolCount << ','
        << initialReads << ",0\n";
    out << "catalog_serialize," << repetitions << ',' << catalogNs / 1.0e6 << ','
        << catalogNs / 1000.0 / repetitions << ',' << checksum << ',' << toolCount << ','
        << registry.resourceReadCount() << ',' << serializedBytes / repetitions << '\n';
    return 0;
}
