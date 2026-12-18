#include <AiDocumentService.h>
#include <AiJson.h>
#include <AppVersion.h>
#include <core/simulation/Simulation.h>

#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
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
    void runOutdatedAndCancellation();
    void mcpCancellation();
    void monteCarloDistribution();
    void sensitivityAndModelAnalysis();
    void modelImageFiles();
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
    result = service.call(QStringLiteral("zhichangsim.run_simulation"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("label"), QStringLiteral("What-if demand")}, {QStringLiteral("parameterValues"), QJsonObject {
            {QStringLiteral("demand"), 300.0}}}, {QStringLiteral("targets"), QJsonArray {QStringLiteral("demand")}}});
    QVERIFY2(result.succeeded(), qPrintable(QString::fromUtf8(QJsonDocument(result.data).toJson())));
    QCOMPARE(result.data.value(QStringLiteral("status")).toString(), QStringLiteral("completed"));
    const QString runId = result.data.value(QStringLiteral("runId")).toString();
    QVERIFY(!runId.isEmpty());
    QCOMPARE(result.data.value(QStringLiteral("summaries")).toArray().first().toObject().value(QStringLiteral("finalValue")).toDouble(), 300.0);
    QVERIFY(!result.data.value(QStringLiteral("dirty")).toBool());
    result = service.call(QStringLiteral("zhichangsim.get_run_series"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("runId"), runId}, {QStringLiteral("target"), QStringLiteral("demand")},
        {QStringLiteral("pageSize"), 5}});
    QVERIFY(result.succeeded());
    QCOMPARE(result.data.value(QStringLiteral("values")).toArray().first().toObject().value(QStringLiteral("value")).toDouble(), 300.0);
    result = service.call(QStringLiteral("zhichangsim.list_runs"), {{QStringLiteral("documentId"), documentId}});
    QCOMPARE(result.data.value(QStringLiteral("items")).toArray().size(), 1);
    result = service.call(QStringLiteral("zhichangsim.describe_run"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("runId"), runId}});
    QVERIFY(result.succeeded());
    QCOMPARE(result.data.value(QStringLiteral("literalValues")).toObject().value(QStringLiteral("demand")).toDouble(), 300.0);
    result = service.call(QStringLiteral("zhichangsim.delete_run"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("runId"), runId}});
    QVERIFY(result.succeeded());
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
        QTemporaryDir workspace;
        QVERIFY(workspace.isValid());
        QProcess process;
        process.start(QStringLiteral(QDS_AI_EXECUTABLE), {QStringLiteral("--workspace-root"), workspace.path()});
        QVERIFY(process.waitForStarted());
        QJsonObject response = modern
            ? processRequest(process, mcpCall(1, QStringLiteral("server/discover"), {}, true))
            : processRequest(process, mcpCall(1, QStringLiteral("initialize"), {
                {QStringLiteral("protocolVersion"), QStringLiteral("2025-11-25")},
                {QStringLiteral("capabilities"), QJsonObject {}}, {QStringLiteral("clientInfo"), QJsonObject {}}}));
        QVERIFY(!response.isEmpty());
        QVERIFY(response.contains(QStringLiteral("result")));
        QCOMPARE(response.value(QStringLiteral("result")).toObject().value(QStringLiteral("serverInfo"))
            .toObject().value(QStringLiteral("version")).toString(), QStringLiteral(QDS_APPLICATION_VERSION));
        response = processRequest(process, mcpCall(2, QStringLiteral("tools/list"), {}, modern));
        QCOMPARE(response.value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray().size(), 26);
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
        response = processRequest(process, mcpCall(5, QStringLiteral("tools/call"), {
            {QStringLiteral("name"), QStringLiteral("zhichangsim.run_simulation")},
            {QStringLiteral("arguments"), QJsonObject {{QStringLiteral("documentId"), documentId},
                {QStringLiteral("targets"), QJsonArray {QStringLiteral("mcp_demand")}}}}}, modern));
        const QJsonObject run = response.value(QStringLiteral("result")).toObject().value(QStringLiteral("structuredContent")).toObject();
        QCOMPARE(run.value(QStringLiteral("status")).toString(), QStringLiteral("completed"));
        QVERIFY(!run.value(QStringLiteral("runId")).toString().isEmpty());
        response = processRequest(process, mcpCall(6, QStringLiteral("tools/call"), {
            {QStringLiteral("name"), QStringLiteral("zhichangsim.render_model_image")},
            {QStringLiteral("arguments"), QJsonObject {{QStringLiteral("documentId"), documentId},
                {QStringLiteral("path"), QStringLiteral("model.png")}, {QStringLiteral("format"), QStringLiteral("png")},
                {QStringLiteral("width"), 400}, {QStringLiteral("height"), 300}}}}, modern));
        const QJsonObject image = response.value(QStringLiteral("result")).toObject().value(QStringLiteral("structuredContent")).toObject();
        QCOMPARE(image.value(QStringLiteral("format")).toString(), QStringLiteral("png"));
        QVERIFY(QFileInfo::exists(workspace.filePath(QStringLiteral("model.png"))));
        QVERIFY(!QImage(workspace.filePath(QStringLiteral("model.png"))).isNull());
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

