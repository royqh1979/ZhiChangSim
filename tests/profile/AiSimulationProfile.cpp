#include <AiDocumentService.h>
#include <RunCoordinator.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTextStream>

using namespace qds::ai;

namespace {

std::shared_ptr<const qds::core::SimulationRun> runSync(qds::analysis::RunCoordinator &coordinator,
    const qds::analysis::RunOptions &options)
{
    std::shared_ptr<const qds::core::SimulationRun> result;
    QEventLoop loop;
    QObject::connect(&coordinator, &qds::analysis::RunCoordinator::finished, &loop,
        [&result, &loop](std::shared_ptr<const qds::core::SimulationRun> run, quint64) {
            result = std::move(run);
            loop.quit();
        });
    QString error;
    if (!coordinator.start(options, QString(), &error))
        return {};
    loop.exec();
    return result;
}

QJsonObject variableEdit(const QString &documentId)
{
    const QJsonObject element {{QStringLiteral("kind"), QStringLiteral("variable")},
        {QStringLiteral("displayName"), QStringLiteral("Demand")}, {QStringLiteral("equation"), QStringLiteral("100")},
        {QStringLiteral("modelParameter"), true}, {QStringLiteral("parameterRange"), QJsonObject {
            {QStringLiteral("minimum"), 0.0}, {QStringLiteral("maximum"), 1000.0}, {QStringLiteral("step"), 1.0}}}};
    const QJsonObject projection {{QStringLiteral("viewId"), QStringLiteral("1")},
        {QStringLiteral("layerId"), QStringLiteral("1")}};
    const QJsonObject change {{QStringLiteral("type"), QStringLiteral("put_element")},
        {QStringLiteral("element"), element}, {QStringLiteral("projections"), QJsonArray {projection}}};
    return {{QStringLiteral("documentId"), documentId}, {QStringLiteral("change"), change}};
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    const int repetitions = application.arguments().value(1, QStringLiteral("50")).toInt();
    if (repetitions <= 0)
        return 2;
    QTextStream out(stdout);
    out << "phase,count,total_ms,per_call_us,compilations,external_analyses,data_preparations,json_bytes\n";

    DocumentEditor editor(DocumentEditorOptions {false});
    const qds::core::EntityId id = editor.createVariable(qds::core::ElementKind::Variable, {});
    editor.renameElement(id, QStringLiteral("Demand"));
    editor.setEquation(id, QStringLiteral("100"));
    editor.setModelParameter(id, true);
    qds::analysis::RunCoordinator coordinator(&editor);
    QElapsedTimer timer;
    timer.start();
    for (int index = 0; index < 2; ++index) {
        qds::analysis::RunOptions options;
        options.parameterValues.insert(QStringLiteral("demand"), 100.0 + index);
        if (!runSync(coordinator, options))
            return 3;
    }
    const qint64 coordinatorNs = timer.nsecsElapsed();
    out << "shared_coordinator_two_runs,2," << coordinatorNs / 1.0e6 << ',' << coordinatorNs / 2000.0 << ','
        << coordinator.compilationCount() << ',' << coordinator.externalDataAnalysisCount() << ','
        << coordinator.dataPreparationCount() << ",0\n";
    if (coordinator.compilationCount() != 1 || coordinator.externalDataAnalysisCount() != 2
        || coordinator.dataPreparationCount() != 1)
        return 4;

    QTemporaryDir directory;
    if (!directory.isValid())
        return 5;
    AiDocumentService service(directory.path());
    const QString documentId = service.call(QStringLiteral("zhichangsim.create_document"), {})
        .data.value(QStringLiteral("documentId")).toString();
    if (!service.call(QStringLiteral("zhichangsim.edit_document"), variableEdit(documentId)).succeeded())
        return 6;
    timer.restart();
    qint64 runBytes = 0;
    QString lastRunId;
    for (int index = 0; index < repetitions; ++index) {
        const AiToolResult run = service.call(QStringLiteral("zhichangsim.run_simulation"),
            {{QStringLiteral("documentId"), documentId}, {QStringLiteral("parameterValues"), QJsonObject {
                {QStringLiteral("demand"), 100.0 + index}}}, {QStringLiteral("targets"), QJsonArray {QStringLiteral("demand")}}});
        if (!run.succeeded())
            return 7;
        runBytes += QJsonDocument(run.data).toJson(QJsonDocument::Compact).size();
        lastRunId = run.data.value(QStringLiteral("runId")).toString();
    }
    const qint64 runNs = timer.nsecsElapsed();
    out << "ai_what_if_runs," << repetitions << ',' << runNs / 1.0e6 << ',' << runNs / 1000.0 / repetitions
        << ",0,0,0," << runBytes << '\n';
    timer.restart();
    qint64 queryBytes = 0;
    for (int index = 0; index < repetitions; ++index) {
        const AiToolResult series = service.call(QStringLiteral("zhichangsim.get_run_series"),
            {{QStringLiteral("documentId"), documentId}, {QStringLiteral("runId"), lastRunId},
                {QStringLiteral("target"), QStringLiteral("demand")}, {QStringLiteral("pageSize"), 20}});
        if (!series.succeeded())
            return 8;
        queryBytes += QJsonDocument(series.data).toJson(QJsonDocument::Compact).size();
    }
    const qint64 queryNs = timer.nsecsElapsed();
    out << "ai_series_queries," << repetitions << ',' << queryNs / 1.0e6 << ',' << queryNs / 1000.0 / repetitions
        << ",0,0,0," << queryBytes << '\n';
    const AiToolResult runs = service.call(QStringLiteral("zhichangsim.list_runs"), {{QStringLiteral("documentId"), documentId}});
    if (runs.data.value(QStringLiteral("items")).toArray().size() != repetitions)
        return 9;
    return 0;
}
