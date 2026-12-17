#include <AiDocumentService.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTextStream>

using namespace qds::ai;

namespace {

QJsonObject elementEdit(const QString &documentId, const QString &name, const QString &equation, bool parameter)
{
    QJsonObject element {{QStringLiteral("kind"), QStringLiteral("variable")}, {QStringLiteral("displayName"), name},
        {QStringLiteral("equation"), equation}, {QStringLiteral("modelParameter"), parameter}};
    if (parameter) {
        element.insert(QStringLiteral("parameterRange"), QJsonObject {{QStringLiteral("minimum"), 0.0},
            {QStringLiteral("maximum"), 1000.0}, {QStringLiteral("step"), 1.0}});
    }
    return {{QStringLiteral("documentId"), documentId}, {QStringLiteral("change"), QJsonObject {
        {QStringLiteral("type"), QStringLiteral("put_element")}, {QStringLiteral("element"), element}}}};
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    const int repetitions = application.arguments().value(1, QStringLiteral("50")).toInt();
    if (repetitions <= 0)
        return 2;
    QTemporaryDir directory;
    if (!directory.isValid())
        return 3;
    AiDocumentService service(directory.path());
    const QString documentId = service.call(QStringLiteral("zhichangsim.create_document"), {})
        .data.value(QStringLiteral("documentId")).toString();
    if (!service.call(QStringLiteral("zhichangsim.edit_document"), elementEdit(documentId, QStringLiteral("Demand"), QStringLiteral("100"), true)).succeeded()
        || !service.call(QStringLiteral("zhichangsim.edit_document"), elementEdit(documentId, QStringLiteral("Output"), QStringLiteral("Demand * 2"), false)).succeeded())
        return 4;
    QElapsedTimer timer;
    timer.start();
    QString sensitivityId;
    for (int index = 0; index < repetitions; ++index) {
        const AiToolResult result = service.call(QStringLiteral("zhichangsim.run_sensitivity"),
            {{QStringLiteral("documentId"), documentId}, {QStringLiteral("targets"), QJsonArray {QStringLiteral("output")}}});
        if (!result.succeeded())
            return 5;
        sensitivityId = result.data.value(QStringLiteral("sensitivityId")).toString();
    }
    const qint64 runNs = timer.nsecsElapsed();
    timer.restart();
    AiToolResult described;
    for (int index = 0; index < repetitions; ++index) {
        described = service.call(QStringLiteral("zhichangsim.describe_sensitivity"),
            {{QStringLiteral("documentId"), documentId}, {QStringLiteral("sensitivityId"), sensitivityId}});
        if (!described.succeeded())
            return 6;
    }
    const qint64 describeNs = timer.nsecsElapsed();
    timer.restart();
    for (int index = 0; index < repetitions; ++index) {
        if (!service.call(QStringLiteral("zhichangsim.analyze_causes"), {{QStringLiteral("documentId"), documentId},
            {QStringLiteral("target"), QStringLiteral("output")}}).succeeded()
            || !service.call(QStringLiteral("zhichangsim.analyze_loops"), {{QStringLiteral("documentId"), documentId}}).succeeded()
            || !service.call(QStringLiteral("zhichangsim.check_units"), {{QStringLiteral("documentId"), documentId}}).succeeded())
            return 7;
    }
    const qint64 analysisNs = timer.nsecsElapsed();
    QTextStream out(stdout);
    out << "phase,count,total_ms,per_call_us,run_count,json_bytes\n";
    out << "sensitivity_execute," << repetitions << ',' << runNs / 1.0e6 << ',' << runNs / 1000.0 / repetitions
        << ",3,0\n";
    out << "sensitivity_describe," << repetitions << ',' << describeNs / 1.0e6 << ',' << describeNs / 1000.0 / repetitions
        << ',' << described.data.value(QStringLiteral("runCount")).toInt() << ','
        << QJsonDocument(described.data).toJson(QJsonDocument::Compact).size() << '\n';
    out << "model_explanation_triple," << repetitions << ',' << analysisNs / 1.0e6 << ','
        << analysisNs / 1000.0 / repetitions << ",0,0\n";
    return 0;
}