void TestAi::runOutdatedAndCancellation()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    AiDocumentService service(directory.path());
    const QString documentId = service.call(QStringLiteral("zhichangsim.create_document"), {})
        .data.value(QStringLiteral("documentId")).toString();
    AiToolResult result = service.call(QStringLiteral("zhichangsim.edit_document"),
        editElement(documentId, variable(QStringLiteral("Demand"), QStringLiteral("100"))));
    QVERIFY(result.succeeded());
    result = service.call(QStringLiteral("zhichangsim.run_simulation"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("targets"), QJsonArray {QStringLiteral("demand")}}});
    QVERIFY(result.succeeded());
    result = service.call(QStringLiteral("zhichangsim.get_element"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("elementId"), QStringLiteral("1")}});
    QVERIFY(result.succeeded());
    QJsonObject element = result.data.value(QStringLiteral("element")).toObject();
    element.insert(QStringLiteral("equation"), QStringLiteral("200"));
    element.insert(QStringLiteral("modelParameter"), false);
    element.insert(QStringLiteral("parameterRange"), QJsonValue::Null);
    QVERIFY(service.call(QStringLiteral("zhichangsim.edit_document"), editElement(documentId, element)).succeeded());
    result = service.call(QStringLiteral("zhichangsim.list_runs"), {{QStringLiteral("documentId"), documentId}});
    QVERIFY(result.data.value(QStringLiteral("items")).toArray().first().toObject().value(QStringLiteral("outdated")).toBool());

    const QJsonObject settings {{QStringLiteral("initialTime"), 0.0}, {QStringLiteral("finalTime"), 10000000.0},
        {QStringLiteral("timeStep"), 1.0}, {QStringLiteral("savePeriod"), 10000000.0},
        {QStringLiteral("integrationMethod"), QStringLiteral("euler")}};
    QTimer::singleShot(0, this, [&service, documentId]() { service.cancelRun(documentId); });
    result = service.call(QStringLiteral("zhichangsim.run_simulation"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("settings"), settings}});
    QVERIFY(result.succeeded());
    QCOMPARE(result.data.value(QStringLiteral("status")).toString(), QStringLiteral("cancelled"));
    QVERIFY(result.data.value(QStringLiteral("runId")).isUndefined());
}

