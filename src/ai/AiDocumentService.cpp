#include "AiDocumentService.h"

#include "AiJson.h"
#include <DiagramRenderer.h>
#include <core/CausalAnalysis.h>
#include <core/LoopAnalysis.h>
#include <core/UnitAnalysis.h>
#include <io/ExternalData.h>

#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonArray>
#include <QUuid>

#include <algorithm>
#include <cmath>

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

ExperimentSpec monteCarloSpec(const Document &document, const MonteCarloSettings &settings,
    const QStringList &targets)
{
    ExperimentSpec spec;
    spec.mode = ExperimentMode::MonteCarlo;
    spec.sampleCount = settings.sampleCount;
    spec.targets = targets;
    spec.distributionTables = distributionTableValues(document);
    for (const ModelElement &element : document.model().elements()) {
        const std::optional<double> value = document.scalarLiteralTargetValue(element.id());
        if (value) {
            DistributionSpec distribution = settings.parameters.value(element.nameKey(),
                DistributionSpec {DistributionKind::Fixed, {*value}});
            spec.parameters.push_back({element.nameKey(), element.displayName(), distribution});
        }
        if (element.kind() == ElementKind::Lookup) {
            const auto &lookup = static_cast<const Lookup &>(element);
            spec.lookupAlternatives.insert(element.nameKey(), lookup.alternatives());
            if (lookup.isModelParameter()) {
                LookupChoiceDistributionSpec distribution = settings.lookupParameters.value(element.nameKey(),
                    LookupChoiceDistributionSpec {FixedLookupChoice {lookup.alternatives().defaultChoiceKey()}});
                spec.lookupParameters.push_back({element.nameKey(), element.displayName(), distribution});
            }
        }
    }
    return spec;
}

QJsonObject distributionStatisticsToJson(const DistributionStatistics &stats)
{
    return {{QStringLiteral("count"), stats.count}, {QStringLiteral("mean"), stats.mean},
        {QStringLiteral("standardDeviation"), stats.standardDeviation}, {QStringLiteral("standardError"), stats.standardError},
        {QStringLiteral("minimum"), stats.minimum}, {QStringLiteral("p05"), stats.p05},
        {QStringLiteral("p25"), stats.p25}, {QStringLiteral("p50"), stats.p50},
        {QStringLiteral("p75"), stats.p75}, {QStringLiteral("p95"), stats.p95},
        {QStringLiteral("maximum"), stats.maximum}};
}

QString runStatusName(SimulationRunStatus status);

QJsonArray metricValuesToJson(const QVector<double> &values)
{
    QJsonArray result;
    for (const double value : values)
        result.push_back(std::isfinite(value) ? QJsonValue(value) : QJsonValue::Null);
    return result;
}

QJsonObject sensitivityTargetToJson(const SensitivityTargetResult &target)
{
    QJsonArray bars;
    for (const SensitivityBar &bar : target.bars) {
        bars.push_back(QJsonObject {{QStringLiteral("nameKey"), bar.nameKey}, {QStringLiteral("displayName"), bar.displayName},
            {QStringLiteral("unit"), bar.unit}, {QStringLiteral("baseInput"), bar.baseInput},
            {QStringLiteral("lowerInput"), bar.lowerInput}, {QStringLiteral("upperInput"), bar.upperInput},
            {QStringLiteral("lowerValues"), metricValuesToJson(bar.lowerValues)},
            {QStringLiteral("upperValues"), metricValuesToJson(bar.upperValues)}, {QStringLiteral("score"), bar.score}});
    }
    QJsonArray choices;
    for (const SensitivityChoiceBar &bar : target.choiceBars) {
        QJsonArray scenarios;
        for (const SensitivityChoiceScenario &scenario : bar.scenarios) {
            scenarios.push_back(QJsonObject {{QStringLiteral("choiceKey"), scenario.choiceKey},
                {QStringLiteral("displayName"), scenario.displayName}, {QStringLiteral("values"), metricValuesToJson(scenario.values)}});
        }
        choices.push_back(QJsonObject {{QStringLiteral("nameKey"), bar.nameKey}, {QStringLiteral("displayName"), bar.displayName},
            {QStringLiteral("baseChoiceKey"), bar.baseChoiceKey}, {QStringLiteral("baseChoiceDisplayName"), bar.baseChoiceDisplayName},
            {QStringLiteral("scenarios"), scenarios}});
    }
    return {{QStringLiteral("targetNameKey"), target.targetNameKey}, {QStringLiteral("targetName"), target.targetName},
        {QStringLiteral("status"), runStatusName(target.status)}, {QStringLiteral("bars"), bars},
        {QStringLiteral("choiceBars"), choices}, {QStringLiteral("issues"), issuesToJson(target.issues)}};
}

QJsonObject causalNodeToJson(const Document &document, const CausalNode &node)
{
    QJsonObject result {{QStringLiteral("elementId"), idString(node.id)}, {QStringLiteral("cycle"), node.cycle}};
    if (const auto *model = dynamic_cast<const ModelElement *>(document.find(node.id))) {
        result.insert(QStringLiteral("nameKey"), model->nameKey());
        result.insert(QStringLiteral("displayName"), model->displayName());
    }
    QJsonArray children;
    for (const CausalNode &child : node.children)
        children.push_back(causalNodeToJson(document, child));
    result.insert(QStringLiteral("children"), children);
    return result;
}

