#include <AiDocumentService.h>
#include <AiHelpLibrary.h>
#include <AiJson.h>
#include <AiToolRegistry.h>
#include <AppVersion.h>
#include <core/formula/Function.h>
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

bool referencesResolve(const QJsonValue &value, const QJsonObject &definitions)
{
    if (value.isArray()) {
        for (const QJsonValue &item : value.toArray()) {
            if (!referencesResolve(item, definitions))
                return false;
        }
        return true;
    }
    if (!value.isObject())
        return true;
    const QJsonObject object = value.toObject();
    const QString reference = object.value(QStringLiteral("$ref")).toString();
    if (!reference.isEmpty()) {
        if (!reference.startsWith(QStringLiteral("#/$defs/"))
            || !definitions.contains(reference.mid(QStringLiteral("#/$defs/").size())))
            return false;
    }
    for (const QJsonValue &item : object) {
        if (!referencesResolve(item, definitions))
            return false;
    }
    return true;
}

class TestAi : public QObject
{
    Q_OBJECT

private slots:
    void toolSchemasAndDispatch();
    void helpCatalogAndSearch();
    void helpPaginationAndErrors();
    void helpHasNoDocumentSideEffects();
    void serviceEditingLifecycle();
    void mcpEditingLifecycle();
    void jsonRoundTrip();
    void runOutdatedAndCancellation();
    void mcpCancellation();
    void monteCarloDistribution();
    void sensitivityAndModelAnalysis();
    void modelImageFiles();
};

void TestAi::toolSchemasAndDispatch()
{
    AiToolRegistry registry;
    QVERIFY2(registry.isValid(), qPrintable(registry.errorString()));
    const QJsonArray tools = registry.tools();
    QCOMPARE(tools.size(), 28);
    QCOMPARE(registry.toolNames().size(), 28);
    QCOMPARE(registry.resourceReadCount(), 30);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    AiDocumentService service(directory.path());
    QSet<QString> names;
    QJsonObject editExample;
    for (const QJsonValue &value : tools) {
        const QJsonObject tool = value.toObject();
        const QString name = tool.value(QStringLiteral("name")).toString();
        QVERIFY(name.startsWith(QStringLiteral("zhichangsim.")));
        QVERIFY(!names.contains(name));
        names.insert(name);
        QVERIFY(!tool.value(QStringLiteral("description")).toString().isEmpty());
        for (const QString &key : {QStringLiteral("inputSchema"), QStringLiteral("outputSchema")}) {
            const QJsonObject schema = tool.value(key).toObject();
            QCOMPARE(schema.value(QStringLiteral("$schema")).toString(),
                QStringLiteral("https://json-schema.org/draft/2020-12/schema"));
            QVERIFY(!schema.isEmpty());
            QVERIFY(referencesResolve(schema, schema.value(QStringLiteral("$defs")).toObject()));
        }
        const QJsonArray examples = tool.value(QStringLiteral("inputSchema")).toObject()
            .value(QStringLiteral("examples")).toArray();
        QVERIFY(!examples.isEmpty());
        if (name == QStringLiteral("zhichangsim.edit_document")) {
            editExample = examples.first().toObject();
            const QJsonArray changes = tool.value(QStringLiteral("inputSchema")).toObject()
                .value(QStringLiteral("properties")).toObject().value(QStringLiteral("change")).toObject()
                .value(QStringLiteral("oneOf")).toArray();
            QCOMPARE(changes.size(), 13);
        }
        const AiToolResult dispatch = service.call(name, {});
        if (!dispatch.succeeded()) {
            QVERIFY(!dispatch.data.value(QStringLiteral("error")).toObject().value(QStringLiteral("message"))
                .toString().startsWith(QStringLiteral("Unknown tool:")));
        }
    }
    QVERIFY(!editExample.isEmpty());
    const QString documentId = service.call(QStringLiteral("zhichangsim.create_document"), {})
        .data.value(QStringLiteral("documentId")).toString();
    editExample.insert(QStringLiteral("documentId"), documentId);
    const AiToolResult edited = service.call(QStringLiteral("zhichangsim.edit_document"), editExample);
    QVERIFY2(edited.succeeded(), qPrintable(QString::fromUtf8(QJsonDocument(edited.data).toJson())));
    const AiToolResult missingPath = service.call(QStringLiteral("zhichangsim.open_document"), {});
    QVERIFY(!missingPath.succeeded());
    const AiToolResult unknownKind = service.call(QStringLiteral("zhichangsim.edit_document"),
        {{QStringLiteral("documentId"), documentId}, {QStringLiteral("change"), QJsonObject {
            {QStringLiteral("type"), QStringLiteral("put_element")},
            {QStringLiteral("element"), QJsonObject {{QStringLiteral("kind"), QStringLiteral("unknown")}}}}}});
    QVERIFY(!unknownKind.succeeded());
    QCOMPARE(unknownKind.data.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString(),
        QStringLiteral("invalid_arguments"));
    const AiToolResult unknownTool = service.call(QStringLiteral("zhichangsim.not_registered"), {});
    QVERIFY(!unknownTool.succeeded());
    QVERIFY(unknownTool.data.value(QStringLiteral("error")).toObject().value(QStringLiteral("message"))
        .toString().startsWith(QStringLiteral("Unknown tool:")));
}

