#include <AiDocumentService.h>
#include <AiJson.h>
#include <core/simulation/Simulation.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

using namespace qds::ai;

namespace {

QJsonObject editElement(const QString &documentId, const QJsonObject &element)
{
    QJsonObject change {{QStringLiteral("type"), QStringLiteral("put_element")}, {QStringLiteral("element"), element}};
    if (element.value(QStringLiteral("elementId")).isUndefined()) {
        change.insert(QStringLiteral("projections"), QJsonArray {QJsonObject {{QStringLiteral("viewId"), QStringLiteral("1")},
            {QStringLiteral("layerId"), QStringLiteral("1")}, {QStringLiteral("x"), 80.0}, {QStringLiteral("y"), 60.0}}});
    }
    return {{QStringLiteral("documentId"), documentId}, {QStringLiteral("change"), change}};
}

QJsonObject variable(const QString &name, const QString &equation)
{
    return {{QStringLiteral("kind"), QStringLiteral("variable")}, {QStringLiteral("displayName"), name},
        {QStringLiteral("equation"), equation}, {QStringLiteral("modelParameter"), true},
        {QStringLiteral("parameterRange"), QJsonObject {{QStringLiteral("minimum"), 0.0},
            {QStringLiteral("maximum"), 1000.0}, {QStringLiteral("step"), 1.0}}}};
}

QJsonObject mcpCall(int id, const QString &method, const QJsonObject &params, bool modern = false)
{
    QJsonObject actual = params;
    if (modern) {
        actual.insert(QStringLiteral("_meta"), QJsonObject {
            {QStringLiteral("io.modelcontextprotocol/protocolVersion"), QStringLiteral("2026-07-28")},
            {QStringLiteral("io.modelcontextprotocol/clientCapabilities"), QJsonObject {}}});
    }
    return {{QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), id},
        {QStringLiteral("method"), method}, {QStringLiteral("params"), actual}};
}

QJsonObject processRequest(QProcess &process, const QJsonObject &request)
{
    process.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + "\n");
    while (!process.canReadLine()) {
        if (!process.waitForReadyRead(10000))
            return {};
    }
    const QByteArray line = process.readLine();
    return QJsonDocument::fromJson(line).object();
}

class TestAi : public QObject
{
    Q_OBJECT

private slots:
    void serviceEditingLifecycle();
    void mcpEditingLifecycle();
    void jsonRoundTrip();
};

void TestAi::serviceEditingLifecycle()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    AiDocumentService service(directory.path());
    const AiToolResult created = service.call(QStringLiteral("zhichangsim.create_document"), {});
    QVERIFY(created.succeeded());
    const QString documentId = created.data.value(QStringLiteral("documentId")).toString();
    QVERIFY(!documentId.isEmpty());
    AiToolResult result = service.call(QStringLiteral("zhichangsim.edit_document"),
        editElement(documentId, variable(QStringLiteral("Demand"), QStringLiteral("100"))));
    QVERIFY2(result.succeeded(), qPrintable(QString::fromUtf8(QJsonDocument(result.data).toJson())));
    const QString elementId = result.data.value(QStringLiteral("result")).toObject().value(QStringLiteral("elementId")).toString();
    QVERIFY(!elementId.isEmpty());
    result = service.call(QStringLiteral("zhichangsim.get_element"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("elementId"), elementId}});
    QVERIFY(result.succeeded());
    QJsonObject element = result.data.value(QStringLiteral("element")).toObject();
    element.insert(QStringLiteral("equation"), QStringLiteral("200"));
    result = service.call(QStringLiteral("zhichangsim.edit_document"), editElement(documentId, element));
    QVERIFY2(result.succeeded(), qPrintable(QString::fromUtf8(QJsonDocument(result.data).toJson())));
    const QJsonObject chart {{QStringLiteral("kind"), QStringLiteral("chart")},
        {QStringLiteral("chartData"), QJsonObject {{QStringLiteral("variableNameKey"), QStringLiteral("demand")},
            {QStringLiteral("title"), QStringLiteral("Demand chart")}, {QStringLiteral("width"), 420.0},
            {QStringLiteral("height"), 240.0}}}};
    result = service.call(QStringLiteral("zhichangsim.edit_document"), editElement(documentId, chart));
    QVERIFY(result.succeeded());
    const QJsonObject panel {{QStringLiteral("kind"), QStringLiteral("parameter_panel")},
        {QStringLiteral("parameterPanelData"), QJsonObject {{QStringLiteral("parameterIds"), QJsonArray {elementId}},
            {QStringLiteral("width"), 320.0}, {QStringLiteral("height"), 80.0}}}};
    result = service.call(QStringLiteral("zhichangsim.edit_document"), editElement(documentId, panel));
    QVERIFY(result.succeeded());
    result = service.call(QStringLiteral("zhichangsim.validate_document"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("mode"), QStringLiteral("compile")}});
    QVERIFY(result.succeeded());
    QVERIFY(result.data.value(QStringLiteral("valid")).toBool());
    result = service.call(QStringLiteral("zhichangsim.save_document"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("path"), QStringLiteral("model.qds")}});
    QVERIFY2(result.succeeded(), qPrintable(QString::fromUtf8(QJsonDocument(result.data).toJson())));
    QVERIFY(!result.data.value(QStringLiteral("dirty")).toBool());
    qds::core::Document document;
    qds::io::Workspace workspace;
    QString error;
    QVERIFY(qds::io::DocumentFile::open(directory.filePath(QStringLiteral("model.qds")), document, workspace, &error));
    const qds::core::ModelElement *model = document.findByName(QStringLiteral("Demand"));
    QVERIFY(model);
    QCOMPARE(model->equation(), QStringLiteral("200"));
    const qds::core::SimulationCompileResult compiled = qds::core::compileSimulation(document);
    QVERIFY(compiled.plan);
    const qds::core::SimulationRun run = qds::core::SimulationRunner(*compiled.plan, *compiled.dataSnapshot,
        *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(run.status(), qds::core::SimulationRunStatus::Completed);
    QCOMPARE(run.series(QStringLiteral("demand")).first(), 200.0);
    result = service.call(QStringLiteral("zhichangsim.close_document"), {{QStringLiteral("documentId"), documentId}});
    QVERIFY(result.succeeded());
    result = service.call(QStringLiteral("zhichangsim.open_document"), {{QStringLiteral("path"), QStringLiteral("../outside.qds")}});
    QVERIFY(!result.succeeded());
    QCOMPARE(result.data.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString(),
        QStringLiteral("path_outside_workspace"));
}