QJsonArray arrayDimensionsToJson(const ArrayValue &value)
{
    QJsonArray dimensions;
    for (const QString &dimension : value.dimensions())
        dimensions.push_back(dimension);
    return dimensions;
}

QString runStatusName(SimulationRunStatus status)
{
    switch (status) {
    case SimulationRunStatus::Completed: return QStringLiteral("completed");
    case SimulationRunStatus::Cancelled: return QStringLiteral("cancelled");
    case SimulationRunStatus::Failed: return QStringLiteral("failed");
    }
    return {};
}

QJsonObject runTargetSummary(const SimulationRun &run, const QString &nameKey)
{
    QJsonObject result {{QStringLiteral("nameKey"), nameKey}, {QStringLiteral("array"), run.isArraySeries(nameKey)}};
    if (run.isArraySeries(nameKey))
        return result;
    const QVector<double> values = run.series(nameKey);
    int count = 0;
    double sum = 0.0;
    double minimum = 0.0;
    double maximum = 0.0;
    double final = 0.0;
    for (const double value : values) {
        if (!std::isfinite(value))
            continue;
        if (count == 0) {
            minimum = value;
            maximum = value;
        } else {
            minimum = std::min(minimum, value);
            maximum = std::max(maximum, value);
        }
        ++count;
        sum += value;
        final = value;
    }
    result.insert(QStringLiteral("count"), count);
    result.insert(QStringLiteral("finalValue"), count ? QJsonValue(final) : QJsonValue::Null);
    result.insert(QStringLiteral("minimum"), count ? QJsonValue(minimum) : QJsonValue::Null);
    result.insert(QStringLiteral("maximum"), count ? QJsonValue(maximum) : QJsonValue::Null);
    result.insert(QStringLiteral("mean"), count ? QJsonValue(sum / count) : QJsonValue::Null);
    return result;
}

} // namespace

AiDocumentService::AiDocumentService(QString workspaceRoot)
    : m_workspaceRoot(QFileInfo(workspaceRoot).canonicalFilePath())
{
}

AiToolResult AiDocumentService::success(QJsonObject data, const QString &protocolVersion) const
{
    data.insert(QStringLiteral("protocolVersion"), protocolVersion);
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
    if (name == QStringLiteral("zhichangsim.list_help_topics")) return listHelpTopics(arguments);
    if (name == QStringLiteral("zhichangsim.get_help")) return getHelp(arguments);
    if (name == QStringLiteral("zhichangsim.create_document")) return createDocument();
    if (name == QStringLiteral("zhichangsim.open_document")) return openDocument(arguments);
    if (name == QStringLiteral("zhichangsim.describe_document")) return describeDocument(arguments);
    if (name == QStringLiteral("zhichangsim.list_elements")) return listElements(arguments);
    if (name == QStringLiteral("zhichangsim.get_element")) return getElement(arguments);
    if (name == QStringLiteral("zhichangsim.edit_document")) return editDocument(arguments);
    if (name == QStringLiteral("zhichangsim.validate_document")) return validateDocument(arguments);
    if (name == QStringLiteral("zhichangsim.save_document")) return saveDocument(arguments);
    if (name == QStringLiteral("zhichangsim.close_document")) return closeDocument(arguments);
    if (name == QStringLiteral("zhichangsim.run_simulation")) return runSimulation(arguments);
    if (name == QStringLiteral("zhichangsim.list_runs")) return listRuns(arguments);
    if (name == QStringLiteral("zhichangsim.describe_run")) return describeRun(arguments);
    if (name == QStringLiteral("zhichangsim.get_run_series")) return getRunSeries(arguments);
    if (name == QStringLiteral("zhichangsim.delete_run")) return deleteRun(arguments);
    if (name == QStringLiteral("zhichangsim.run_monte_carlo")) return runMonteCarlo(arguments);
    if (name == QStringLiteral("zhichangsim.describe_monte_carlo")) return describeMonteCarlo(arguments);
    if (name == QStringLiteral("zhichangsim.get_monte_carlo_cases")) return getMonteCarloCases(arguments);
    if (name == QStringLiteral("zhichangsim.delete_monte_carlo")) return deleteMonteCarlo(arguments);
    if (name == QStringLiteral("zhichangsim.run_sensitivity")) return runSensitivity(arguments);
    if (name == QStringLiteral("zhichangsim.describe_sensitivity")) return describeSensitivity(arguments);
    if (name == QStringLiteral("zhichangsim.delete_sensitivity")) return deleteSensitivity(arguments);
    if (name == QStringLiteral("zhichangsim.analyze_causes")) return analyzeCauses(arguments);
    if (name == QStringLiteral("zhichangsim.analyze_causal_chain")) return analyzeCausalChain(arguments);
    if (name == QStringLiteral("zhichangsim.analyze_loops")) return analyzeLoops(arguments);
    if (name == QStringLiteral("zhichangsim.check_units")) return checkUnits(arguments);
    if (name == QStringLiteral("zhichangsim.render_model_image")) return renderModelImage(arguments);
    return failure(QStringLiteral("invalid_arguments"), QStringLiteral("Unknown tool: %1").arg(name));
}