void TestAi::helpCatalogAndSearch()
{
    AiHelpLibrary library;
    QVERIFY2(library.isValid(), qPrintable(library.errorString()));
    QCOMPARE(library.topicCount(), 16);
    QCOMPARE(library.markdownReadCount(), 32);
    QVERIFY(library.contentCharacterCount() > 50000);

    AiHelpResult result = library.listTopics({});
    QVERIFY(result.succeeded());
    QCOMPARE(result.data.value(QStringLiteral("protocolVersion")).toString(), QStringLiteral("qds.ai-help/v1"));
    QCOMPARE(result.data.value(QStringLiteral("helpVersion")).toString(), QStringLiteral(QDS_APPLICATION_VERSION));
    QCOMPARE(result.data.value(QStringLiteral("total")).toInt(), 16);
    const QJsonArray catalog = result.data.value(QStringLiteral("items")).toArray();
    QCOMPARE(catalog.size(), 16);
    for (const QJsonValue &item : catalog) {
        const QJsonArray examples = item.toObject().value(QStringLiteral("relatedExamples")).toArray();
        for (const QJsonValue &example : examples) {
            QVERIFY2(QFileInfo::exists(QStringLiteral(QDS_EXAMPLES_DIR) + QLatin1Char('/') + example.toString()),
                qPrintable(example.toString()));
        }
    }
    result = library.listTopics({{QStringLiteral("limit"), 1}});
    QCOMPARE(result.data.value(QStringLiteral("items")).toArray().size(), 1);
    QCOMPARE(result.data.value(QStringLiteral("total")).toInt(), 16);
    result = library.listTopics({{QStringLiteral("query"), QStringLiteral("RANDOM UNIFORM")}});
    QVERIFY(result.succeeded());
    QCOMPARE(result.data.value(QStringLiteral("items")).toArray().first().toObject()
        .value(QStringLiteral("topicId")).toString(), QStringLiteral("functions.random"));
    QVERIFY(!result.data.value(QStringLiteral("items")).toArray().first().toObject()
        .value(QStringLiteral("snippet")).toString().isEmpty());
    result = library.listTopics({{QStringLiteral("language"), QStringLiteral("zh-CN")},
        {QStringLiteral("query"), QStringLiteral("经验分布")}});
    QVERIFY(result.succeeded());
    QCOMPARE(result.data.value(QStringLiteral("items")).toArray().first().toObject()
        .value(QStringLiteral("topicId")).toString(), QStringLiteral("functions.random"));
    result = library.listTopics({{QStringLiteral("query"), QStringLiteral("no-such-help-term")}});
    QCOMPARE(result.data.value(QStringLiteral("total")).toInt(), 0);

    const QString english = library.concatenatedContent(QStringLiteral("en"));
    const QString chinese = library.concatenatedContent(QStringLiteral("zh-CN"));
    const QStringList functions = qds::core::builtinFunctionNames();
    QVERIFY(functions.size() > 100);
    QStringList missingEnglish;
    QStringList missingChinese;
    for (const QString &function : functions) {
        if (!english.contains(function, Qt::CaseInsensitive))
            missingEnglish.push_back(function);
        if (!chinese.contains(function, Qt::CaseInsensitive))
            missingChinese.push_back(function);
    }
    QVERIFY2(missingEnglish.isEmpty(), qPrintable(missingEnglish.join(QStringLiteral(", "))));
    QVERIFY2(missingChinese.isEmpty(), qPrintable(missingChinese.join(QStringLiteral(", "))));
    for (const QString &language : {QStringLiteral("en"), QStringLiteral("zh-CN")}) {
        QFile reference(QStringLiteral(QDS_SOURCE_DIR) + QStringLiteral("/docs/guide/") + language
            + QStringLiteral("/modeling-reference.md"));
        QVERIFY(reference.open(QIODevice::ReadOnly));
        const QString content = QString::fromUtf8(reference.readAll());
        QStringList missing;
        for (const QString &function : functions) {
            if (!content.contains(function, Qt::CaseInsensitive))
                missing.push_back(function);
        }
        QVERIFY2(missing.isEmpty(), qPrintable(language + QStringLiteral(": ") + missing.join(QStringLiteral(", "))));
    }

    result = library.getHelp({{QStringLiteral("topicId"), QStringLiteral("elements.stock-flow")}});
    QVERIFY(result.succeeded());
    QCOMPARE(result.data.value(QStringLiteral("format")).toString(), QStringLiteral("markdown"));
    QVERIFY(result.data.value(QStringLiteral("content")).toString().contains(QStringLiteral("Stock")));
    QVERIFY(result.data.value(QStringLiteral("content")).toString().size() <= 12000);
    QVERIFY(!library.getHelp({{QStringLiteral("topicId"), QStringLiteral("missing.topic")}}).succeeded());
    QCOMPARE(library.getHelp({{QStringLiteral("topicId"), QStringLiteral("missing.topic")}}).data
        .value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString(),
        QStringLiteral("unknown_help_topic"));
    for (const QJsonObject &arguments : {
        QJsonObject {{QStringLiteral("language"), QStringLiteral("fr")}},
        QJsonObject {{QStringLiteral("language"), 1}},
        QJsonObject {{QStringLiteral("query"), 1}},
        QJsonObject {{QStringLiteral("limit"), 0}},
        QJsonObject {{QStringLiteral("limit"), 51}},
        QJsonObject {{QStringLiteral("limit"), 1.5}}}) {
        const AiHelpResult invalid = library.listTopics(arguments);
        QVERIFY(!invalid.succeeded());
        QCOMPARE(invalid.data.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString(),
            QStringLiteral("invalid_arguments"));
    }
}

