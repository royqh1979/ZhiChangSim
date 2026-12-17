#include "AiDocumentService.h"

#include "AiJson.h"
#include <io/ExternalData.h>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QUuid>

#include <algorithm>

using namespace qds::core;

namespace qds::ai {
namespace {

QString newId(const QString &prefix)
{
    QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return prefix + id;
}

int elementCount(const Document &document)
{
    int count = 0;
    for (const DocumentElement &element : document.elements()) {
        Q_UNUSED(element)
        ++count;
    }
    return count;
}

QJsonObject macroToJson(const MacroDefinitionData &macro)
{
    QJsonArray parameters;
    for (const MacroParameterData &parameter : macro.parameters) {
        parameters.push_back(QJsonObject {{QStringLiteral("displayName"), parameter.displayName},
            {QStringLiteral("defaultEquation"), parameter.defaultEquation}});
    }
    QJsonArray equations;
    for (const MacroEquationData &equation : macro.equations) {
        equations.push_back(QJsonObject {{QStringLiteral("displayName"), equation.displayName},
            {QStringLiteral("equation"), equation.equation}});
    }
    QJsonArray outputs;
    for (const MacroOutputData &output : macro.outputs)
        outputs.push_back(QJsonObject {{QStringLiteral("displayName"), output.displayName}});
    return {{QStringLiteral("displayName"), macro.displayName}, {QStringLiteral("parameters"), parameters},
        {QStringLiteral("equations"), equations}, {QStringLiteral("outputs"), outputs}};
}

MacroDefinitionData macroFromJson(const QJsonObject &object)
{
    MacroDefinitionData macro;
    macro.displayName = object.value(QStringLiteral("displayName")).toString();
    for (const QJsonValue &value : object.value(QStringLiteral("parameters")).toArray()) {
        const QJsonObject parameter = value.toObject();
        macro.parameters.push_back({parameter.value(QStringLiteral("displayName")).toString(),
            parameter.value(QStringLiteral("defaultEquation")).toString()});
    }
    for (const QJsonValue &value : object.value(QStringLiteral("equations")).toArray()) {
        const QJsonObject equation = value.toObject();
        macro.equations.push_back({equation.value(QStringLiteral("displayName")).toString(),
            equation.value(QStringLiteral("equation")).toString()});
    }
    for (const QJsonValue &value : object.value(QStringLiteral("outputs")).toArray())
        macro.outputs.push_back({value.toObject().value(QStringLiteral("displayName")).toString()});
    return macro;
}

MacroSignature signatureFromJson(const QJsonObject &object)
{
    return {object.value(QStringLiteral("nameKey")).toString(), object.value(QStringLiteral("parameterCount")).toInt(),
        object.value(QStringLiteral("outputCount")).toInt(1)};
}

QJsonArray consequencesToJson(const ConditionalAssertionData &assertion)
{
    QJsonArray values;
    for (const QString &value : assertion.consequences)
        values.push_back(value);
    return values;
}

QJsonObject assertionToJson(const ConditionalAssertionData &assertion)
{
    return {{QStringLiteral("displayName"), assertion.displayName}, {QStringLiteral("enabled"), assertion.enabled},
        {QStringLiteral("precondition"), assertion.precondition}, {QStringLiteral("consequences"), consequencesToJson(assertion)}};
}

ConditionalAssertionData assertionFromJson(const QJsonObject &object)
{
    ConditionalAssertionData assertion;
    assertion.displayName = object.value(QStringLiteral("displayName")).toString();
    assertion.enabled = object.value(QStringLiteral("enabled")).toBool(true);
    assertion.precondition = object.value(QStringLiteral("precondition")).toString();
    for (const QJsonValue &value : object.value(QStringLiteral("consequences")).toArray())
        assertion.consequences.push_back(value.toString());
    return assertion;
}

} // namespace

AiDocumentService::AiDocumentService(QString workspaceRoot)
    : m_workspaceRoot(QFileInfo(workspaceRoot).canonicalFilePath())
{
}

AiToolResult AiDocumentService::success(QJsonObject data) const
{
    data.insert(QStringLiteral("protocolVersion"), QStringLiteral("qds.ai-editing/v1"));
    return {data};
}

AiToolResult AiDocumentService::failure(const QString &code, const QString &message, QJsonObject details) const
{
    return {QJsonObject {{QStringLiteral("protocolVersion"), QStringLiteral("qds.ai-editing/v1")},
        {QStringLiteral("error"), QJsonObject {{QStringLiteral("code"), code}, {QStringLiteral("message"), message},
            {QStringLiteral("details"), details}, {QStringLiteral("retryable"), true}}}}};
}

AiToolResult AiDocumentService::call(const QString &name, const QJsonObject &arguments)
{
    if (name == QStringLiteral("zhichangsim.create_document")) return createDocument();
    if (name == QStringLiteral("zhichangsim.open_document")) return openDocument(arguments);
    if (name == QStringLiteral("zhichangsim.describe_document")) return describeDocument(arguments);
    if (name == QStringLiteral("zhichangsim.list_elements")) return listElements(arguments);
    if (name == QStringLiteral("zhichangsim.get_element")) return getElement(arguments);
    if (name == QStringLiteral("zhichangsim.edit_document")) return editDocument(arguments);
    if (name == QStringLiteral("zhichangsim.validate_document")) return validateDocument(arguments);
    if (name == QStringLiteral("zhichangsim.save_document")) return saveDocument(arguments);
    if (name == QStringLiteral("zhichangsim.close_document")) return closeDocument(arguments);
    return failure(QStringLiteral("invalid_arguments"), QStringLiteral("Unknown tool: %1").arg(name));
}

AiDocumentService::Session *AiDocumentService::session(const QJsonObject &arguments, AiToolResult *error) const
{
    const QString id = arguments.value(QStringLiteral("documentId")).toString();
    auto it = m_sessions.constFind(id);
    if (it == m_sessions.constEnd()) {
        *error = failure(QStringLiteral("unknown_document"), QStringLiteral("Unknown document handle."));
        return nullptr;
    }
    return it.value().get();
}

QString AiDocumentService::resolvePath(const QString &path, bool mustExist, AiToolResult *error) const
{
    if (m_workspaceRoot.isEmpty() || path.isEmpty()) {
        *error = failure(QStringLiteral("invalid_path"), QStringLiteral("A workspace root and document path are required."));
        return {};
    }
    const QDir root(m_workspaceRoot);
    const QString candidate = QFileInfo(path).isAbsolute() ? QFileInfo(path).absoluteFilePath() : root.absoluteFilePath(path);
    QString normalized;
    if (mustExist) {
        normalized = QFileInfo(candidate).canonicalFilePath();
    } else {
        const QString parent = QFileInfo(candidate).absolutePath();
        normalized = QDir(QFileInfo(parent).canonicalFilePath()).absoluteFilePath(QFileInfo(candidate).fileName());
    }
    const QString prefix = root.canonicalPath() + QLatin1Char('/');
    if (normalized.isEmpty() || (normalized.compare(root.canonicalPath(), Qt::CaseInsensitive) != 0
        && !normalized.startsWith(prefix, Qt::CaseInsensitive))) {
        *error = failure(QStringLiteral("path_outside_workspace"), QStringLiteral("The path is outside the authorized workspace."),
            {{QStringLiteral("root"), root.canonicalPath()}, {QStringLiteral("candidate"), candidate},
                {QStringLiteral("normalized"), normalized}});
        return {};
    }
    if (mustExist && !QFileInfo::exists(normalized)) {
        *error = failure(QStringLiteral("file_not_found"), QStringLiteral("The document does not exist."));
        return {};
    }
    return normalized;
}

QJsonObject AiDocumentService::summary(const QString &id, const Session &session) const
{
    return {{QStringLiteral("documentId"), id},
        {QStringLiteral("path"), session.editor->nativePath().isEmpty() ? QJsonValue::Null : QJsonValue(session.editor->nativePath())},
        {QStringLiteral("dirty"), session.editor->isDirty()},
        {QStringLiteral("sourceToken"), session.editor->sourceToken().isEmpty() ? QJsonValue::Null
            : QJsonValue(QString::fromLatin1(session.editor->sourceToken().toHex()))},
        {QStringLiteral("elementCount"), elementCount(session.editor->document())},
        {QStringLiteral("activeViewId"), idString(session.editor->activeViewId())}};
}

AiToolResult AiDocumentService::createDocument()
{
    auto session = std::make_shared<Session>();
    session->editor = std::make_unique<DocumentEditor>(DocumentEditorOptions {false});
    const QString id = newId(QStringLiteral("doc_"));
    const QJsonObject result = summary(id, *session);
    m_sessions.insert(id, std::move(session));
    return success(result);
}

AiToolResult AiDocumentService::openDocument(const QJsonObject &arguments)
{
    AiToolResult error;
    const QString path = resolvePath(arguments.value(QStringLiteral("path")).toString(), true, &error);
    if (path.isEmpty())
        return error;
    auto session = std::make_shared<Session>();
    session->editor = std::make_unique<DocumentEditor>(DocumentEditorOptions {false});
    QString message;
    if (!session->editor->load(path, &message))
        return failure(QStringLiteral("invalid_document"), message);
    const QString id = newId(QStringLiteral("doc_"));
    const QJsonObject result = summary(id, *session);
    m_sessions.insert(id, std::move(session));
    return success(result);
}

AiToolResult AiDocumentService::describeDocument(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const Document &document = session->editor->document();
    QJsonObject result = summary(arguments.value(QStringLiteral("documentId")).toString(), *session);
    result.insert(QStringLiteral("simulationSettings"), simulationSettingsToJson(document.simulationSettings()));
    result.insert(QStringLiteral("interactiveSimulationSettings"), interactiveSettingsToJson(document.interactiveSimulationSettings()));
    result.insert(QStringLiteral("monteCarloSettings"), monteCarloSettingsToJson(document.monteCarloSettings()));
    result.insert(QStringLiteral("noiseSeed"), document.noiseSeed() ? QJsonValue(static_cast<double>(*document.noiseSeed())) : QJsonValue::Null);
    result.insert(QStringLiteral("workspace"), workspaceToJson(session->editor->workspace()));
    QJsonArray dimensions;
    for (const Dimension &dimension : document.dimensions()) {
        QJsonArray elements;
        for (const DimensionElement &element : dimension.elements) {
            elements.push_back(QJsonObject {{QStringLiteral("displayName"), element.displayName},
                {QStringLiteral("nameKey"), element.nameKey}});
        }
        dimensions.push_back(QJsonObject {{QStringLiteral("displayName"), dimension.displayName},
            {QStringLiteral("nameKey"), dimension.nameKey}, {QStringLiteral("elements"), elements}});
    }
    result.insert(QStringLiteral("dimensions"), dimensions);
    QJsonArray macros;
    for (const MacroDefinition &macro : document.macros()) {
        QJsonObject item = macroToJson(macro.data());
        const MacroSignature signature = macro.signature();
        item.insert(QStringLiteral("nameKey"), signature.nameKey);
        item.insert(QStringLiteral("parameterCount"), signature.parameterCount);
        item.insert(QStringLiteral("outputCount"), signature.outputCount);
        macros.push_back(item);
    }
    result.insert(QStringLiteral("macros"), macros);
    QJsonArray assertions;
    for (const ConditionalAssertion &assertion : document.assertions()) {
        QJsonObject item = assertionToJson(assertion.data());
        item.insert(QStringLiteral("nameKey"), assertion.nameKey());
        assertions.push_back(item);
    }
    result.insert(QStringLiteral("assertions"), assertions);
    QJsonArray views;
    for (const ViewDefinition *view : document.views()) {
        QJsonArray layers;
        for (const LayerData &layer : view->layers()) {
            layers.push_back(QJsonObject {{QStringLiteral("layerId"), idString(layer.id)}, {QStringLiteral("name"), layer.name},
                {QStringLiteral("visible"), layer.visible}, {QStringLiteral("selectable"), layer.selectable},
                {QStringLiteral("locked"), layer.locked}});
        }
        views.push_back(QJsonObject {{QStringLiteral("viewId"), idString(view->id())}, {QStringLiteral("name"), view->name()},
            {QStringLiteral("defaultLayerId"), idString(view->defaultLayerId())}, {QStringLiteral("layers"), layers}});
    }
    result.insert(QStringLiteral("views"), views);
    return success(result);
}

AiToolResult AiDocumentService::listElements(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const int pageSize = arguments.value(QStringLiteral("pageSize")).toInt(100);
    if (pageSize < 1 || pageSize > 200)
        return failure(QStringLiteral("limit_exceeded"), QStringLiteral("pageSize must be between 1 and 200."));
    const QString kind = arguments.value(QStringLiteral("kind")).toString();
    int offset = 0;
    const QString cursorId = arguments.value(QStringLiteral("cursor")).toString();
    if (!cursorId.isEmpty()) {
        const auto cursor = session->cursors.constFind(cursorId);
        if (cursor == session->cursors.constEnd())
            return failure(QStringLiteral("stale_cursor"), QStringLiteral("The pagination cursor is no longer valid."));
        kind == cursor->kind ? offset = cursor->offset : offset = -1;
        if (offset < 0)
            return failure(QStringLiteral("invalid_arguments"), QStringLiteral("The cursor kind does not match the request."));
    }
    QVector<ElementSnapshot> elements;
    for (const DocumentElement &element : session->editor->document().elements()) {
        const std::optional<ElementSnapshot> snapshot = session->editor->document().capture(element.id());
        if (!snapshot)
            continue;
        if (!kind.isEmpty() && elementToJson(*snapshot).value(QStringLiteral("kind")).toString() != kind)
            continue;
        elements.push_back(*snapshot);
    }
    std::sort(elements.begin(), elements.end(), [](const ElementSnapshot &left, const ElementSnapshot &right) {
        return left.id < right.id;
    });
    QJsonArray items;
    int index = offset;
    for (; index < elements.size() && items.size() < pageSize; ++index) {
        const ElementSnapshot &element = elements[index];
        const ModelElement *model = dynamic_cast<const ModelElement *>(session->editor->document().find(element.id));
        items.push_back(QJsonObject {{QStringLiteral("elementId"), idString(element.id)},
            {QStringLiteral("kind"), elementToJson(element).value(QStringLiteral("kind"))},
            {QStringLiteral("displayName"), element.displayName}, {QStringLiteral("nameKey"), model ? model->nameKey() : QString()},
            {QStringLiteral("unit"), element.unit}});
    }
    QString nextCursor;
    if (index < elements.size()) {
        nextCursor = newId(QStringLiteral("cur_"));
        session->cursors.insert(nextCursor, Cursor {kind, index});
    }
    return success({{QStringLiteral("items"), items},
        {QStringLiteral("nextCursor"), nextCursor.isEmpty() ? QJsonValue::Null : QJsonValue(nextCursor)}});
}

AiToolResult AiDocumentService::getElement(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const EntityId id = idValue(arguments.value(QStringLiteral("elementId")));
    const std::optional<ElementSnapshot> element = session->editor->document().capture(id);
    if (!element)
        return failure(QStringLiteral("unknown_element"), QStringLiteral("Unknown element."));
    QJsonObject data = elementToJson(*element);
    if (const auto *model = dynamic_cast<const ModelElement *>(session->editor->document().find(id)))
        data.insert(QStringLiteral("nameKey"), model->nameKey());
    QJsonArray projections;
    for (const ViewDefinition *view : session->editor->document().views()) {
        const std::optional<ElementViewSnapshot> projection = session->editor->document().captureProjection(view->id(), id);
        if (projection)
            projections.push_back(projectionToJson(*projection));
    }
    return success({{QStringLiteral("element"), data}, {QStringLiteral("projections"), projections}});
}

AiToolResult AiDocumentService::editDocument(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const QJsonObject change = arguments.value(QStringLiteral("change")).toObject();
    const QString type = change.value(QStringLiteral("type")).toString();
    QJsonObject result;
    bool ok = true;
    QString message;
    if (type == QStringLiteral("put_element")) {
        ElementSnapshot element;
        if (!elementFromJson(change.value(QStringLiteral("element")).toObject(), &element, &message))
            return failure(QStringLiteral("invalid_arguments"), message);
        QVector<ElementViewSnapshot> projections;
        for (const QJsonValue &value : change.value(QStringLiteral("projections")).toArray()) {
            ElementViewSnapshot projection;
            projectionFromJson(value.toObject(), &projection, &message);
            projections.push_back(projection);
        }
        const EntityId id = session->editor->putElement(element, projections);
        ok = id != 0;
        result.insert(QStringLiteral("elementId"), idString(id));
        if (const auto *model = dynamic_cast<const ModelElement *>(session->editor->document().find(id)))
            result.insert(QStringLiteral("nameKey"), model->nameKey());
    } else if (type == QStringLiteral("remove_element")) {
        const EntityId id = idValue(change.value(QStringLiteral("elementId")));
        const QVector<EntityId> cascade = session->editor->document().cascade(id);
        if (cascade.isEmpty())
            return failure(QStringLiteral("unknown_element"), QStringLiteral("Unknown element."));
        if (cascade.size() > 1 && !change.value(QStringLiteral("allowCascade")).toBool())
            return failure(QStringLiteral("cascade_required"), QStringLiteral("The removal requires explicit cascade permission."));
        session->editor->removeElements({id});
        QJsonArray removed;
        for (const EntityId item : cascade)
            removed.push_back(idString(item));
        result.insert(QStringLiteral("removedIds"), removed);
    } else if (type == QStringLiteral("put_projection")) {
        ElementViewSnapshot projection;
        projectionFromJson(change.value(QStringLiteral("projection")).toObject(), &projection, &message);
        ok = session->editor->putProjection(projection);
    } else if (type == QStringLiteral("remove_projection")) {
        const EntityId id = idValue(change.value(QStringLiteral("elementId")));
        const ViewId viewId = idValue(change.value(QStringLiteral("viewId")));
        const QVector<EntityId> cascade = session->editor->document().projectionCascade(viewId, {id});
        if (cascade.size() > 1 && !change.value(QStringLiteral("allowCascade")).toBool())
            return failure(QStringLiteral("cascade_required"), QStringLiteral("The projection removal requires cascade permission."));
        session->editor->removeProjections({id});
    } else if (type == QStringLiteral("set_simulation_settings")) {
        SimulationSettings settings;
        if (!simulationSettingsFromJson(change.value(QStringLiteral("settings")).toObject(), &settings, &message))
            return failure(QStringLiteral("invalid_arguments"), message);
        ok = session->editor->setSimulationSettings(settings);
    } else if (type == QStringLiteral("set_monte_carlo_settings")) {
        MonteCarloSettings settings;
        if (!monteCarloSettingsFromJson(change.value(QStringLiteral("settings")).toObject(), &settings, &message))
            return failure(QStringLiteral("invalid_arguments"), message);
        ok = session->editor->setMonteCarloSettings(settings);
    } else if (type == QStringLiteral("set_workspace")) {
        qds::io::Workspace workspace;
        workspaceFromJson(change.value(QStringLiteral("workspace")).toObject(), &workspace, &message);
        session->editor->editWorkspace(workspace);
    } else if (type == QStringLiteral("set_noise_seed")) {
        const QJsonValue seed = change.value(QStringLiteral("seed"));
        ok = session->editor->setNoiseSeed(seed.isNull() ? std::optional<quint32>()
            : std::optional<quint32>(static_cast<quint32>(seed.toDouble())));
    } else if (type == QStringLiteral("define_dimension")) {
        if (change.value(QStringLiteral("elements")).isArray()) {
            QVector<QString> elements;
            for (const QJsonValue &value : change.value(QStringLiteral("elements")).toArray())
                elements.push_back(value.toString());
            ok = session->editor->defineDimension(change.value(QStringLiteral("displayName")).toString(), elements);
        } else {
            ok = session->editor->defineDimension(change.value(QStringLiteral("displayName")).toString(),
                static_cast<std::size_t>(change.value(QStringLiteral("size")).toInt()));
        }
    } else if (type == QStringLiteral("put_macro")) {
        const MacroDefinitionData macro = macroFromJson(change.value(QStringLiteral("macro")).toObject());
        if (change.value(QStringLiteral("signature")).isObject())
            ok = session->editor->setMacro(signatureFromJson(change.value(QStringLiteral("signature")).toObject()), macro);
        else
            ok = session->editor->defineMacro(macro);
    } else if (type == QStringLiteral("remove_macro")) {
        ok = session->editor->removeMacro(signatureFromJson(change.value(QStringLiteral("signature")).toObject()));
    } else if (type == QStringLiteral("put_assertion")) {
        const ConditionalAssertionData assertion = assertionFromJson(change.value(QStringLiteral("assertion")).toObject());
        const QString nameKey = change.value(QStringLiteral("nameKey")).toString();
        ok = nameKey.isEmpty() ? session->editor->defineAssertion(assertion)
            : session->editor->setAssertion(nameKey, assertion);
    } else if (type == QStringLiteral("remove_assertion")) {
        ok = session->editor->removeAssertion(change.value(QStringLiteral("nameKey")).toString());
    } else {
        return failure(QStringLiteral("unsupported_change"), QStringLiteral("Unsupported edit change: %1").arg(type));
    }
    if (!ok)
        return failure(QStringLiteral("invalid_arguments"), QStringLiteral("The edit was rejected by the document model."));
    session->cursors.clear();
    return success({{QStringLiteral("documentId"), arguments.value(QStringLiteral("documentId"))},
        {QStringLiteral("changed"), true}, {QStringLiteral("dirty"), session->editor->isDirty()},
        {QStringLiteral("result"), result}});
}

AiToolResult AiDocumentService::validateDocument(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    QVector<ModelIssue> issues = qds::core::validateDocument(session->editor->document());
    if (arguments.value(QStringLiteral("mode")).toString(QStringLiteral("compile")) == QStringLiteral("compile") && issues.isEmpty()) {
        const QString base = session->editor->nativePath().isEmpty() ? m_workspaceRoot
            : QFileInfo(session->editor->nativePath()).absolutePath();
        const SimulationCompileResult compiled = qds::io::compileSimulationWithExternalData(session->editor->document(),
            {base, {}});
        issues = compiled.issues;
    }
    int errors = 0;
    int warnings = 0;
    for (const ModelIssue &issue : issues) {
        errors += issue.severity == IssueSeverity::Error ? 1 : 0;
        warnings += issue.severity == IssueSeverity::Warning ? 1 : 0;
    }
    return success({{QStringLiteral("valid"), errors == 0}, {QStringLiteral("errorCount"), errors},
        {QStringLiteral("warningCount"), warnings}, {QStringLiteral("issues"), issuesToJson(issues)}});
}

AiToolResult AiDocumentService::saveDocument(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    QString path = arguments.value(QStringLiteral("path")).toString();
    if (path.isEmpty())
        path = session->editor->nativePath();
    path = resolvePath(path, false, &error);
    if (path.isEmpty())
        return error;
    QString message;
    const bool overwrite = arguments.value(QStringLiteral("overwrite")).toBool();
    if (!session->editor->save(path, session->editor->workspace(), &message, overwrite)) {
        const QString code = message.contains(QStringLiteral("changed")) ? QStringLiteral("file_changed")
            : message.contains(QStringLiteral("exists")) ? QStringLiteral("file_exists") : QStringLiteral("save_failed");
        return failure(code, message);
    }
    return success(summary(arguments.value(QStringLiteral("documentId")).toString(), *session));
}

AiToolResult AiDocumentService::closeDocument(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    if (session->editor->isDirty() && !arguments.value(QStringLiteral("discardChanges")).toBool())
        return failure(QStringLiteral("unsaved_changes"), QStringLiteral("The document has unsaved changes."));
    m_sessions.remove(arguments.value(QStringLiteral("documentId")).toString());
    return success({{QStringLiteral("closed"), true}});
}

} // namespace qds::ai