void TestAi::mcpCancellation()
{
    QProcess process;
    process.start(QStringLiteral(QDS_AI_EXECUTABLE), {QStringLiteral("--workspace-root"), QDir::currentPath()});
    QVERIFY(process.waitForStarted());
    QVERIFY(!processRequest(process, mcpCall(1, QStringLiteral("initialize"), {
        {QStringLiteral("protocolVersion"), QStringLiteral("2025-11-25")}})).isEmpty());
    const QJsonObject created = processRequest(process, mcpCall(2, QStringLiteral("tools/call"), {
        {QStringLiteral("name"), QStringLiteral("zhichangsim.create_document")},
        {QStringLiteral("arguments"), QJsonObject {}}}));
    const QString documentId = created.value(QStringLiteral("result")).toObject()
        .value(QStringLiteral("structuredContent")).toObject().value(QStringLiteral("documentId")).toString();
    QVERIFY(!documentId.isEmpty());
    QVERIFY(!processRequest(process, mcpCall(3, QStringLiteral("tools/call"), {
        {QStringLiteral("name"), QStringLiteral("zhichangsim.edit_document")},
        {QStringLiteral("arguments"), editElement(documentId, variable(QStringLiteral("Long Run"), QStringLiteral("1")))}})).isEmpty());
    const QJsonObject settings {{QStringLiteral("initialTime"), 0.0}, {QStringLiteral("finalTime"), 10000000.0},
        {QStringLiteral("timeStep"), 1.0}, {QStringLiteral("savePeriod"), 10000000.0},
        {QStringLiteral("integrationMethod"), QStringLiteral("euler")}};
    const QJsonObject run = mcpCall(4, QStringLiteral("tools/call"), {
        {QStringLiteral("name"), QStringLiteral("zhichangsim.run_simulation")},
        {QStringLiteral("arguments"), QJsonObject {{QStringLiteral("documentId"), documentId},
            {QStringLiteral("settings"), settings}}}});
    process.write(QJsonDocument(run).toJson(QJsonDocument::Compact) + "\n");
    const QJsonObject cancelled {{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("method"), QStringLiteral("notifications/cancelled")},
        {QStringLiteral("params"), QJsonObject {{QStringLiteral("requestId"), 4}}}};
    process.write(QJsonDocument(cancelled).toJson(QJsonDocument::Compact) + "\n");
    const QJsonObject response = processRequest(process, mcpCall(5, QStringLiteral("tools/list"), {}));
    QCOMPARE(response.value(QStringLiteral("id")).toInt(), 5);
    process.closeWriteChannel();
    QVERIFY(process.waitForFinished(10000));
}

void TestAi::monteCarloDistribution()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    AiDocumentService service(directory.path());
    const QString documentId = service.call(QStringLiteral("zhichangsim.create_document"), {})
        .data.value(QStringLiteral("documentId")).toString();
    QVERIFY(service.call(QStringLiteral("zhichangsim.edit_document"),
        editElement(documentId, variable(QStringLiteral("Demand"), QStringLiteral("100")))).succeeded());
    const QJsonObject uniform {{QStringLiteral("kind"), QStringLiteral("uniform")},
        {QStringLiteral("parameters"), QJsonArray {80.0, 120.0}}};
    const QJsonObject parameters {{QStringLiteral("demand"), uniform}};
    const QJsonObject monteCarlo {{QStringLiteral("sampleCount"), 20},
        {QStringLiteral("parameters"), parameters}, {QStringLiteral("lookupParameters"), QJsonObject {}}};
    QVERIFY(service.call(QStringLiteral("zhichangsim.edit_document"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("change"), QJsonObject {{QStringLiteral("type"), QStringLiteral("set_monte_carlo_settings")},
            {QStringLiteral("settings"), monteCarlo}}}}).succeeded());
    const QJsonObject request {{QStringLiteral("documentId"), documentId}, {QStringLiteral("designSeed"), 42},
        {QStringLiteral("runSeed"), 7}, {QStringLiteral("targets"), QJsonArray {QStringLiteral("demand")}}};
    AiToolResult result = service.call(QStringLiteral("zhichangsim.run_monte_carlo"), request);
    QVERIFY2(result.succeeded(), qPrintable(QString::fromUtf8(QJsonDocument(result.data).toJson())));
    QCOMPARE(result.data.value(QStringLiteral("status")).toString(), QStringLiteral("completed"));
    QCOMPARE(result.data.value(QStringLiteral("runCount")).toInt(), 20);
    QCOMPARE(result.data.value(QStringLiteral("successfulCases")).toInt(), 20);
    const QString experimentId = result.data.value(QStringLiteral("experimentId")).toString();
    QVERIFY(!experimentId.isEmpty());
    const QJsonObject statistics = result.data.value(QStringLiteral("summaries")).toArray().first().toObject()
        .value(QStringLiteral("statistics")).toObject();
    QCOMPARE(statistics.value(QStringLiteral("count")).toInt(), 20);
    const double mean = statistics.value(QStringLiteral("mean")).toDouble();
    QVERIFY(mean >= 80.0 && mean <= 120.0);
    AiToolResult described = service.call(QStringLiteral("zhichangsim.describe_monte_carlo"),
        {{QStringLiteral("experimentId"), experimentId}, {QStringLiteral("documentId"), documentId},
            {QStringLiteral("target"), QStringLiteral("demand")}});
    QVERIFY(described.succeeded());
    QVERIFY(!described.data.value(QStringLiteral("targets")).toArray().first().toObject()
        .value(QStringLiteral("timePoints")).toArray().isEmpty());
    AiToolResult cases = service.call(QStringLiteral("zhichangsim.get_monte_carlo_cases"),
        {{QStringLiteral("experimentId"), experimentId}, {QStringLiteral("documentId"), documentId},
            {QStringLiteral("pageSize"), 10}});
    QCOMPARE(cases.data.value(QStringLiteral("items")).toArray().size(), 10);
    const double sample = cases.data.value(QStringLiteral("items")).toArray().first().toObject()
        .value(QStringLiteral("values")).toObject().value(QStringLiteral("demand")).toDouble();
    QVERIFY(sample >= 80.0 && sample <= 120.0);
    AiToolResult repeated = service.call(QStringLiteral("zhichangsim.run_monte_carlo"), request);
    QVERIFY(repeated.succeeded());
    QCOMPARE(repeated.data.value(QStringLiteral("summaries")).toArray().first().toObject()
        .value(QStringLiteral("statistics")).toObject().value(QStringLiteral("mean")).toDouble(), mean);
    QVERIFY(service.call(QStringLiteral("zhichangsim.delete_monte_carlo"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("experimentId"), experimentId}}).succeeded());
}