void TestAi::helpPaginationAndErrors()
{
    AiHelpLibrary library(2500);
    QVERIFY2(library.isValid(), qPrintable(library.errorString()));
    AiHelpResult first = library.getHelp({{QStringLiteral("topicId"), QStringLiteral("functions.random")}});
    QVERIFY(first.succeeded());
    QVERIFY(first.data.value(QStringLiteral("content")).toString().size() <= 2500);
    const QString cursor = first.data.value(QStringLiteral("nextCursor")).toString();
    QVERIFY(!cursor.isEmpty());
    QString combined = first.data.value(QStringLiteral("content")).toString();
    int pages = 1;
    while (true) {
        const AiHelpResult page = library.getHelp({{QStringLiteral("topicId"), QStringLiteral("functions.random")},
            {QStringLiteral("cursor"), first.data.value(QStringLiteral("nextCursor"))}});
        QVERIFY(page.succeeded());
        const QString content = page.data.value(QStringLiteral("content")).toString();
        QVERIFY(content.size() <= 2500);
        QCOMPARE(content.count(QStringLiteral("```")) % 2, 0);
        for (int index = 0; index < content.size(); ++index) {
            if (content.at(index).isHighSurrogate())
                QVERIFY(index + 1 < content.size() && content.at(index + 1).isLowSurrogate());
        }
        combined += content;
        ++pages;
        if (page.data.value(QStringLiteral("nextCursor")).isNull())
            break;
        first = page;
    }
    QVERIFY(pages >= 2);
    QVERIFY(combined.contains(QStringLiteral("RANDOM FREQUENCY")));
    QVERIFY(combined.contains(QStringLiteral("RANDOM PIECEWISE PDF")));

    const AiHelpResult tampered = library.getHelp({{QStringLiteral("topicId"), QStringLiteral("functions.random")},
        {QStringLiteral("cursor"), cursor + QStringLiteral("x")}});
    QVERIFY(!tampered.succeeded());
    QCOMPARE(tampered.data.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString(),
        QStringLiteral("stale_cursor"));
    const AiHelpResult wrongTopic = library.getHelp({{QStringLiteral("topicId"), QStringLiteral("functions.state")},
        {QStringLiteral("cursor"), cursor}});
    QCOMPARE(wrongTopic.data.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString(),
        QStringLiteral("stale_cursor"));
    const AiHelpResult wrongLanguage = library.getHelp({{QStringLiteral("topicId"), QStringLiteral("functions.random")},
        {QStringLiteral("language"), QStringLiteral("zh-CN")}, {QStringLiteral("cursor"), cursor}});
    QCOMPARE(wrongLanguage.data.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString(),
        QStringLiteral("stale_cursor"));
}