void TestAi::mcpEditingLifecycle()
{
    for (const bool modern : {false, true}) {
        QProcess process;
        process.start(QStringLiteral(QDS_AI_EXECUTABLE), {QStringLiteral("--workspace-root"), QDir::currentPath()});
        QVERIFY(process.waitForStarted());
        QJsonObject response = modern
            ? processRequest(process, mcpCall(1, QStringLiteral("server/discover"), {}, true))
            : processRequest(process, mcpCall(1, QStringLiteral("initialize"), {
                {QStringLiteral("protocolVersion"), QStringLiteral("2025-11-25")},
                {QStringLiteral("capabilities"), QJsonObject {}}, {QStringLiteral("clientInfo"), QJsonObject {}}}));
        QVERIFY(!response.isEmpty());
        QVERIFY(response.contains(QStringLiteral("result")));
        response = processRequest(process, mcpCall(2, QStringLiteral("tools/list"), {}, modern));
        QCOMPARE(response.value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray().size(), 9);
        response = processRequest(process, mcpCall(3, QStringLiteral("tools/call"), {
            {QStringLiteral("name"), QStringLiteral("zhichangsim.create_document")},
            {QStringLiteral("arguments"), QJsonObject {}}}, modern));
        const QJsonObject created = response.value(QStringLiteral("result")).toObject().value(QStringLiteral("structuredContent")).toObject();
        const QString documentId = created.value(QStringLiteral("documentId")).toString();
        QVERIFY(!documentId.isEmpty());
        response = processRequest(process, mcpCall(4, QStringLiteral("tools/call"), {
            {QStringLiteral("name"), QStringLiteral("zhichangsim.edit_document")},
            {QStringLiteral("arguments"), editElement(documentId, variable(QStringLiteral("MCP Demand"), QStringLiteral("120")))}}, modern));
        QVERIFY(!response.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool());
        process.closeWriteChannel();
        QVERIFY(process.waitForFinished(10000));
        QCOMPARE(process.exitCode(), 0);
    }
}

void TestAi::jsonRoundTrip()
{
    DocumentEditor editor(DocumentEditorOptions {false});
    qds::core::ElementSnapshot original;
    original.kind = qds::core::ElementKind::Variable;
    original.displayName = QStringLiteral("Demand");
    original.equation = QStringLiteral("100");
    original.modelParameter = true;
    original.parameterRange = qds::core::SimulationRange {0.0, 1000.0, 1.0};
    const qds::core::EntityId id = editor.putElement(original);
    QVERIFY(id != 0);
    original = *editor.document().capture(id);
    const QJsonObject json = elementToJson(original);
    qds::core::ElementSnapshot restored;
    QString error;
    QVERIFY(elementFromJson(json, &restored, &error));
    QVERIFY2(restored == original, qPrintable(QString::fromUtf8(QJsonDocument(json).toJson())));
}

} // namespace

QTEST_GUILESS_MAIN(TestAi)
#include "TestAi.moc"