AiToolResult AiDocumentService::listHelpTopics(const QJsonObject &arguments)
{
    return {m_help.listTopics(arguments).data};
}

AiToolResult AiDocumentService::getHelp(const QJsonObject &arguments)
{
    return {m_help.getHelp(arguments).data};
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
    session->coordinator = std::make_unique<qds::analysis::RunCoordinator>(session->editor.get());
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
    session->coordinator = std::make_unique<qds::analysis::RunCoordinator>(session->editor.get());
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
    if (session->coordinator->isBusy())
        return failure(QStringLiteral("analysis_busy"), QStringLiteral("Cannot edit a document while its Run is active."));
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
    if (session->coordinator->isBusy())
        return failure(QStringLiteral("analysis_busy"), QStringLiteral("Cannot close a document while its Run is active."));
    if (session->editor->isDirty() && !arguments.value(QStringLiteral("discardChanges")).toBool())
        return failure(QStringLiteral("unsaved_changes"), QStringLiteral("The document has unsaved changes."));
    m_sessions.remove(arguments.value(QStringLiteral("documentId")).toString());
    return success({{QStringLiteral("closed"), true}});
}

AiToolResult AiDocumentService::runSimulation(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    if (session->coordinator->isBusy())
        return failure(QStringLiteral("analysis_busy"), QStringLiteral("A Run is already active for this document."));
    qds::analysis::RunOptions options;
    options.label = arguments.value(QStringLiteral("label")).toString();
    options.assertionsEnabled = arguments.value(QStringLiteral("assertionsEnabled")).toBool();
    if (arguments.value(QStringLiteral("settings")).isObject()) {
        SimulationSettings settings;
        QString message;
        if (!simulationSettingsFromJson(arguments.value(QStringLiteral("settings")).toObject(), &settings, &message))
            return failure(QStringLiteral("invalid_arguments"), message);
        options.settings = settings;
    }
    const QJsonObject parameters = arguments.value(QStringLiteral("parameterValues")).toObject();
    for (auto it = parameters.constBegin(); it != parameters.constEnd(); ++it)
        options.parameterValues.insert(it.key(), it.value().toDouble());
    const QJsonObject lookups = arguments.value(QStringLiteral("lookupChoices")).toObject();
    for (auto it = lookups.constBegin(); it != lookups.constEnd(); ++it)
        options.lookupChoices.insert(it.key(), it.value().toString());
    if (arguments.value(QStringLiteral("randomSeed")).isDouble())
        options.randomSeed = static_cast<quint32>(arguments.value(QStringLiteral("randomSeed")).toDouble());
    for (const QJsonValue &target : arguments.value(QStringLiteral("targets")).toArray())
        options.targets.push_back(target.toString());
    const QString base = session->editor->nativePath().isEmpty() ? m_workspaceRoot
        : QFileInfo(session->editor->nativePath()).absolutePath();
    QEventLoop loop;
    QVector<ModelIssue> preparationIssues;
    const QMetaObject::Connection issuesConnection = QObject::connect(session->coordinator.get(),
        &qds::analysis::RunCoordinator::compilationFailed, &loop,
        [&preparationIssues](const QVector<ModelIssue> &issues) { preparationIssues = issues; });
    QString message;
    const bool started = session->coordinator->start(options, base, &message);
    QObject::disconnect(issuesConnection);
    if (!started) {
        return failure(QStringLiteral("validation_failed"),
            message.isEmpty() ? QStringLiteral("Simulation preparation failed.") : message,
            {{QStringLiteral("issues"), issuesToJson(preparationIssues)}});
    }
    const std::shared_ptr<const qds::analysis::RunRequest> request = session->coordinator->activeRequest();
    std::shared_ptr<const SimulationRun> completed;
    qds::analysis::RunCoordinator *coordinator = session->coordinator.get();
    const QMetaObject::Connection finishedConnection = QObject::connect(coordinator,
        &qds::analysis::RunCoordinator::finished, &loop,
        [&completed, &loop, coordinator](std::shared_ptr<const SimulationRun> run, quint64) {
            completed = std::move(run);
            if (!coordinator->isBusy())
                loop.quit();
        });
    const QMetaObject::Connection idleConnection = QObject::connect(coordinator,
        &qds::analysis::RunCoordinator::busyChanged, &loop, [&completed, &loop](bool busy) {
            if (!busy && completed)
                loop.quit();
        });
    loop.exec();
    QObject::disconnect(finishedConnection);
    QObject::disconnect(idleConnection);
    if (!completed)
        return failure(QStringLiteral("internal_error"), QStringLiteral("The Run finished without a result."));
    QJsonObject result {{QStringLiteral("status"), runStatusName(completed->status())},
        {QStringLiteral("dirty"), session->editor->isDirty()}};
    if (completed->status() != SimulationRunStatus::Cancelled) {
        const QString runId = newId(QStringLiteral("run_"));
        session->runs.insert(runId, StoredRun {runId, completed, request});
        result.insert(QStringLiteral("runId"), runId);
        QJsonArray summaries;
        for (const QString &target : options.targets)
            summaries.push_back(runTargetSummary(*completed, target));
        result.insert(QStringLiteral("summaries"), summaries);
    }
    return success(result, QStringLiteral("qds.ai-simulation/v1"));
}