void TestAi::helpHasNoDocumentSideEffects()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    AiDocumentService service(directory.path());
    const QString documentId = service.call(QStringLiteral("zhichangsim.create_document"), {})
        .data.value(QStringLiteral("documentId")).toString();
    QVERIFY(service.call(QStringLiteral("zhichangsim.edit_document"),
        editElement(documentId, variable(QStringLiteral("Demand"), QStringLiteral("100")))).succeeded());
    QVERIFY(service.call(QStringLiteral("zhichangsim.run_simulation"), {{QStringLiteral("documentId"), documentId},
        {QStringLiteral("targets"), QJsonArray {QStringLiteral("demand")}}}).succeeded());
    const QJsonObject before = service.call(QStringLiteral("zhichangsim.describe_document"),
        {{QStringLiteral("documentId"), documentId}}).data;
    const QJsonObject runsBefore = service.call(QStringLiteral("zhichangsim.list_runs"),
        {{QStringLiteral("documentId"), documentId}}).data;
    QVERIFY(service.call(QStringLiteral("zhichangsim.list_help_topics"),
        {{QStringLiteral("query"), QStringLiteral("stock")}}).succeeded());
    QVERIFY(service.call(QStringLiteral("zhichangsim.get_help"),
        {{QStringLiteral("topicId"), QStringLiteral("elements.stock-flow")}}).succeeded());
    QCOMPARE(service.call(QStringLiteral("zhichangsim.describe_document"),
        {{QStringLiteral("documentId"), documentId}}).data, before);
    QCOMPARE(service.call(QStringLiteral("zhichangsim.list_runs"),
        {{QStringLiteral("documentId"), documentId}}).data, runsBefore);
}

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
        QCOMPARE(response.value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray().size(), 28);
        response = processRequest(process, mcpCall(30, QStringLiteral("tools/call"), {
            {QStringLiteral("name"), QStringLiteral("zhichangsim.list_help_topics")},
            {QStringLiteral("arguments"), QJsonObject {{QStringLiteral("query"), QStringLiteral("random uniform")}}}}, modern));
        const QJsonObject helpCatalog = response.value(QStringLiteral("result")).toObject()
            .value(QStringLiteral("structuredContent")).toObject();
        QCOMPARE(helpCatalog.value(QStringLiteral("protocolVersion")).toString(), QStringLiteral("qds.ai-help/v1"));
        QVERIFY(helpCatalog.value(QStringLiteral("total")).toInt() >= 1);
        response = processRequest(process, mcpCall(31, QStringLiteral("tools/call"), {
            {QStringLiteral("name"), QStringLiteral("zhichangsim.get_help")},
            {QStringLiteral("arguments"), QJsonObject {{QStringLiteral("topicId"), QStringLiteral("functions.random")}}}}, modern));
        const QJsonObject help = response.value(QStringLiteral("result")).toObject()
            .value(QStringLiteral("structuredContent")).toObject();
        QVERIFY(help.value(QStringLiteral("content")).toString().contains(QStringLiteral("RANDOM UNIFORM")));
        QVERIFY(help.value(QStringLiteral("content")).toString().size() <= 12000);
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
