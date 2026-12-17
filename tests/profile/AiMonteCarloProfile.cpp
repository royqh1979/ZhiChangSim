#include <AiDocumentService.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTextStream>

using namespace qds::ai;

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    const int samples = application.arguments().value(1, QStringLiteral("200")).toInt();
    if (samples <= 0)
        return 2;
    QTemporaryDir directory;
    if (!directory.isValid())
        return 3;
    AiDocumentService service(directory.path());
    const QString documentId = service.call(QStringLiteral("zhichangsim.create_document"), {})
        .data.value(QStringLiteral("documentId")).toString();
    const QJsonObject element {{QStringLiteral("kind"), QStringLiteral("variable")},
        {QStringLiteral("displayName"), QStringLiteral("Demand")}, {QStringLiteral("equation"), QStringLiteral("100")},
        {QStringLiteral("modelParameter"), true}, {QStringLiteral("parameterRange"), QJsonObject {
            {QStringLiteral("minimum"), 0.0}, {QStringLiteral("maximum"), 1000.0}, {QStringLiteral("step"), 1.0}}}};
    const QJsonObject edit {{QStringLiteral("documentId"), documentId}, {QStringLiteral("change"), QJsonObject {
        {QStringLiteral("type"), QStringLiteral("put_element")}, {QStringLiteral("element"), element}}}};
    if (!service.call(QStringLiteral("zhichangsim.edit_document"), edit).succeeded())
        return 4;
    QElapsedTimer timer;
    timer.start();
    const AiToolResult experiment = service.call(QStringLiteral("zhichangsim.run_monte_carlo"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("sampleCount"), samples},
            {QStringLiteral("designSeed"), 42}, {QStringLiteral("runSeed"), 7},
            {QStringLiteral("targets"), QJsonArray {QStringLiteral("demand")}}});
    const qint64 runNs = timer.nsecsElapsed();
    if (!experiment.succeeded())
        return 5;
    const QString id = experiment.data.value(QStringLiteral("experimentId")).toString();
    timer.restart();
    const AiToolResult described = service.call(QStringLiteral("zhichangsim.describe_monte_carlo"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("experimentId"), id},
            {QStringLiteral("target"), QStringLiteral("demand")}});
    const qint64 describeNs = timer.nsecsElapsed();
    if (!described.succeeded())
        return 6;
    timer.restart();
    const AiToolResult cases = service.call(QStringLiteral("zhichangsim.get_monte_carlo_cases"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("experimentId"), id}, {QStringLiteral("pageSize"), 200}});
    const qint64 casesNs = timer.nsecsElapsed();
    if (!cases.succeeded())
        return 7;
    QTextStream out(stdout);
    out << "phase,count,total_ms,per_call_us,run_count,json_bytes\n";
    out << "monte_carlo_execute,1," << runNs / 1.0e6 << ',' << runNs / 1000.0 << ','
        << experiment.data.value(QStringLiteral("runCount")).toInt() << ','
        << QJsonDocument(experiment.data).toJson(QJsonDocument::Compact).size() << '\n';
    out << "monte_carlo_describe,1," << describeNs / 1.0e6 << ',' << describeNs / 1000.0 << ','
        << experiment.data.value(QStringLiteral("runCount")).toInt() << ','
        << QJsonDocument(described.data).toJson(QJsonDocument::Compact).size() << '\n';
    out << "monte_carlo_cases,1," << casesNs / 1.0e6 << ',' << casesNs / 1000.0 << ','
        << cases.data.value(QStringLiteral("items")).toArray().size() << ','
        << QJsonDocument(cases.data).toJson(QJsonDocument::Compact).size() << '\n';
    return 0;
}