bool AiDocumentService::cancelRun(const QString &documentId)
{
    const auto session = m_sessions.constFind(documentId);
    if (session == m_sessions.constEnd() || !session.value()->coordinator->isBusy())
        return false;
    session.value()->coordinator->cancel();
    return true;
}

AiToolResult AiDocumentService::listRuns(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    QJsonArray items;
    for (auto it = session->runs.constBegin(); it != session->runs.constEnd(); ++it) {
        const StoredRun &stored = it.value();
        items.push_back(QJsonObject {{QStringLiteral("runId"), stored.id},
            {QStringLiteral("label"), stored.request->options.label},
            {QStringLiteral("status"), runStatusName(stored.run->status())},
            {QStringLiteral("definitionRevision"), static_cast<double>(stored.request->definitionRevision)},
            {QStringLiteral("outdated"), stored.request->definitionRevision != session->editor->definitionRevision()}});
    }
    return success({{QStringLiteral("items"), items}}, QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::describeRun(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const auto found = session->runs.constFind(arguments.value(QStringLiteral("runId")).toString());
    if (found == session->runs.constEnd())
        return failure(QStringLiteral("unknown_run"), QStringLiteral("Unknown Run handle."));
    const StoredRun &stored = found.value();
    QJsonObject literals;
    for (auto it = stored.request->literalValues.constBegin(); it != stored.request->literalValues.constEnd(); ++it)
        literals.insert(it.key(), it.value());
    QJsonArray choices;
    for (const SimulationRunLookupChoice &choice : stored.request->lookupChoices) {
        choices.push_back(QJsonObject {{QStringLiteral("lookupNameKey"), choice.lookupNameKey},
            {QStringLiteral("choiceKey"), choice.choiceKey}, {QStringLiteral("choiceDisplayName"), choice.choiceDisplayName}});
    }
    QJsonArray variables;
    for (const RunVariableInfo &variable : stored.run->variables()) {
        variables.push_back(QJsonObject {{QStringLiteral("nameKey"), variable.nameKey()},
            {QStringLiteral("displayName"), variable.displayName()}, {QStringLiteral("unit"), variable.unit()}});
    }
    QJsonArray summaries;
    for (const QString &target : stored.request->options.targets)
        summaries.push_back(runTargetSummary(*stored.run, target));
    return success({{QStringLiteral("runId"), stored.id}, {QStringLiteral("label"), stored.request->options.label},
        {QStringLiteral("status"), runStatusName(stored.run->status())},
        {QStringLiteral("settings"), simulationSettingsToJson(stored.run->settings())},
        {QStringLiteral("literalValues"), literals}, {QStringLiteral("lookupChoices"), choices},
        {QStringLiteral("definitionRevision"), static_cast<double>(stored.request->definitionRevision)},
        {QStringLiteral("outdated"), stored.request->definitionRevision != session->editor->definitionRevision()},
        {QStringLiteral("sampleCount"), stored.run->times().size()}, {QStringLiteral("variables"), variables},
        {QStringLiteral("summaries"), summaries}, {QStringLiteral("issues"), issuesToJson(stored.run->issues())}},
        QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::getRunSeries(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const auto found = session->runs.constFind(arguments.value(QStringLiteral("runId")).toString());
    if (found == session->runs.constEnd())
        return failure(QStringLiteral("unknown_run"), QStringLiteral("Unknown Run handle."));
    const QString target = arguments.value(QStringLiteral("target")).toString();
    const std::shared_ptr<const SimulationRun> &run = found.value().run;
    const int pageSize = arguments.value(QStringLiteral("pageSize")).toInt(200);
    const int offset = arguments.value(QStringLiteral("offset")).toInt();
    if (pageSize < 1 || pageSize > 200 || offset < 0)
        return failure(QStringLiteral("invalid_arguments"), QStringLiteral("Invalid series page."));
    const bool array = run->isArraySeries(target);
    const int size = array ? run->arraySeries(target).size() : run->series(target).size();
    if (size == 0 && !run->variables().isEmpty()) {
        bool exists = false;
        for (const RunVariableInfo &variable : run->variables())
            exists = exists || variable.nameKey() == target;
        if (!exists)
            return failure(QStringLiteral("unknown_element"), QStringLiteral("Unknown Run target."));
    }
    QJsonArray values;
    const int end = std::min(size, offset + pageSize);
    for (int index = offset; index < end; ++index) {
        const double time = run->times().value(index);
        if (array) {
            const ArrayValue &value = run->arraySeries(target)[index];
            QJsonArray shape;
            for (const std::size_t dimension : value.shape())
                shape.push_back(static_cast<double>(dimension));
            QJsonArray items;
            for (const double item : value.values())
                items.push_back(std::isfinite(item) ? QJsonValue(item) : QJsonValue::Null);
            values.push_back(QJsonObject {{QStringLiteral("time"), time},
                {QStringLiteral("dimensions"), arrayDimensionsToJson(value)}, {QStringLiteral("shape"), shape},
                {QStringLiteral("values"), items}});
        } else {
            const double value = run->series(target)[index];
            values.push_back(QJsonObject {{QStringLiteral("time"), time},
                {QStringLiteral("value"), std::isfinite(value) ? QJsonValue(value) : QJsonValue::Null}});
        }
    }
    return success({{QStringLiteral("target"), target}, {QStringLiteral("array"), array},
        {QStringLiteral("offset"), offset}, {QStringLiteral("nextOffset"), end < size ? QJsonValue(end) : QJsonValue::Null},
        {QStringLiteral("values"), values}}, QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::deleteRun(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const QString runId = arguments.value(QStringLiteral("runId")).toString();
    if (!session->runs.remove(runId))
        return failure(QStringLiteral("unknown_run"), QStringLiteral("Unknown Run handle."));
    return success({{QStringLiteral("deleted"), true}, {QStringLiteral("runId"), runId}},
        QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::runMonteCarlo(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    if (session->coordinator->isBusy())
        return failure(QStringLiteral("analysis_busy"), QStringLiteral("Another analysis is active for this document."));
    MonteCarloSettings settings = session->editor->document().monteCarloSettings();
    if (arguments.value(QStringLiteral("settings")).isObject()) {
        QString message;
        if (!monteCarloSettingsFromJson(arguments.value(QStringLiteral("settings")).toObject(), &settings, &message))
            return failure(QStringLiteral("invalid_arguments"), message);
    }
    if (arguments.value(QStringLiteral("sampleCount")).isDouble())
        settings.sampleCount = arguments.value(QStringLiteral("sampleCount")).toInt();
    if (settings.sampleCount <= 0)
        return failure(QStringLiteral("invalid_arguments"), QStringLiteral("Sample count must be positive."));
    QStringList targets;
    for (const QJsonValue &target : arguments.value(QStringLiteral("targets")).toArray())
        targets.push_back(target.toString());
    if (targets.isEmpty()) {
        for (const ModelElement &element : session->editor->document().model().elements()) {
            if (element.dimensions().isEmpty() && (element.kind() == ElementKind::Stock
                || element.kind() == ElementKind::Variable || element.kind() == ElementKind::Flow)) {
                targets.push_back(element.nameKey());
                break;
            }
        }
    }
    ExperimentSpec spec = monteCarloSpec(session->editor->document(), settings, targets);
    if (arguments.value(QStringLiteral("designSeed")).isDouble())
        spec.designSeed = static_cast<quint32>(arguments.value(QStringLiteral("designSeed")).toDouble());
    if (arguments.value(QStringLiteral("runSeed")).isDouble())
        spec.runSeed = static_cast<quint32>(arguments.value(QStringLiteral("runSeed")).toDouble());
    qds::analysis::RunOptions options;
    options.assertionsEnabled = arguments.value(QStringLiteral("assertionsEnabled")).toBool();
    const QString base = session->editor->nativePath().isEmpty() ? m_workspaceRoot
        : QFileInfo(session->editor->nativePath()).absolutePath();
    QString message;
    if (!session->coordinator->startExperiment(spec, options, base, &message))
        return failure(QStringLiteral("validation_failed"), message);
    const quint64 definitionRevision = session->editor->definitionRevision();
    QEventLoop loop;
    std::shared_ptr<const ExperimentResult> completed;
    qds::analysis::RunCoordinator *coordinator = session->coordinator.get();
    const QMetaObject::Connection connection = QObject::connect(coordinator,
        &qds::analysis::RunCoordinator::experimentFinished, &loop,
        [&completed, &loop, coordinator](std::shared_ptr<const ExperimentResult> result, quint64) {
            completed = std::move(result);
            if (!coordinator->isBusy())
                loop.quit();
        });
    const QMetaObject::Connection idleConnection = QObject::connect(coordinator,
        &qds::analysis::RunCoordinator::busyChanged, &loop, [&completed, &loop](bool busy) {
            if (!busy && completed)
                loop.quit();
        });
    loop.exec();
    QObject::disconnect(connection);
    QObject::disconnect(idleConnection);
    if (!completed)
        return failure(QStringLiteral("internal_error"), QStringLiteral("Monte Carlo finished without a result."));
    QJsonObject response {{QStringLiteral("status"), runStatusName(completed->status)},
        {QStringLiteral("runCount"), completed->runCount}, {QStringLiteral("dirty"), session->editor->isDirty()}};
    if (completed->status != SimulationRunStatus::Cancelled) {
        const QString id = newId(QStringLiteral("mc_"));
        const DistributionResult distribution = analyzeDistribution(*completed, targets);
        session->experiments.insert(id, StoredExperiment {id, completed, spec, distribution, definitionRevision});
        response.insert(QStringLiteral("experimentId"), id);
        int succeeded = 0;
        int failed = 0;
        for (const ExperimentCase &item : completed->cases) {
            succeeded += item.status == SimulationRunStatus::Completed ? 1 : 0;
            failed += item.status == SimulationRunStatus::Failed ? 1 : 0;
        }
        response.insert(QStringLiteral("successfulCases"), succeeded);
        response.insert(QStringLiteral("failedCases"), failed);
        QJsonArray summaries;
        for (const TargetDistribution &target : distribution.targets) {
            summaries.push_back(QJsonObject {{QStringLiteral("nameKey"), target.nameKey},
                {QStringLiteral("displayName"), target.displayName}, {QStringLiteral("unit"), target.unit},
                {QStringLiteral("statistics"), distributionStatisticsToJson(target.finalStatistics)}});
        }
        response.insert(QStringLiteral("summaries"), summaries);
    }
    return success(response, QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::describeMonteCarlo(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const auto found = session->experiments.constFind(arguments.value(QStringLiteral("experimentId")).toString());
    if (found == session->experiments.constEnd())
        return failure(QStringLiteral("unknown_experiment"), QStringLiteral("Unknown Monte Carlo handle."));
    const StoredExperiment &stored = found.value();
    QJsonArray targets;
    const QString selected = arguments.value(QStringLiteral("target")).toString();
    for (const TargetDistribution &target : stored.distribution.targets) {
        if (!selected.isEmpty() && selected != target.nameKey)
            continue;
        QJsonObject item {{QStringLiteral("nameKey"), target.nameKey}, {QStringLiteral("displayName"), target.displayName},
            {QStringLiteral("unit"), target.unit}, {QStringLiteral("statistics"), distributionStatisticsToJson(target.finalStatistics)}};
        if (!selected.isEmpty()) {
            QJsonArray points;
            for (const DistributionTimePoint &point : target.timePoints) {
                points.push_back(QJsonObject {{QStringLiteral("time"), point.time}, {QStringLiteral("count"), point.count},
                    {QStringLiteral("mean"), point.mean}, {QStringLiteral("p05"), point.p05},
                    {QStringLiteral("p25"), point.p25}, {QStringLiteral("p50"), point.p50},
                    {QStringLiteral("p75"), point.p75}, {QStringLiteral("p95"), point.p95}});
            }
            item.insert(QStringLiteral("timePoints"), points);
        }
        targets.push_back(item);
    }
    return success({{QStringLiteral("experimentId"), stored.id}, {QStringLiteral("status"), runStatusName(stored.result->status)},
        {QStringLiteral("runCount"), stored.result->runCount}, {QStringLiteral("targets"), targets},
        {QStringLiteral("issues"), issuesToJson(stored.distribution.issues)},
        {QStringLiteral("outdated"), stored.definitionRevision != session->editor->definitionRevision()}},
        QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::getMonteCarloCases(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const auto found = session->experiments.constFind(arguments.value(QStringLiteral("experimentId")).toString());
    if (found == session->experiments.constEnd())
        return failure(QStringLiteral("unknown_experiment"), QStringLiteral("Unknown Monte Carlo handle."));
    const int offset = arguments.value(QStringLiteral("offset")).toInt();
    const int pageSize = arguments.value(QStringLiteral("pageSize")).toInt(100);
    if (offset < 0 || pageSize < 1 || pageSize > 200)
        return failure(QStringLiteral("invalid_arguments"), QStringLiteral("Invalid Case page."));
    const QVector<ExperimentCase> &cases = found.value().result->cases;
    QJsonArray items;
    const int end = std::min(cases.size(), offset + pageSize);
    for (int index = offset; index < end; ++index) {
        const ExperimentCase &item = cases[index];
        QJsonObject values;
        for (auto it = item.values.constBegin(); it != item.values.constEnd(); ++it)
            values.insert(it.key(), it.value());
        QJsonObject summaries;
        for (auto it = item.summaries.constBegin(); it != item.summaries.constEnd(); ++it)
            summaries.insert(it.key(), it.value().finalValue);
        QJsonArray choices;
        for (const SimulationRunLookupChoice &choice : item.lookupChoices) {
            choices.push_back(QJsonObject {{QStringLiteral("lookupNameKey"), choice.lookupNameKey},
                {QStringLiteral("choiceKey"), choice.choiceKey}, {QStringLiteral("choiceDisplayName"), choice.choiceDisplayName}});
        }
        items.push_back(QJsonObject {{QStringLiteral("caseIndex"), item.caseIndex},
            {QStringLiteral("status"), runStatusName(item.status)}, {QStringLiteral("caseRunSeed"), static_cast<double>(item.caseRunSeed)},
            {QStringLiteral("values"), values}, {QStringLiteral("lookupChoices"), choices},
            {QStringLiteral("targets"), summaries}, {QStringLiteral("issues"), issuesToJson(item.issues)}});
    }
    return success({{QStringLiteral("offset"), offset},
        {QStringLiteral("nextOffset"), end < cases.size() ? QJsonValue(end) : QJsonValue::Null}, {QStringLiteral("items"), items}},
        QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::deleteMonteCarlo(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const QString id = arguments.value(QStringLiteral("experimentId")).toString();
    if (!session->experiments.remove(id))
        return failure(QStringLiteral("unknown_experiment"), QStringLiteral("Unknown Monte Carlo handle."));
    return success({{QStringLiteral("deleted"), true}, {QStringLiteral("experimentId"), id}},
        QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::runSensitivity(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    if (session->coordinator->isBusy())
        return failure(QStringLiteral("analysis_busy"), QStringLiteral("Another analysis is active for this document."));
    QStringList targets;
    for (const QJsonValue &target : arguments.value(QStringLiteral("targets")).toArray())
        targets.push_back(target.toString());
    qds::analysis::RunOptions options;
    options.assertionsEnabled = arguments.value(QStringLiteral("assertionsEnabled")).toBool();
    const QString base = session->editor->nativePath().isEmpty() ? m_workspaceRoot
        : QFileInfo(session->editor->nativePath()).absolutePath();
    QString message;
    if (!session->coordinator->startSensitivity(targets, options, base, &message))
        return failure(QStringLiteral("validation_failed"), message);
    const quint64 definitionRevision = session->editor->definitionRevision();
    QEventLoop loop;
    std::shared_ptr<const SensitivityResult> completed;
    qds::analysis::RunCoordinator *coordinator = session->coordinator.get();
    const QMetaObject::Connection connection = QObject::connect(coordinator,
        &qds::analysis::RunCoordinator::sensitivityFinished, &loop,
        [&completed, &loop, coordinator](std::shared_ptr<const SensitivityResult> result, quint64) {
            completed = std::move(result);
            if (!coordinator->isBusy())
                loop.quit();
        });
    const QMetaObject::Connection idleConnection = QObject::connect(coordinator,
        &qds::analysis::RunCoordinator::busyChanged, &loop, [&completed, &loop](bool busy) {
            if (!busy && completed)
                loop.quit();
        });
    loop.exec();
    QObject::disconnect(connection);
    QObject::disconnect(idleConnection);
    if (!completed)
        return failure(QStringLiteral("internal_error"), QStringLiteral("Sensitivity finished without a result."));
    QJsonObject response {{QStringLiteral("status"), runStatusName(completed->status)},
        {QStringLiteral("runCount"), completed->runCount}, {QStringLiteral("dirty"), session->editor->isDirty()}};
    if (completed->status != SimulationRunStatus::Cancelled) {
        const QString id = newId(QStringLiteral("sens_"));
        session->sensitivities.insert(id, StoredSensitivity {id, completed, definitionRevision});
        response.insert(QStringLiteral("sensitivityId"), id);
        QJsonArray results;
        for (const SensitivityTargetResult &target : completed->targets)
            results.push_back(sensitivityTargetToJson(target));
        response.insert(QStringLiteral("targets"), results);
    }
    return success(response, QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::describeSensitivity(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const auto found = session->sensitivities.constFind(arguments.value(QStringLiteral("sensitivityId")).toString());
    if (found == session->sensitivities.constEnd())
        return failure(QStringLiteral("unknown_analysis"), QStringLiteral("Unknown Sensitivity handle."));
    QJsonArray targets;
    for (const SensitivityTargetResult &target : found.value().result->targets)
        targets.push_back(sensitivityTargetToJson(target));
    return success({{QStringLiteral("sensitivityId"), found.value().id},
        {QStringLiteral("status"), runStatusName(found.value().result->status)},
        {QStringLiteral("runCount"), found.value().result->runCount}, {QStringLiteral("targets"), targets},
        {QStringLiteral("issues"), issuesToJson(found.value().result->issues)},
        {QStringLiteral("outdated"), found.value().definitionRevision != session->editor->definitionRevision()}},
        QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::deleteSensitivity(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const QString id = arguments.value(QStringLiteral("sensitivityId")).toString();
    if (!session->sensitivities.remove(id))
        return failure(QStringLiteral("unknown_analysis"), QStringLiteral("Unknown Sensitivity handle."));
    return success({{QStringLiteral("deleted"), true}, {QStringLiteral("sensitivityId"), id}},
        QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::analyzeCauses(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const ModelElement *target = session->editor->document().findByNameKey(arguments.value(QStringLiteral("target")).toString());
    if (!target)
        return failure(QStringLiteral("unknown_element"), QStringLiteral("Unknown causal target."));
    const CausalDirection direction = arguments.value(QStringLiteral("direction")).toString() == QStringLiteral("uses")
        ? CausalDirection::Uses : CausalDirection::Causes;
    const int maxDepth = arguments.value(QStringLiteral("maxDepth")).toInt(-1);
    const CausalNode root = causalTree(session->editor->document(), target->id(), direction, maxDepth);
    return success({{QStringLiteral("root"), causalNodeToJson(session->editor->document(), root)}},
        QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::analyzeCausalChain(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const ModelElement *source = session->editor->document().findByNameKey(arguments.value(QStringLiteral("source")).toString());
    const ModelElement *target = session->editor->document().findByNameKey(arguments.value(QStringLiteral("target")).toString());
    if (!source || !target)
        return failure(QStringLiteral("unknown_element"), QStringLiteral("Unknown causal chain endpoint."));
    const QVector<EntityId> chain = causalChain(session->editor->document(), source->id(), target->id());
    QJsonArray path;
    for (const EntityId id : chain) {
        const auto *model = static_cast<const ModelElement *>(session->editor->document().find(id));
        path.push_back(QJsonObject {{QStringLiteral("nameKey"), model->nameKey()},
            {QStringLiteral("displayName"), model->displayName()}});
    }
    return success({{QStringLiteral("path"), path}}, QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::analyzeLoops(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    EntityId selected = 0;
    if (!arguments.value(QStringLiteral("selected")).isUndefined()) {
        const ModelElement *element = session->editor->document().findByNameKey(arguments.value(QStringLiteral("selected")).toString());
        if (!element)
            return failure(QStringLiteral("unknown_element"), QStringLiteral("Unknown Loop selection."));
        selected = element->id();
    }
    const int limit = std::max(1, std::min(1000, arguments.value(QStringLiteral("resultLimit")).toInt(100)));
    const LoopAnalysisSource source = arguments.value(QStringLiteral("source")).toString() == QStringLiteral("sketch")
        ? LoopAnalysisSource::Sketch : LoopAnalysisSource::Equations;
    const LoopAnalysisResult analysis = qds::core::analyzeLoops(session->editor->document(), selected, limit, source,
        session->editor->activeViewId());
    QJsonArray loops;
    for (const ModelLoop &loop : analysis.loops) {
        QJsonArray path;
        for (const EntityId id : loop.path) {
            const auto *model = dynamic_cast<const ModelElement *>(session->editor->document().find(id));
            path.push_back(QJsonObject {{QStringLiteral("nameKey"), model ? model->nameKey() : QString()},
                {QStringLiteral("displayName"), model ? model->displayName() : QString()}});
        }
        QJsonArray links;
        for (const LoopLink &link : loop.links) {
            links.push_back(QJsonObject {{QStringLiteral("source"), idString(link.source)},
                {QStringLiteral("target"), idString(link.target)},
                {QStringLiteral("polarity"), link.polarity == LoopPolarity::Positive ? QStringLiteral("positive")
                    : link.polarity == LoopPolarity::Negative ? QStringLiteral("negative") : QStringLiteral("unknown")}});
        }
        loops.push_back(QJsonObject {{QStringLiteral("path"), path}, {QStringLiteral("links"), links},
            {QStringLiteral("polarity"), loop.polarity == LoopPolarity::Positive ? QStringLiteral("positive")
                : loop.polarity == LoopPolarity::Negative ? QStringLiteral("negative") : QStringLiteral("unknown")}});
    }
    return success({{QStringLiteral("loops"), loops}, {QStringLiteral("enumeratedLoops"), analysis.enumeratedLoops},
        {QStringLiteral("truncated"), analysis.truncated}}, QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::checkUnits(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    const QVector<ModelIssue> issues = validateUnits(session->editor->document());
    int errors = 0;
    for (const ModelIssue &issue : issues)
        errors += issue.severity == IssueSeverity::Error ? 1 : 0;
    return success({{QStringLiteral("valid"), errors == 0}, {QStringLiteral("issues"), issuesToJson(issues)}},
        QStringLiteral("qds.ai-simulation/v1"));
}

AiToolResult AiDocumentService::renderModelImage(const QJsonObject &arguments)
{
    AiToolResult error;
    Session *session = this->session(arguments, &error);
    if (!session)
        return error;
    QString format = arguments.value(QStringLiteral("format")).toString(QStringLiteral("png")).toLower();
    if (format == QStringLiteral("jpg"))
        format = QStringLiteral("jpeg");
    if (format != QStringLiteral("png") && format != QStringLiteral("jpeg"))
        return failure(QStringLiteral("invalid_arguments"), QStringLiteral("Only png and jpeg images are supported."));
    const QString requestedPath = arguments.value(QStringLiteral("path")).toString();
    const QString path = resolvePath(requestedPath, false, &error);
    if (path.isEmpty())
        return error;
    const QString suffix = QFileInfo(path).suffix().toLower();
    if ((format == QStringLiteral("png") && suffix != QStringLiteral("png"))
        || (format == QStringLiteral("jpeg") && suffix != QStringLiteral("jpg") && suffix != QStringLiteral("jpeg"))) {
        return failure(QStringLiteral("invalid_path"), QStringLiteral("The image extension does not match its format."));
    }
    if (QFileInfo::exists(path) && !arguments.value(QStringLiteral("overwrite")).toBool())
        return failure(QStringLiteral("file_exists"), QStringLiteral("The image already exists."));
    qds::render::DiagramRenderOptions options;
    options.viewId = arguments.value(QStringLiteral("viewId")).isUndefined()
        ? session->editor->activeViewId() : idValue(arguments.value(QStringLiteral("viewId")));
    for (const QJsonValue &id : arguments.value(QStringLiteral("elementIds")).toArray())
        options.elementIds.insert(idValue(id));
    options.scale = arguments.value(QStringLiteral("scale")).toDouble(2.0);
    options.width = arguments.value(QStringLiteral("width")).toInt();
    options.height = arguments.value(QStringLiteral("height")).toInt();
    if (options.width < 0 || options.height < 0 || !std::isfinite(options.scale) || options.scale <= 0.0)
        return failure(QStringLiteral("invalid_arguments"), QStringLiteral("Invalid image dimensions or scale."));
    const qds::render::DiagramRenderResult rendered = qds::render::renderDocument(session->editor->document(), options);
    if (rendered.image.isNull())
        return failure(QStringLiteral("invalid_arguments"), QStringLiteral("The requested View cannot be rendered."));
    QString message;
    if (!qds::render::writeImage(rendered.image, path, format, 90, &message))
        return failure(QStringLiteral("save_failed"), message);
    return success({{QStringLiteral("path"), path}, {QStringLiteral("format"), format},
        {QStringLiteral("width"), rendered.image.width()}, {QStringLiteral("height"), rendered.image.height()},
        {QStringLiteral("viewId"), idString(options.viewId)}, {QStringLiteral("elementCount"), rendered.elementCount},
        {QStringLiteral("byteCount"), QFileInfo(path).size()}}, QStringLiteral("qds.ai-rendering/v1"));
}

} // namespace qds::ai