void TestAi::sensitivityAndModelAnalysis()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    AiDocumentService service(directory.path());
    const QString documentId = service.call(QStringLiteral("zhichangsim.create_document"), {})
        .data.value(QStringLiteral("documentId")).toString();
    QVERIFY(service.call(QStringLiteral("zhichangsim.edit_document"),
        editElement(documentId, variable(QStringLiteral("Demand"), QStringLiteral("100")))).succeeded());
    QJsonObject output = variable(QStringLiteral("Output"), QStringLiteral("Demand * 2"));
    output.insert(QStringLiteral("modelParameter"), false);
    output.insert(QStringLiteral("parameterRange"), QJsonValue::Null);
    QVERIFY(service.call(QStringLiteral("zhichangsim.edit_document"), editElement(documentId, output)).succeeded());
    AiToolResult result = service.call(QStringLiteral("zhichangsim.run_sensitivity"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("targets"), QJsonArray {QStringLiteral("output")}}});
    QVERIFY2(result.succeeded(), qPrintable(QString::fromUtf8(QJsonDocument(result.data).toJson())));
    QCOMPARE(result.data.value(QStringLiteral("status")).toString(), QStringLiteral("completed"));
    QCOMPARE(result.data.value(QStringLiteral("runCount")).toInt(), 3);
    const QString sensitivityId = result.data.value(QStringLiteral("sensitivityId")).toString();
    QVERIFY(!sensitivityId.isEmpty());
    const QJsonObject target = result.data.value(QStringLiteral("targets")).toArray().first().toObject();
    const QJsonObject bar = target.value(QStringLiteral("bars")).toArray().first().toObject();
    QCOMPARE(bar.value(QStringLiteral("nameKey")).toString(), QStringLiteral("demand"));
    QCOMPARE(bar.value(QStringLiteral("lowerInput")).toDouble(), 90.0);
    QCOMPARE(bar.value(QStringLiteral("upperInput")).toDouble(), 110.0);
    QCOMPARE(bar.value(QStringLiteral("lowerValues")).toArray().size(), 5);
    AiToolResult described = service.call(QStringLiteral("zhichangsim.describe_sensitivity"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("sensitivityId"), sensitivityId}});
    QVERIFY(described.succeeded());
    QCOMPARE(described.data.value(QStringLiteral("runCount")).toInt(), 3);
    AiToolResult causes = service.call(QStringLiteral("zhichangsim.analyze_causes"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("target"), QStringLiteral("output")},
            {QStringLiteral("direction"), QStringLiteral("causes")}});
    QVERIFY(causes.succeeded());
    const QJsonObject root = causes.data.value(QStringLiteral("root")).toObject();
    QCOMPARE(root.value(QStringLiteral("nameKey")).toString(), QStringLiteral("output"));
    QCOMPARE(root.value(QStringLiteral("children")).toArray().first().toObject().value(QStringLiteral("nameKey")).toString(),
        QStringLiteral("demand"));
    AiToolResult chain = service.call(QStringLiteral("zhichangsim.analyze_causal_chain"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("source"), QStringLiteral("demand")},
            {QStringLiteral("target"), QStringLiteral("output")}});
    QCOMPARE(chain.data.value(QStringLiteral("path")).toArray().size(), 2);
    AiToolResult loops = service.call(QStringLiteral("zhichangsim.analyze_loops"), {{QStringLiteral("documentId"), documentId}});
    QVERIFY(loops.succeeded());
    QCOMPARE(loops.data.value(QStringLiteral("loops")).toArray().size(), 0);
    AiToolResult units = service.call(QStringLiteral("zhichangsim.check_units"), {{QStringLiteral("documentId"), documentId}});
    QVERIFY(units.succeeded());
    QVERIFY(units.data.contains(QStringLiteral("issues")));
    QVERIFY(service.call(QStringLiteral("zhichangsim.delete_sensitivity"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("sensitivityId"), sensitivityId}}).succeeded());
}

