#include <AiDocumentService.h>

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextStream>

using namespace qds::ai;

namespace {

QJsonObject createVariableEdit(const QString &documentId, int index)
{
    const QJsonObject element {{QStringLiteral("kind"), QStringLiteral("variable")},
        {QStringLiteral("displayName"), QStringLiteral("Rate %1").arg(index)},
        {QStringLiteral("equation"), QString::number(index + 1)}, {QStringLiteral("modelParameter"), true},
        {QStringLiteral("parameterRange"), QJsonObject {{QStringLiteral("minimum"), 0.0},
            {QStringLiteral("maximum"), 10000.0}, {QStringLiteral("step"), 1.0}}}};
    const QJsonObject projection {{QStringLiteral("viewId"), QStringLiteral("1")},
        {QStringLiteral("layerId"), QStringLiteral("1")}, {QStringLiteral("x"), index * 100.0}, {QStringLiteral("y"), 60.0}};
    return {{QStringLiteral("documentId"), documentId}, {QStringLiteral("change"), QJsonObject {
        {QStringLiteral("type"), QStringLiteral("put_element")}, {QStringLiteral("element"), element},
        {QStringLiteral("projections"), QJsonArray {projection}}}}};
}

QJsonObject request(int id, const QString &name, const QJsonObject &arguments)
{
    return {{QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), id},
        {QStringLiteral("method"), QStringLiteral("tools/call")},
        {QStringLiteral("params"), QJsonObject {{QStringLiteral("name"), name}, {QStringLiteral("arguments"), arguments}}}};
}

} // namespace

int main(int argc, char **argv)
{
    const int repetitions = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 100;
    if (repetitions <= 0)
        return 2;
    QTemporaryDir directory;
    if (!directory.isValid())
        return 3;
    AiDocumentService service(directory.path());
    const AiToolResult created = service.call(QStringLiteral("zhichangsim.create_document"), {});
    if (!created.succeeded())
        return 4;
    const QString documentId = created.data.value(QStringLiteral("documentId")).toString();
    QElapsedTimer timer;
    timer.start();
    qint64 editBytes = 0;
    for (int index = 0; index < repetitions; ++index) {
        const QJsonObject arguments = createVariableEdit(documentId, index);
        editBytes += QJsonDocument(arguments).toJson(QJsonDocument::Compact).size();
        if (!service.call(QStringLiteral("zhichangsim.edit_document"), arguments).succeeded())
            return 5;
    }
    const qint64 editNs = timer.nsecsElapsed();
    timer.restart();
    const AiToolResult described = service.call(QStringLiteral("zhichangsim.describe_document"),
        {{QStringLiteral("documentId"), documentId}});
    const qint64 describeNs = timer.nsecsElapsed();
    const qint64 describeBytes = QJsonDocument(described.data).toJson(QJsonDocument::Compact).size();
    timer.restart();
    const AiToolResult validated = service.call(QStringLiteral("zhichangsim.validate_document"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("mode"), QStringLiteral("compile")}});
    const qint64 validateNs = timer.nsecsElapsed();
    if (!validated.succeeded() || !validated.data.value(QStringLiteral("valid")).toBool())
        return 6;
    timer.restart();
    const AiToolResult saved = service.call(QStringLiteral("zhichangsim.save_document"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("path"), QStringLiteral("profile.qds")}});
    const qint64 saveNs = timer.nsecsElapsed();
    if (!saved.succeeded())
        return 7;
    timer.restart();
    AiDocumentService reopened(directory.path());
    const AiToolResult opened = reopened.call(QStringLiteral("zhichangsim.open_document"),
        {{QStringLiteral("path"), QStringLiteral("profile.qds")}});
    const qint64 openNs = timer.nsecsElapsed();
    if (!opened.succeeded())
        return 8;
    QTextStream out(stdout);
    out << "phase,count,total_ms,per_call_us,json_bytes\n";
    out << "service_edit," << repetitions << ',' << editNs / 1.0e6 << ',' << editNs / 1000.0 / repetitions << ',' << editBytes << '\n';
    out << "service_describe,1," << describeNs / 1.0e6 << ',' << describeNs / 1000.0 << ',' << describeBytes << '\n';
    out << "service_compile_validate,1," << validateNs / 1.0e6 << ',' << validateNs / 1000.0 << ",0\n";
    out << "service_save,1," << saveNs / 1.0e6 << ',' << saveNs / 1000.0 << ",0\n";
    out << "service_open,1," << openNs / 1.0e6 << ',' << openNs / 1000.0 << ",0\n";

    QProcess process;
    process.start(QStringLiteral(QDS_AI_EXECUTABLE), {QStringLiteral("--workspace-root"), directory.path()});
    if (!process.waitForStarted())
        return 9;
    timer.restart();
    qint64 frameBytes = 0;
    for (int index = 0; index < repetitions; ++index) {
        const QByteArray frame = QJsonDocument(request(index + 1, QStringLiteral("zhichangsim.create_document"), {}))
            .toJson(QJsonDocument::Compact) + "\n";
        frameBytes += frame.size();
        process.write(frame);
        while (!process.canReadLine()) {
            if (!process.waitForReadyRead(10000))
                return 10;
        }
        frameBytes += process.readLine().size();
    }
    const qint64 mcpNs = timer.nsecsElapsed();
    process.closeWriteChannel();
    if (!process.waitForFinished(10000))
        return 11;
    out << "mcp_create_roundtrip," << repetitions << ',' << mcpNs / 1.0e6 << ','
        << mcpNs / 1000.0 / repetitions << ',' << frameBytes << '\n';
    return 0;
}