void TestAi::modelImageFiles()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    AiDocumentService service(directory.path());
    const QString documentId = service.call(QStringLiteral("zhichangsim.create_document"), {})
        .data.value(QStringLiteral("documentId")).toString();
    QVERIFY(service.call(QStringLiteral("zhichangsim.edit_document"),
        editElement(documentId, variable(QStringLiteral("Demand"), QStringLiteral("100")))).succeeded());
    AiToolResult result = service.call(QStringLiteral("zhichangsim.render_model_image"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("path"), QStringLiteral("model.png")},
            {QStringLiteral("format"), QStringLiteral("png")}, {QStringLiteral("scale"), 1.0}});
    QVERIFY2(result.succeeded(), qPrintable(QString::fromUtf8(QJsonDocument(result.data).toJson())));
    const QImage png(directory.filePath(QStringLiteral("model.png")));
    QVERIFY(!png.isNull());
    QVERIFY(result.data.value(QStringLiteral("byteCount")).toDouble() > 0.0);
    AiToolResult duplicate = service.call(QStringLiteral("zhichangsim.render_model_image"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("path"), QStringLiteral("model.png")}});
    QVERIFY(!duplicate.succeeded());
    QCOMPARE(duplicate.data.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString(),
        QStringLiteral("file_exists"));
    result = service.call(QStringLiteral("zhichangsim.render_model_image"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("path"), QStringLiteral("model.jpg")},
            {QStringLiteral("format"), QStringLiteral("jpeg")}, {QStringLiteral("width"), 300},
            {QStringLiteral("height"), 200}});
    QVERIFY(result.succeeded());
    QVERIFY(!QImage(directory.filePath(QStringLiteral("model.jpg"))).isNull());
    AiToolResult mismatch = service.call(QStringLiteral("zhichangsim.render_model_image"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("path"), QStringLiteral("bad.png")},
            {QStringLiteral("format"), QStringLiteral("jpeg")}});
    QVERIFY(!mismatch.succeeded());
    AiToolResult outside = service.call(QStringLiteral("zhichangsim.render_model_image"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("path"), QStringLiteral("../outside.png")}});
    QVERIFY(!outside.succeeded());
}

} // namespace

QTEST_MAIN(TestAi)
#include "TestAi.moc"
