#include <core/Document.h>

#include <core/Identifier.h>
#include <core/formula/FormulaConversion.h>

#include <QSet>

#include <algorithm>
#include <unordered_set>

namespace qds::core {
namespace {

QString defaultName(ElementKind kind)
{
    switch (kind) {
    case ElementKind::Stock:
        return "Stock";
    case ElementKind::Flow:
        return "Flow";
    case ElementKind::Variable:
        return "Variable";
    case ElementKind::Data:
        return "Data";
    case ElementKind::Lookup:
        return "Lookup";
    default:
        return {};
    }
}

bool hasExplicitLineBreak(const QString &name)
{
    return name.contains(QChar('\r')) || name.contains(QChar('\n'));
}

bool mayReferenceName(const QString &source, const QString &oldName, const QString &oldNameKey)
{
    if (source.isEmpty())
        return false;
    const QString folded = source.toCaseFolded();
    return folded.contains(oldName.toCaseFolded()) || folded.contains(oldNameKey.toCaseFolded());
}

QString renameReferenceSource(const QString &source, const QString &oldName, const QVector<FormulaSymbol> &symbols,
    const FormulaReferenceRename &rename)
{
    if (!mayReferenceName(source, oldName, rename.oldNameKey))
        return source;
    return convertFormulaSource(source, symbols, FormulaConversionTarget::UserSource, &rename).text;
}

int removalRank(ElementKind kind)
{
    if (kind == ElementKind::Connector)
        return 0;
    if (kind == ElementKind::Flow)
        return 1;
    return 2;
}

bool replaceableDefinitionKind(ElementKind kind)
{
    return kind == ElementKind::Variable || kind == ElementKind::Data || kind == ElementKind::Lookup;
}

bool validLookupData(ElementKind kind, const std::optional<LookupDefinition> &lookup)
{
    if (kind == ElementKind::Lookup)
        return lookup.has_value();
    return !lookup || kind == ElementKind::Variable || kind == ElementKind::Flow;
}

bool validSimulationRangeData(const ElementData &data)
{
    if (!data.simulationRange)
        return true;
    return data.kind == ElementKind::Variable && data.dimensions.isEmpty()
        && normalizeIdentifier(trimDisplayName(data.displayName)) != QStringLiteral("noise_seed")
        && isNumericLiteralFormula(analyzeFormula(data.equation)) && data.simulationRange->isValid();
}

QVector<QString> displayDimensions(const Document &document, const QVector<QString> &keys)
{
    QVector<QString> result;
    result.reserve(keys.size());
    for (const QString &key : keys) {
        const Dimension *dimension = document.findDimensionByKey(key);
        result.push_back(dimension ? dimension->displayName : key);
    }
    return result;
}

bool validDataSeries(const Document &document, const DataSeries &series, const QVector<QString> &dimensions)
{
    QVector<QString> normalizedDimensions;
    QVector<std::size_t> shape;
    for (const QString &name : dimensions) {
        const QString normalized = normalizeIdentifier(name);
        const Dimension *dimension = document.findDimensionByKey(normalized);
        if (!dimension)
            return false;
        normalizedDimensions.push_back(normalized);
        shape.push_back(dimension->elements.size());
    }
    for (const Value &value : series.values()) {
        if (const auto *scalar = std::get_if<double>(&value)) {
            if (isMissingValue(*scalar))
                continue;
            if (!normalizedDimensions.isEmpty())
                return false;
            continue;
        }
        const ArrayValue &array = std::get<ArrayValue>(value);
        if (normalizedDimensions.isEmpty() || array.dimensions() != normalizedDimensions || array.shape() != shape)
            return false;
    }
    return true;
}

bool validDataDefinition(const Document &document, ElementKind kind, const QString &equation,
    const QVector<QString> &dimensions, const DataSeries &series)
{
    return kind != ElementKind::Data
        || ((equation.trimmed().isEmpty() || series.isEmpty()) && validDataSeries(document, series, dimensions));
}

} // namespace

Document::Document()
    : m_model(*this)
    , m_diagram(*this)
{
}

Document::Document(Document &&other) noexcept
    : m_elements(std::move(other.m_elements))
    , m_namedIndex(std::move(other.m_namedIndex))
    , m_dimensions(std::move(other.m_dimensions))
    , m_invokableIndex(std::move(other.m_invokableIndex))
    , m_macros(std::move(other.m_macros))
    , m_nextNameSuffix(std::move(other.m_nextNameSuffix))
    , m_nextId(other.m_nextId)
    , m_model(*this)
    , m_diagram(*this)
    , m_simulationSettings(other.m_simulationSettings)
{
    m_diagram.m_positions = std::move(other.m_diagram.m_positions);
    m_diagram.m_routes = std::move(other.m_diagram.m_routes);
    m_diagram.m_fontStyles = std::move(other.m_diagram.m_fontStyles);
    m_diagram.m_layerIds = std::move(other.m_diagram.m_layerIds);
    m_diagram.m_projections = std::move(other.m_diagram.m_projections);
    m_diagram.m_layers = std::move(other.m_diagram.m_layers);
    m_diagram.m_nextLayerId = other.m_diagram.m_nextLayerId;
}

Document &Document::operator=(Document &&other) noexcept
{
    if (this == &other)
        return *this;
    m_elements = std::move(other.m_elements);
    m_namedIndex = std::move(other.m_namedIndex);
    m_dimensions = std::move(other.m_dimensions);
    m_invokableIndex = std::move(other.m_invokableIndex);
    m_macros = std::move(other.m_macros);
    m_nextNameSuffix = std::move(other.m_nextNameSuffix);
    m_nextId = other.m_nextId;
    m_diagram.m_positions = std::move(other.m_diagram.m_positions);
    m_diagram.m_routes = std::move(other.m_diagram.m_routes);
    m_diagram.m_fontStyles = std::move(other.m_diagram.m_fontStyles);
    m_diagram.m_layerIds = std::move(other.m_diagram.m_layerIds);
    m_diagram.m_projections = std::move(other.m_diagram.m_projections);
    m_diagram.m_layers = std::move(other.m_diagram.m_layers);
    m_diagram.m_nextLayerId = other.m_diagram.m_nextLayerId;
    m_simulationSettings = other.m_simulationSettings;
    return *this;
}

DocumentElement *Document::findMutable(EntityId id)
{
    const auto it = m_elements.find(id);
    return it == m_elements.end() ? nullptr : it->second.get();
}

const DocumentElement *Document::find(EntityId id) const
{
    const auto it = m_elements.find(id);
    return it == m_elements.end() ? nullptr : it->second.get();
}

const ModelElement *Document::findByName(const QString &name) const
{
    return findByNameKey(normalizeIdentifier(name));
}

const ModelElement *Document::findByNameKey(const QString &nameKey) const
{
    const auto named = m_namedIndex.constFind(nameKey);
    if (named != m_namedIndex.constEnd() && named->kind == NamedKind::ModelElement)
        return dynamic_cast<const ModelElement *>(find(named->element));
    const auto invokable = m_invokableIndex.constFind(nameKey);
    if (invokable != m_invokableIndex.constEnd() && invokable->kind == InvokableKind::Lookup)
        return dynamic_cast<const ModelElement *>(find(invokable->element));
    return nullptr;
}

bool Document::isLiteralVariable(EntityId id) const
{
    const auto *element = dynamic_cast<const ModelElement *>(find(id));
    return element && element->kind() == ElementKind::Variable && element->nameKey() != QStringLiteral("noise_seed")
        && isLiteralFormula(element->formula());
}

bool Document::isScalarLiteralVariable(EntityId id) const
{
    const auto *element = dynamic_cast<const ModelElement *>(find(id));
    return element && isLiteralVariable(id) && element->dimensions().isEmpty()
        && isNumericLiteralFormula(element->formula());
}

std::optional<quint32> Document::noiseSeed() const
{
    const ModelElement *noise = findByNameKey(QStringLiteral("noise_seed"));
    const auto value = noise ? numericLiteralValue(noise->formula()) : std::nullopt;
    if (!value || *value < 0.0 || std::floor(*value) != *value || *value > 2147483647.0)
        return std::nullopt;
    return static_cast<quint32>(*value);
}

bool Document::setNoiseSeed(std::optional<quint32> seed)
{
    const ModelElement *existing = findByNameKey(QStringLiteral("noise_seed"));
    if (!seed)
        return !existing || !remove(existing->id()).isEmpty();
    if (existing && noiseSeed() == seed)
        return true;
    if (existing)
        return setEquation(existing->id(), QString::number(*seed));
    ElementData data;
    data.kind = ElementKind::Variable;
    data.displayName = QStringLiteral("NOISE SEED");
    data.equation = QString::number(*seed);
    return restore(data);
}

const Dimension *Document::findDimension(const QString &name) const
{
    return findDimensionByKey(normalizeIdentifier(name));
}

const Dimension *Document::findDimensionByKey(const QString &nameKey) const
{
    const auto found = m_namedIndex.constFind(nameKey);
    return found == m_namedIndex.constEnd() || found->kind != NamedKind::Dimension
        ? nullptr : &m_dimensions[found->dimension];
}

bool Document::defineDimension(const QString &displayName, std::size_t size)
{
    if (size == 0)
        return false;
    Dimension dimension;
    dimension.displayName = trimDisplayName(displayName);
    dimension.nameKey = normalizeIdentifier(dimension.displayName);
    dimension.elements.resize(size);
    for (std::size_t index = 0; index < size; ++index)
        dimension.elements[index].displayName = QString::number(index + 1);
    return defineDimensionData(std::move(dimension));
}

bool Document::defineDimension(const QString &displayName, const QVector<QString> &elements)
{
    Dimension dimension;
    dimension.displayName = trimDisplayName(displayName);
    dimension.nameKey = normalizeIdentifier(dimension.displayName);
    for (const QString &name : elements) {
        DimensionElement element;
        element.displayName = trimDisplayName(name);
        element.nameKey = normalizeIdentifier(element.displayName);
        dimension.elements.push_back(std::move(element));
    }
    return defineDimensionData(std::move(dimension));
}

bool Document::defineDimensionData(Dimension dimension)
{
    if (hasExplicitLineBreak(dimension.displayName) || dimension.nameKey.isEmpty()
        || isReservedIdentifier(dimension.nameKey) || dimension.elements.isEmpty() || hasName(dimension.nameKey))
        return false;
    const bool numbered = dimension.elements.front().nameKey.isEmpty();
    QSet<QString> elementNames;
    for (const DimensionElement &element : dimension.elements) {
        if (hasExplicitLineBreak(element.displayName) || numbered != element.nameKey.isEmpty())
            return false;
        if (!numbered && elementNames.contains(element.nameKey))
            return false;
        if (!numbered)
            elementNames.insert(element.nameKey);
    }
    m_namedIndex[dimension.nameKey] = {NamedKind::Dimension, 0, int(m_dimensions.size())};
    m_dimensions.push_back(std::move(dimension));
    return true;
}

bool Document::prepareMacro(MacroDefinitionData &macro) const
{
    macro.displayName = trimDisplayName(macro.displayName);
    const QString nameKey = normalizeIdentifier(macro.displayName);
    const auto invokable = m_invokableIndex.constFind(nameKey);
    if (hasExplicitLineBreak(macro.displayName) || nameKey.isEmpty() || isReservedIdentifier(nameKey)
        || m_namedIndex.contains(nameKey)
        || (invokable != m_invokableIndex.constEnd() && invokable->kind != InvokableKind::Macro))
        return false;
    QSet<QString> names;
    QSet<QString> parameters;
    bool hasDefault = false;
    for (MacroParameterData &parameter : macro.parameters) {
        parameter.displayName = trimDisplayName(parameter.displayName);
        const QString parameterKey = normalizeIdentifier(parameter.displayName);
        if (hasExplicitLineBreak(parameter.displayName) || parameterKey.isEmpty() || parameterKey == nameKey
            || names.contains(parameterKey))
            return false;
        names.insert(parameterKey);
        parameters.insert(parameterKey);
        if (parameter.defaultEquation.isEmpty()) {
            if (hasDefault)
                return false;
        } else {
            hasDefault = true;
        }
    }
    for (MacroOutputData &output : macro.outputs) {
        output.displayName = trimDisplayName(output.displayName);
        const QString outputKey = normalizeIdentifier(output.displayName);
        if (hasExplicitLineBreak(output.displayName) || outputKey.isEmpty() || outputKey == nameKey
            || names.contains(outputKey))
            return false;
        names.insert(outputKey);
    }
    QSet<QString> definitions;
    bool hasMain = false;
    for (MacroEquationData &equation : macro.equations) {
        equation.displayName = trimDisplayName(equation.displayName);
        const QString targetKey = normalizeIdentifier(equation.displayName);
        if (hasExplicitLineBreak(equation.displayName) || targetKey.isEmpty() || equation.equation.isEmpty()
            || parameters.contains(targetKey) || definitions.contains(targetKey))
            return false;
        definitions.insert(targetKey);
        hasMain = hasMain || targetKey == nameKey;
    }
    if (!hasMain)
        return false;
    for (const MacroOutputData &output : macro.outputs) {
        if (!definitions.contains(normalizeIdentifier(output.displayName)))
            return false;
    }
    return true;
}

QVector<FormulaSymbol> Document::formulaSymbols(const QVector<FormulaSymbol> &locals) const
{
    QSet<QString> localNames;
    for (const FormulaSymbol &symbol : locals)
        localNames.insert(symbol.nameKey);
    QVector<FormulaSymbol> symbols = locals;
    for (const ModelElement &element : model().elements()) {
        if (!localNames.contains(element.nameKey()))
            symbols.push_back({element.displayName(), element.nameKey()});
    }
    for (const Dimension &dimension : m_dimensions) {
        if (!localNames.contains(dimension.nameKey))
            symbols.push_back({dimension.displayName, dimension.nameKey});
        for (const DimensionElement &element : dimension.elements) {
            if (element.nameKey.isEmpty())
                continue;
            symbols.push_back({element.displayName, dimension.nameKey + QChar('.') + element.nameKey});
            symbols.push_back({dimension.displayName + QChar('.') + element.displayName,
                dimension.nameKey + QChar('.') + element.nameKey});
        }
    }
    for (const MacroDefinition &macro : macros()) {
        if (!localNames.contains(macro.nameKey()))
            symbols.push_back({macro.displayName(), macro.nameKey()});
    }
    return symbols;
}

Formula Document::makeFormula(const QString &source, const QVector<FormulaSymbol> &locals) const
{
    const QVector<FormulaSymbol> symbols = formulaSymbols(locals);
    const FormulaConversionResult user = convertFormulaSource(source, symbols, FormulaConversionTarget::UserSource);
    return analyzeFormula(user.errorPosition >= 0 ? source : user.text, symbols);
}

std::vector<ArrayElementFormula> Document::makeElementFormulas(const QVector<ArrayElementEquation> &equations,
    const QVector<FormulaSymbol> &locals) const
{
    std::vector<ArrayElementFormula> result;
    result.reserve(equations.size());
    for (const ArrayElementEquation &entry : equations)
        result.push_back(ArrayElementFormula(entry.indices, makeFormula(entry.equation, locals)));
    return result;
}

std::unique_ptr<MacroDefinition> Document::makeMacro(const MacroDefinitionData &macro)
{
    std::vector<MacroParameter> parameters;
    QVector<FormulaSymbol> previousParameters;
    for (const MacroParameterData &entry : macro.parameters) {
        parameters.emplace_back(entry.displayName, normalizeIdentifier(entry.displayName),
            makeFormula(entry.defaultEquation, previousParameters));
        previousParameters.push_back({entry.displayName, normalizeIdentifier(entry.displayName)});
    }
    QVector<FormulaSymbol> locals;
    for (const MacroParameterData &entry : macro.parameters)
        locals.push_back({entry.displayName, normalizeIdentifier(entry.displayName)});
    for (const MacroOutputData &entry : macro.outputs)
        locals.push_back({entry.displayName, normalizeIdentifier(entry.displayName)});
    for (const MacroEquationData &entry : macro.equations)
        locals.push_back({entry.displayName, normalizeIdentifier(entry.displayName)});
    std::vector<MacroEquation> equations;
    for (const MacroEquationData &entry : macro.equations) {
        equations.emplace_back(entry.displayName, normalizeIdentifier(entry.displayName),
            makeFormula(entry.equation, locals));
    }
    std::vector<MacroOutput> outputs;
    for (const MacroOutputData &entry : macro.outputs)
        outputs.emplace_back(entry.displayName, normalizeIdentifier(entry.displayName));
    return std::make_unique<MacroDefinition>(macro.displayName, normalizeIdentifier(macro.displayName),
        std::move(parameters), std::move(equations), std::move(outputs));
}

bool Document::hasMacroName(const QString &nameKey) const
{
    const auto found = m_invokableIndex.constFind(nameKey);
    return found != m_invokableIndex.constEnd() && found->kind == InvokableKind::Macro;
}

bool Document::hasName(const QString &nameKey) const
{
    return m_namedIndex.contains(nameKey) || m_invokableIndex.contains(nameKey);
}

bool Document::defineMacro(MacroDefinitionData macro)
{
    if (!prepareMacro(macro))
        return false;
    int newRequired = macro.parameters.size();
    while (newRequired > 0 && !macro.parameters[newRequired - 1].defaultEquation.isEmpty())
        --newRequired;
    const QString nameKey = normalizeIdentifier(macro.displayName);
    auto existing = m_macros.lower_bound({nameKey, 0, 1});
    while (existing != m_macros.end() && existing->first.nameKey == nameKey) {
        const MacroDefinition &candidate = *existing->second;
        if (candidate.signature().outputCount != int(macro.outputs.size()) + 1)
            continue;
        if (newRequired <= candidate.parameters().size() && candidate.requiredArguments() <= macro.parameters.size())
            return false;
        ++existing;
    }
    auto inserted = m_macros.emplace(MacroSignature {nameKey, int(macro.parameters.size()), int(macro.outputs.size()) + 1},
        makeMacro(macro));
    if (!inserted.second)
        return false;
    m_invokableIndex.insert(nameKey, {InvokableKind::Macro, 0});
    return true;
}

bool Document::setMacro(MacroDefinitionData macro)
{
    if (!prepareMacro(macro))
        return false;
    const MacroSignature signature {normalizeIdentifier(macro.displayName), int(macro.parameters.size()),
        int(macro.outputs.size()) + 1};
    const auto found = m_macros.find(signature);
    if (found == m_macros.end())
        return false;
    found->second = makeMacro(macro);
    return true;
}

bool Document::removeMacro(const MacroSignature &signature)
{
    const auto found = m_macros.find(signature);
    if (found == m_macros.end())
        return false;
    m_macros.erase(found);
    bool hasOverloads = false;
    for (const auto &entry : m_macros) {
        if (entry.first.nameKey == signature.nameKey) {
            hasOverloads = true;
            break;
        }
    }
    if (!hasOverloads)
        m_invokableIndex.remove(signature.nameKey);
    return true;
}

bool Document::updateMacro(const MacroSignature &signature, MacroDefinitionData macro)
{
    const MacroDefinition *existing = findMacroByNameKey(signature.nameKey, signature.parameterCount, signature.outputCount);
    if (!existing)
        return false;
    const MacroDefinitionData previous = existing->data();
    if (!removeMacro(signature))
        return false;
    if (defineMacro(macro))
        return true;
    defineMacro(previous);
    return false;
}

const MacroDefinition *Document::findMacro(const QString &name, int argumentCount, int outputCount) const
{
    return findMacroByNameKey(normalizeIdentifier(name), argumentCount, outputCount);
}

const MacroDefinition *Document::findMacroByNameKey(const QString &key, int argumentCount, int outputCount) const
{
    auto found = m_macros.lower_bound({key, 0, outputCount});
    while (found != m_macros.end() && found->first.nameKey == key) {
        const MacroDefinition &macro = *found->second;
        if (macro.signature().outputCount == outputCount && argumentCount >= macro.requiredArguments()
            && argumentCount <= macro.parameters().size())
            return &macro;
        ++found;
    }
    return nullptr;
}

template <typename T>
EntityId Document::insert(std::unique_ptr<T> element, Vec2 position)
{
    const EntityId id = element->id();
    const ElementKind kind = element->kind();
    if (id == 0 || m_elements.count(id))
        return 0;
    if (auto *model = dynamic_cast<ModelElement *>(element.get())) {
        if (model->nameKey().isEmpty()
            || (isReservedIdentifier(model->nameKey()) && !isConfigurationIdentifier(model->nameKey()))
            || hasName(model->nameKey()))
            return 0;
        if (kind == ElementKind::Lookup)
            m_invokableIndex.insert(model->nameKey(), {InvokableKind::Lookup, id});
        else
            m_namedIndex.insert(model->nameKey(), {NamedKind::ModelElement, id, -1});
        }
    m_elements.emplace(id, std::move(element));
    m_diagram.m_projections.insert(id);
    m_diagram.m_positions[id] = position;
    if (kind == ElementKind::Flow || kind == ElementKind::Connector) {
        Route route;
        if (kind == ElementKind::Flow)
            route.mode = RouteMode::Straight;
        m_diagram.m_routes[id] = route;
    }
    return id;
}

bool Document::validLayerName(LayerId id, const QString &name) const
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return false;
    for (const LayerData &layer : m_diagram.m_layers) {
        if (layer.id != id && layer.name.compare(trimmed, Qt::CaseInsensitive) == 0)
            return false;
    }
    return true;
}

LayerId Document::createLayer(const QString &name)
{
    QString candidate = name.trimmed();
    if (!validLayerName(0, candidate))
        return 0;
    const LayerId id = m_diagram.m_nextLayerId++;
    m_diagram.m_layers.prepend({id, candidate, true, true, false});
    return id;
}

bool Document::restoreLayer(const LayerData &data, int index)
{
    if (data.id == 0 || !validLayerName(data.id, data.name))
        return false;
    const int current = m_diagram.layerIndex(data.id);
    if (current < 0 && data.id != kDefaultLayerId) {
        for (const LayerData &layer : m_diagram.m_layers) {
            if (layer.id == data.id)
                return false;
        }
    }
    LayerData normalized = data;
    normalized.name = normalized.name.trimmed();
    if (current >= 0) {
        m_diagram.m_layers.removeAt(current);
        const int target = index < 0 ? current : std::min(index, m_diagram.m_layers.size());
        m_diagram.m_layers.insert(target, normalized);
        m_diagram.m_nextLayerId = std::max(m_diagram.m_nextLayerId, data.id + 1);
        return true;
    }
    const int target = index < 0 ? m_diagram.m_layers.size() : std::clamp(index, 0, m_diagram.m_layers.size());
    m_diagram.m_layers.insert(target, normalized);
    m_diagram.m_nextLayerId = std::max(m_diagram.m_nextLayerId, data.id + 1);
    return true;
}

bool Document::renameLayer(LayerId id, const QString &name)
{
    const int index = m_diagram.layerIndex(id);
    if (index < 0 || !validLayerName(id, name))
        return false;
    m_diagram.m_layers[index].name = name.trimmed();
    return true;
}

bool Document::setLayerState(LayerId id, bool visible, bool selectable, bool locked)
{
    LayerData *layer = nullptr;
    for (LayerData &candidate : m_diagram.m_layers) {
        if (candidate.id == id)
            layer = &candidate;
    }
    if (!layer)
        return false;
    layer->visible = visible;
    layer->selectable = selectable;
    layer->locked = locked;
    return true;
}

bool Document::moveLayer(LayerId id, int newIndex)
{
    const int oldIndex = m_diagram.layerIndex(id);
    if (oldIndex < 0 || newIndex < 0 || newIndex >= m_diagram.m_layers.size() || oldIndex == newIndex)
        return false;
    const LayerData layer = m_diagram.m_layers.takeAt(oldIndex);
    m_diagram.m_layers.insert(newIndex, layer);
    return true;
}

bool Document::removeLayer(LayerId id)
{
    const int index = m_diagram.layerIndex(id);
    if (index < 0 || id == kDefaultLayerId)
        return false;
    for (EntityId element : m_diagram.m_projections) {
        if (m_diagram.layerId(element) == id)
            m_diagram.m_layerIds.erase(element);
    }
    m_diagram.m_layers.removeAt(index);
    return true;
}

bool Document::setElementLayer(EntityId id, LayerId layerId)
{
    if (!m_diagram.isProjected(id) || !m_diagram.findLayer(layerId))
        return false;
    if (layerId == kDefaultLayerId)
        m_diagram.m_layerIds.erase(id);
    else
        m_diagram.m_layerIds[id] = layerId;
    return true;
}

QVector<EntityId> Document::projectionCascade(const QVector<EntityId> &ids) const
{
    std::unordered_set<EntityId> included;
    QVector<EntityId> pending;
    for (EntityId id : ids) {
        if (m_diagram.isProjected(id))
            pending.push_back(id);
    }
    for (int index = 0; index < pending.size(); ++index) {
        const EntityId current = pending[index];
        if (!included.insert(current).second)
            continue;
        for (const DocumentElement &element : m_diagram.projectedElements()) {
            if (element.kind() == ElementKind::Flow) {
                const Flow &flow = static_cast<const Flow &>(element);
                if (flow.endpoints().from == current || flow.endpoints().to == current)
                    pending.push_back(element.id());
            } else if (element.kind() == ElementKind::Connector) {
                const Connector &connector = static_cast<const Connector &>(element);
                if (connector.from() == current || connector.to() == current)
                    pending.push_back(element.id());
            }
        }
    }
    QVector<EntityId> removed(included.begin(), included.end());
    std::sort(removed.begin(), removed.end(), [this](EntityId left, EntityId right) {
        const int leftRank = removalRank(find(left)->kind());
        const int rightRank = removalRank(find(right)->kind());
        return leftRank != rightRank ? leftRank < rightRank : left < right;
    });
    return removed;
}

bool Document::removeProjection(EntityId id)
{
    if (!m_diagram.isProjected(id))
        return false;
    const QVector<EntityId> affected = projectionCascade({id});
    for (EntityId removed : affected) {
        if (!find(removed) || !m_diagram.isProjected(removed))
            continue;
        const ElementKind kind = find(removed)->kind();
        if (kind == ElementKind::Connector || kind == ElementKind::Comment || kind == ElementKind::LoopIdentifier) {
            remove(removed);
            continue;
        }
        m_diagram.m_projections.erase(removed);
        m_diagram.m_positions.erase(removed);
        m_diagram.m_routes.erase(removed);
        m_diagram.m_fontStyles.erase(removed);
        m_diagram.m_layerIds.erase(removed);
    }
    return true;
}

bool Document::addProjection(EntityId id, Vec2 position, LayerId layerId)
{
    if (!find(id) || m_diagram.isProjected(id) || !m_diagram.findLayer(layerId))
        return false;
    if (const auto *flow = dynamic_cast<const Flow *>(find(id))) {
        if (!m_diagram.isProjected(flow->endpoints().from) || !m_diagram.isProjected(flow->endpoints().to))
            return false;
    }
    if (const auto *connector = dynamic_cast<const Connector *>(find(id))) {
        if (!m_diagram.isProjected(connector->from()) || !m_diagram.isProjected(connector->to()))
            return false;
    }
    m_diagram.m_projections.insert(id);
    m_diagram.m_positions[id] = position;
    if (find(id)->kind() == ElementKind::Flow || find(id)->kind() == ElementKind::Connector) {
        Route route = find(id)->kind() == ElementKind::Connector ? defaultConnectorRoute() : Route {};
        m_diagram.m_routes[id] = route;
    }
    return setElementLayer(id, layerId);
}

EntityId Document::findConnector(EntityId from, EntityId to) const
{
    for (const DocumentElement &element : elements()) {
        if (element.kind() != ElementKind::Connector)
            continue;
        const Connector &connector = static_cast<const Connector &>(element);
        if (connector.from() == from && connector.to() == to)
            return element.id();
    }
    return 0;
}

EntityId Document::createVariable(ElementKind kind, Vec2 position)
{
    if (kind != ElementKind::Stock && kind != ElementKind::Variable && kind != ElementKind::Data)
        return 0;
    std::unique_ptr<ModelElement> variable;
    if (kind == ElementKind::Stock)
        variable = std::make_unique<Stock>(m_nextId++);
    else if (kind == ElementKind::Data)
        variable = std::make_unique<DataVariable>(m_nextId++);
    else
        variable = std::make_unique<Variable>(m_nextId++, kind);
    const QString name = uniqueName(kind);
    variable->setName(name, normalizeIdentifier(name));
    return insert(std::move(variable), position);
}

EntityId Document::createLookup(Vec2 position)
{
    auto lookup = std::make_unique<Lookup>(m_nextId++);
    const QString name = uniqueName(ElementKind::Lookup);
    lookup->setName(name, normalizeIdentifier(name));
    lookup->setLookup(LookupDefinition::create({0.0, 1.0}, {0.0, 1.0}, LookupKind::Continuous));
    return insert(std::move(lookup), position);
}

EntityId Document::createFlow(EntityId from, EntityId to)
{
    if (!validFlowConnection(0, from, to))
        return 0;
    auto flow = std::make_unique<Flow>(m_nextId++);
    const QString name = uniqueName(ElementKind::Flow);
    flow->setName(name, normalizeIdentifier(name));
    flow->setEndpoints({from, to});
    const Vec2 source = diagram().position(from);
    const Vec2 target = diagram().position(to);
    return insert(std::move(flow), {(source.x + target.x) / 2.0, (source.y + target.y) / 2.0});
}

EntityId Document::createConnector(EntityId from, EntityId to, ConnectorPolarity polarity)
{
    if (!validConnectorConnection(0, from, to))
        return 0;
    auto connector = std::make_unique<Connector>(m_nextId++);
    connector->setEndpoints(from, to);
    connector->setAnnotations(polarity, false);
    const EntityId id = insert(std::move(connector), {});
    if (id != 0)
        m_diagram.m_routes[id] = defaultConnectorRoute();
    return id;
}

EntityId Document::createCloud(Vec2 position)
{
    return insert(std::make_unique<Cloud>(m_nextId++), position);
}

EntityId Document::createComment(const QString &text, Vec2 position)
{
    auto comment = std::make_unique<Comment>(m_nextId++);
    comment->setContent(text);
    return insert(std::move(comment), position);
}

EntityId Document::createLoopIdentifier(LoopKind kind, LoopDirection direction, QString name, Vec2 position)
{
    int serial = 1;
    for (const DocumentElement &element : elements()) {
        const auto *loop = dynamic_cast<const LoopIdentifier *>(&element);
        if (loop && loop->loopKind() == kind)
            serial = std::max(serial, loop->serial() + 1);
    }
    auto loop = std::make_unique<LoopIdentifier>(m_nextId++);
    loop->setData(kind, direction, std::move(name), serial);
    return insert(std::move(loop), position);
}

void Document::renumberLoops(LoopKind kind)
{
    QVector<LoopIdentifier *> loops;
    for (const DocumentElement &element : elements()) {
        auto *loop = dynamic_cast<LoopIdentifier *>(findMutable(element.id()));
        if (loop && loop->loopKind() == kind)
            loops.push_back(loop);
    }
    std::sort(loops.begin(), loops.end(), [](const LoopIdentifier *left, const LoopIdentifier *right) {
        return left->serial() != right->serial() ? left->serial() < right->serial() : left->id() < right->id();
    });
    for (int index = 0; index < loops.size(); ++index)
        loops[index]->setSerial(index + 1);
}

QVector<EntityId> Document::cascade(EntityId id) const
{
    if (!find(id))
        return {};
    std::unordered_set<EntityId> included;
    QVector<EntityId> pending {id};
    for (std::size_t index = 0; index < pending.size(); ++index) {
        const EntityId current = pending[index];
        if (!included.insert(current).second)
            continue;
        for (const DocumentElement &element : elements()) {
            if (element.kind() == ElementKind::Flow) {
                const Flow &flow = static_cast<const Flow &>(element);
                if (flow.endpoints().from == current || flow.endpoints().to == current)
                    pending.push_back(element.id());
            } else if (element.kind() == ElementKind::Connector) {
                const Connector &connector = static_cast<const Connector &>(element);
                if (connector.from() == current || connector.to() == current)
                    pending.push_back(element.id());
            }
        }
    }
    QVector<EntityId> removed(included.begin(), included.end());
    std::sort(removed.begin(), removed.end(), [this](EntityId left, EntityId right) {
        const int leftRank = removalRank(find(left)->kind());
        const int rightRank = removalRank(find(right)->kind());
        return leftRank != rightRank ? leftRank < rightRank : left < right;
    });
    return removed;
}

QVector<EntityId> Document::remove(EntityId id)
{
    const QVector<EntityId> removed = cascade(id);
    QVector<LoopKind> affectedLoopKinds;
    for (EntityId removedId : removed) {
        const auto *loop = dynamic_cast<const LoopIdentifier *>(find(removedId));
        if (loop && !affectedLoopKinds.contains(loop->loopKind()))
            affectedLoopKinds.push_back(loop->loopKind());
    }
    for (EntityId removedId : removed) {
        if (auto *model = dynamic_cast<ModelElement *>(findMutable(removedId))) {
            if (model->kind() == ElementKind::Lookup)
                m_invokableIndex.remove(model->nameKey());
            else
                m_namedIndex.remove(model->nameKey());
                }
        m_elements.erase(removedId);
        m_diagram.m_positions.erase(removedId);
        m_diagram.m_routes.erase(removedId);
        m_diagram.m_fontStyles.erase(removedId);
        m_diagram.m_layerIds.erase(removedId);
        m_diagram.m_projections.erase(removedId);
    }
    for (LoopKind kind : affectedLoopKinds)
        renumberLoops(kind);
    return removed;
}

std::optional<ElementData> Document::capture(EntityId id) const
{
    const DocumentElement *element = find(id);
    if (!element)
        return std::nullopt;
    ElementData data;
    data.id = id;
    data.kind = element->kind();
    data.projected = diagram().isProjected(id);
    if (data.projected) {
        data.position = diagram().position(id);
        data.route = diagram().route(id);
        data.font = diagram().fontStyle(id);
        data.layerId = diagram().layerId(id);
    } else {
        data.layerId = 0;
    }
    if (auto *model = dynamic_cast<const ModelElement *>(element)) {
        data.displayName = model->displayName();
        data.equation = model->equation();
        data.dimensions = displayDimensions(*this, model->dimensions());
        data.elementEquations = model->elementEquationData();
        data.unit = model->unit();
        data.comment = model->comment();
        data.lookup = model->lookup();
        data.simulationRange = model->simulationRange();
        if (const auto *dataVariable = dynamic_cast<const DataVariable *>(model)) {
            data.dataInterpolation = dataVariable->interpolationMode();
            data.rawSeries = dataVariable->rawSeries();
        }
    }
    if (const auto *stock = dynamic_cast<const Stock *>(element))
        data.initialEquation = stock->initialEquation();
    if (auto *comment = dynamic_cast<const Comment *>(element))
        data.content = comment->content();
    if (const auto *loop = dynamic_cast<const LoopIdentifier *>(element)) {
        data.loopKind = loop->loopKind();
        data.loopDirection = loop->direction();
        data.loopName = loop->name();
        data.loopSerial = loop->serial();
    }
    if (auto *flow = dynamic_cast<const Flow *>(element))
        data.flowEndpoints = flow->endpoints();
    if (auto *connector = dynamic_cast<const Connector *>(element)) {
        data.from = connector->from();
        data.to = connector->to();
        data.polarity = connector->polarity();
        data.delayMark = connector->hasDelayMark();
    }
    return data;
}

std::unique_ptr<DocumentElement> Document::makeElement(const ElementData &data, EntityId id, bool replacing)
{
    const QString normalized = normalizeIdentifier(data.displayName);
    if (data.kind <= ElementKind::Lookup && (hasExplicitLineBreak(data.displayName)
            || normalized.isEmpty() || (replacing ? !validRename(id, data.displayName) : hasName(normalized))
            || !validArrayData(data.dimensions, data.elementEquations,
                data.kind == ElementKind::Stock ? data.initialEquation : data.equation)))
        return nullptr;
    if ((data.kind == ElementKind::LoopIdentifier && data.loopSerial <= 0)
        || (data.kind != ElementKind::LoopIdentifier && data.loopSerial != 0))
        return nullptr;
    if ((data.projected && !m_diagram.findLayer(data.layerId))
        || (!data.projected && (data.layerId != 0
            || (data.kind > ElementKind::Lookup && data.kind != ElementKind::Cloud
                && data.kind != ElementKind::Connector))))
        return nullptr;
    if (!validFontData(data.kind, data.font) || !validLookupData(data.kind, data.lookup)
        || !validSimulationRangeData(data)
        || !validDataDefinition(*this, data.kind, data.equation, data.dimensions, data.rawSeries))
        return nullptr;
    if ((data.kind == ElementKind::Flow || data.kind == ElementKind::Connector)
        && !validRouteData(data.kind, data.route))
        return nullptr;
    std::unique_ptr<DocumentElement> element;
    if (data.kind == ElementKind::Flow) {
        if (!validFlowConnection(id, data.flowEndpoints.from, data.flowEndpoints.to))
            return nullptr;
        auto flow = std::make_unique<Flow>(id);
        flow->setEndpoints(data.flowEndpoints);
        element = std::move(flow);
    } else if (data.kind == ElementKind::Connector) {
        if (!validConnectorConnection(id, data.from, data.to))
            return nullptr;
        auto connector = std::make_unique<Connector>(id);
        connector->setEndpoints(data.from, data.to);
        connector->setAnnotations(data.polarity, data.delayMark);
        element = std::move(connector);
    } else if (data.kind == ElementKind::Cloud) {
        element = std::make_unique<Cloud>(id);
    } else if (data.kind == ElementKind::Comment) {
        element = std::make_unique<Comment>(id);
    } else if (data.kind == ElementKind::LoopIdentifier) {
        auto loop = std::make_unique<LoopIdentifier>(id);
        loop->setData(data.loopKind, data.loopDirection, data.loopName, data.loopSerial);
        element = std::move(loop);
    } else if (data.kind == ElementKind::Stock) {
        element = std::make_unique<Stock>(id);
    } else if (data.kind == ElementKind::Data) {
        element = std::make_unique<DataVariable>(id);
    } else if (data.kind == ElementKind::Lookup) {
        element = std::make_unique<Lookup>(id);
    } else if (data.kind <= ElementKind::Lookup) {
        element = std::make_unique<Variable>(id, data.kind);
    } else {
        return nullptr;
    }
    if (auto *model = dynamic_cast<ModelElement *>(element.get())) {
        const QString displayName = trimDisplayName(data.displayName);
        model->setName(displayName, normalizeIdentifier(displayName));
        QVector<QString> dimensions = data.dimensions;
        for (QString &name : dimensions)
            name = normalizeIdentifier(name);
        model->setFormulaData(makeFormula(data.equation), std::move(dimensions),
            makeElementFormulas(data.elementEquations));
        model->setUnit(data.unit);
        model->setComment(data.comment);
        model->setLookup(data.lookup);
        model->setSimulationRange(data.simulationRange);
        if (auto *stock = dynamic_cast<Stock *>(element.get()))
            stock->setInitialEquation(makeFormula(data.initialEquation));
        if (auto *dataVariable = dynamic_cast<DataVariable *>(element.get())) {
            dataVariable->setInterpolationMode(data.dataInterpolation);
            dataVariable->setRawSeries(data.rawSeries);
        }
    }
    if (auto *comment = dynamic_cast<Comment *>(element.get()))
        comment->setContent(data.content);
    return element;
}

bool Document::restore(const ElementData &data)
{
    const EntityId id = data.id == 0 ? m_nextId++ : data.id;
    if (find(id))
        return false;
    Route route = data.route;
    if (data.kind == ElementKind::Connector && !route.manual && route.mode == RouteMode::Bezier) {
        const bool locked = route.locked;
        route = defaultConnectorRoute();
        route.locked = locked;
    }
    ElementData normalized = data;
    normalized.route = route;
    std::unique_ptr<DocumentElement> element = makeElement(normalized, id, false);
    if (!element)
        return false;
    if (insert(std::move(element), data.position) == 0)
        return false;
    if (!data.projected) {
        m_diagram.m_projections.erase(id);
        m_diagram.m_positions.erase(id);
        m_diagram.m_routes.erase(id);
        m_diagram.m_layerIds.erase(id);
    } else {
        setFontStyle(id, data.font);
        setElementLayer(id, data.layerId);
    }
    if (data.kind == ElementKind::Flow || data.kind == ElementKind::Connector)
        m_diagram.m_routes[id] = route;
    return true;
}

bool Document::replaceDefinition(const ElementData &data)
{
    const ModelElement *current = dynamic_cast<const ModelElement *>(find(data.id));
    if (!current || !replaceableDefinitionKind(current->kind()) || !replaceableDefinitionKind(data.kind)
        || current->kind() == data.kind)
        return false;
    std::unique_ptr<DocumentElement> replacement = makeElement(data, data.id, true);
    if (!replacement)
        return false;
    const QString oldName = current->displayName();
    const QString oldKey = current->nameKey();
    if (current->kind() == ElementKind::Lookup)
        m_invokableIndex.remove(oldKey);
    else
        m_namedIndex.remove(oldKey);
    m_elements[data.id] = std::move(replacement);
    const auto *model = dynamic_cast<const ModelElement *>(find(data.id));
    if (data.kind == ElementKind::Lookup)
        m_invokableIndex.insert(model->nameKey(), {InvokableKind::Lookup, data.id});
    else
        m_namedIndex.insert(model->nameKey(), {NamedKind::ModelElement, data.id, -1});
    if (data.projected) {
        m_diagram.m_positions[data.id] = data.position;
        m_diagram.m_projections.insert(data.id);
        setFontStyle(data.id, data.font);
        setElementLayer(data.id, data.layerId);
    } else {
        m_diagram.m_projections.erase(data.id);
        m_diagram.m_positions.erase(data.id);
        m_diagram.m_routes.erase(data.id);
        m_diagram.m_fontStyles.erase(data.id);
        m_diagram.m_layerIds.erase(data.id);
    }
    if (oldName != model->displayName())
        updateReferences(data.id, oldName, model->displayName());
    return true;
}

bool Document::apply(const ElementData &data)
{
    DocumentElement *element = findMutable(data.id);
    if (!element)
        return restore(data);
    if (element->kind() != data.kind)
        return replaceDefinition(data);
    if ((data.kind == ElementKind::LoopIdentifier && data.loopSerial <= 0)
        || (data.kind != ElementKind::LoopIdentifier && data.loopSerial != 0))
        return false;
    if ((data.projected && !m_diagram.findLayer(data.layerId))
        || (!data.projected && (data.layerId != 0
            || (data.kind > ElementKind::Lookup && data.kind != ElementKind::Cloud
                && data.kind != ElementKind::Connector))))
        return false;
    if (!validFontData(data.kind, data.font)
        || !validLookupData(data.kind, data.lookup) || !validSimulationRangeData(data))
        return false;
    if ((data.kind == ElementKind::Flow || data.kind == ElementKind::Connector)
        && !validRouteData(data.kind, data.route))
        return false;
    if (dynamic_cast<ModelElement *>(element)
        && (!validArrayData(data.dimensions, data.elementEquations,
                data.kind == ElementKind::Stock ? data.initialEquation : data.equation)
            || !validRename(data.id, data.displayName)
            || !validDataDefinition(*this, data.kind, data.equation, data.dimensions, data.rawSeries)))
        return false;
    if (dynamic_cast<Flow *>(element)
        && !validFlowConnection(data.id, data.flowEndpoints.from, data.flowEndpoints.to))
        return false;
    if (dynamic_cast<Connector *>(element) && !validConnectorConnection(data.id, data.from, data.to))
        return false;

    if (auto *model = dynamic_cast<ModelElement *>(element)) {
        rename(data.id, data.displayName);
        QVector<QString> dimensions = data.dimensions;
        for (QString &name : dimensions)
            name = normalizeIdentifier(name);
        model->setFormulaData(makeFormula(data.equation), std::move(dimensions),
            makeElementFormulas(data.elementEquations));
        model->setUnit(data.unit);
        model->setComment(data.comment);
        model->setLookup(data.lookup);
        model->setSimulationRange(data.simulationRange);
        if (auto *stock = dynamic_cast<Stock *>(element))
            stock->setInitialEquation(makeFormula(data.initialEquation));
        if (auto *dataVariable = dynamic_cast<DataVariable *>(element)) {
            dataVariable->setInterpolationMode(data.dataInterpolation);
            dataVariable->setRawSeries(data.rawSeries);
        }
    }
    if (auto *comment = dynamic_cast<Comment *>(element))
        comment->setContent(data.content);
    if (auto *loop = dynamic_cast<LoopIdentifier *>(element))
        loop->setData(data.loopKind, data.loopDirection, data.loopName, data.loopSerial);
    if (auto *flow = dynamic_cast<Flow *>(element)) {
        if (flow->endpoints() != data.flowEndpoints)
            reconnectFlow(data.id, data.flowEndpoints.from, data.flowEndpoints.to);
    }
    if (auto *connector = dynamic_cast<Connector *>(element)) {
        if (connector->from() != data.from || connector->to() != data.to)
            reconnectConnector(data.id, data.from, data.to);
        connector->setAnnotations(data.polarity, data.delayMark);
    }
    if (data.projected) {
        if (!m_diagram.isProjected(data.id))
            addProjection(data.id, data.position, data.layerId);
        setPosition(data.id, data.position);
        setFontStyle(data.id, data.font);
        setElementLayer(data.id, data.layerId);
        if (data.kind == ElementKind::Flow || data.kind == ElementKind::Connector)
            setRoute(data.id, data.route);
    } else if (m_diagram.isProjected(data.id)) {
        m_diagram.m_projections.erase(data.id);
        m_diagram.m_positions.erase(data.id);
        m_diagram.m_routes.erase(data.id);
        m_diagram.m_fontStyles.erase(data.id);
        m_diagram.m_layerIds.erase(data.id);
    }
    return true;
}

bool Document::canRename(EntityId id, const QString &displayName) const
{
    return validRename(id, displayName);
}

bool Document::validRename(EntityId id, const QString &displayName) const
{
    if (!dynamic_cast<const ModelElement *>(find(id)))
        return false;
    const QString trimmed = trimDisplayName(displayName);
    if (static_cast<const ModelElement *>(find(id))->displayName() == trimmed)
        return true;
    const QString normalized = normalizeIdentifier(trimmed);
    if (hasExplicitLineBreak(trimmed) || normalized.isEmpty() || isReservedIdentifier(normalized))
        return false;
    const auto named = m_namedIndex.constFind(normalized);
    if (named != m_namedIndex.constEnd()
        && (named->kind != NamedKind::ModelElement || named->element != id))
        return false;
    const auto invokable = m_invokableIndex.constFind(normalized);
    return invokable == m_invokableIndex.constEnd()
        || (invokable->kind == InvokableKind::Lookup && invokable->element == id);
}

bool Document::rename(EntityId id, const QString &displayName)
{
    if (!validRename(id, displayName))
        return false;
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    const QString trimmed = trimDisplayName(displayName);
    const QString normalized = normalizeIdentifier(trimmed);
    if (model->displayName() == trimmed)
        return true;
    const QString oldName = model->displayName();
    if (model->kind() == ElementKind::Lookup)
        m_invokableIndex.remove(model->nameKey());
    else
        m_namedIndex.remove(model->nameKey());
    model->setName(trimmed, normalized);
    if (model->kind() == ElementKind::Lookup)
        m_invokableIndex.insert(normalized, {InvokableKind::Lookup, id});
    else
        m_namedIndex.insert(normalized, {NamedKind::ModelElement, id, -1});
    updateReferences(id, oldName, trimmed);
    return true;
}

bool Document::setEquation(EntityId id, const QString &equation)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model || model->kind() == ElementKind::Stock || model->kind() == ElementKind::Lookup)
        return false;
    if (const auto *data = dynamic_cast<const DataVariable *>(model)) {
        if (!validDataDefinition(*this, ElementKind::Data, equation,
                displayDimensions(*this, model->dimensions()), data->rawSeries()))
            return false;
    }
    model->setEquation(makeFormula(equation));
    return true;
}

bool Document::setInitialEquation(EntityId id, const QString &equation)
{
    auto *stock = dynamic_cast<Stock *>(findMutable(id));
    if (!stock)
        return false;
    stock->setInitialEquation(makeFormula(equation));
    return true;
}

bool Document::setDimensions(EntityId id, const QVector<QString> &dimensions)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model || model->kind() == ElementKind::Lookup)
        return false;
    if (!validArrayData(dimensions, {}, model->kind() == ElementKind::Stock
            ? static_cast<Stock *>(model)->initialEquation() : model->equation()))
        return false;
    if (const auto *data = dynamic_cast<const DataVariable *>(model)) {
        if (!validDataSeries(*this, data->rawSeries(), dimensions))
            return false;
    }
    QVector<QString> keys;
    keys.reserve(dimensions.size());
    for (const QString &name : dimensions)
        keys.push_back(normalizeIdentifier(name));
    model->setDimensions(std::move(keys));
    return true;
}

bool Document::setElementEquation(EntityId id, const QVector<std::size_t> &indices, const QString &equation)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model)
        return false;
    QVector<ArrayElementEquation> updated = model->elementEquationData();
    const auto found = std::find_if(updated.begin(), updated.end(), [&indices](const ArrayElementEquation &entry) {
        return entry.indices == indices;
    });
    if (found == updated.end())
        updated.push_back({indices, equation});
    else
        found->equation = equation;
    if (!validArrayData(model->dimensions(), updated, {}))
        return false;
    model->setElementEquations(makeElementFormulas(updated));
    return true;
}

bool Document::setUnit(EntityId id, const QString &unit)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model)
        return false;
    model->setUnit(unit);
    return true;
}

bool Document::setComment(EntityId id, const QString &comment)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model)
        return false;
    model->setComment(comment);
    return true;
}

bool Document::setDataInterpolationMode(EntityId id, DataInterpolationMode mode)
{
    auto *data = dynamic_cast<DataVariable *>(findMutable(id));
    if (!data)
        return false;
    data->setInterpolationMode(mode);
    return true;
}

bool Document::setRawSeries(EntityId id, const DataSeries &series)
{
    auto *data = dynamic_cast<DataVariable *>(findMutable(id));
    if (!data || !validDataDefinition(*this, ElementKind::Data, data->equation(),
            displayDimensions(*this, data->dimensions()), series))
        return false;
    data->setRawSeries(series);
    return true;
}

bool Document::setDataDefinition(EntityId id, const QString &equation, DataInterpolationMode mode, const DataSeries &series)
{
    auto *data = dynamic_cast<DataVariable *>(findMutable(id));
    if (!data || !validDataDefinition(*this, ElementKind::Data, equation,
            displayDimensions(*this, data->dimensions()), series))
        return false;
    data->setEquation(makeFormula(equation));
    data->setInterpolationMode(mode);
    data->setRawSeries(series);
    return true;
}

bool Document::setCommentContent(EntityId id, const QString &content)
{
    auto *comment = dynamic_cast<Comment *>(findMutable(id));
    if (!comment)
        return false;
    comment->setContent(content);
    return true;
}

bool Document::setLoopIdentifier(EntityId id, LoopKind kind, LoopDirection direction, const QString &name)
{
    auto *loop = dynamic_cast<LoopIdentifier *>(findMutable(id));
    if (!loop)
        return false;
    const LoopKind previousKind = loop->loopKind();
    int serial = loop->serial();
    if (kind != previousKind) {
        serial = 1;
        for (const DocumentElement &element : elements()) {
            const auto *candidate = dynamic_cast<const LoopIdentifier *>(&element);
            if (candidate && candidate->id() != id && candidate->loopKind() == kind)
                serial = std::max(serial, candidate->serial() + 1);
        }
    }
    loop->setData(kind, direction, name, serial);
    renumberLoops(previousKind);
    if (kind != previousKind)
        renumberLoops(kind);
    return true;
}

bool Document::setLookup(EntityId id, const std::optional<LookupDefinition> &lookup)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model || !validLookupData(model->kind(), lookup))
        return false;
    model->setLookup(lookup);
    return true;
}

bool Document::setSimulationRange(EntityId id, const std::optional<SimulationRange> &range)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model || !isScalarLiteralVariable(id) || (range && !range->isValid()))
        return false;
    model->setSimulationRange(range);
    return true;
}

bool Document::setPosition(EntityId id, Vec2 position)
{
    if (!find(id))
        return false;
    m_diagram.m_positions[id] = position;
    for (const DocumentElement &element : elements()) {
        if (element.kind() != ElementKind::Flow)
            continue;
        const Flow &flow = static_cast<const Flow &>(element);
        if (flow.endpoints().from != id && flow.endpoints().to != id)
            continue;
        const Vec2 source = diagram().position(flow.endpoints().from);
        const Vec2 target = diagram().position(flow.endpoints().to);
        m_diagram.m_positions[element.id()] = {(source.x + target.x) / 2.0, (source.y + target.y) / 2.0};
    }
    return true;
}

bool Document::setFontStyle(EntityId id, const FontStyle &font)
{
    const DocumentElement *element = find(id);
    if (!element || !validFontData(element->kind(), font))
        return false;
    if (font == FontStyle {})
        m_diagram.m_fontStyles.erase(id);
    else
        m_diagram.m_fontStyles[id] = font;
    return true;
}

bool Document::reconnectFlow(EntityId id, EntityId from, EntityId to)
{
    auto *flow = dynamic_cast<Flow *>(findMutable(id));
    if (!flow || !validFlowConnection(id, from, to))
        return false;
    flow->setEndpoints({from, to});
    const Vec2 source = diagram().position(from);
    const Vec2 target = diagram().position(to);
    m_diagram.m_positions[id] = {(source.x + target.x) / 2.0, (source.y + target.y) / 2.0};
    return true;
}

bool Document::reconnectConnector(EntityId id, EntityId from, EntityId to)
{
    auto *connector = dynamic_cast<Connector *>(findMutable(id));
    if (!connector || !validConnectorConnection(id, from, to))
        return false;
    connector->setEndpoints(from, to);
    return true;
}

bool Document::setConnectorAnnotations(EntityId id, ConnectorPolarity polarity, bool delayMark)
{
    auto *connector = dynamic_cast<Connector *>(findMutable(id));
    if (!connector || (connector->polarity() == polarity && connector->hasDelayMark() == delayMark))
        return false;
    connector->setAnnotations(polarity, delayMark);
    return true;
}

bool Document::setRoute(EntityId id, const Route &route)
{
    const DocumentElement *element = find(id);
    if (!element || !validRouteData(element->kind(), route))
        return false;
    m_diagram.m_routes[id] = route;
    return true;
}

bool Document::setSimulationSettings(const SimulationSettings &settings)
{
    if (!settings.isValid())
        return false;
    m_simulationSettings = settings;
    return true;
}

void Document::clear()
{
    m_elements.clear();
    m_namedIndex.clear();
    m_dimensions.clear();
    m_invokableIndex.clear();
    m_macros.clear();
    m_nextNameSuffix.clear();
    m_diagram.m_positions.clear();
    m_diagram.m_layerIds.clear();
    m_diagram.m_projections.clear();
    m_diagram.m_layers = {{kDefaultLayerId, QStringLiteral("Default"), true, true, false}};
    m_diagram.m_nextLayerId = kDefaultLayerId + 1;
    m_diagram.m_routes.clear();
    m_diagram.m_fontStyles.clear();
    m_simulationSettings = {};
    m_nextId = 1;
}

void Document::rebuildFormulas()
{
    for (const ModelElement &element : model().elements()) {
        auto *model = dynamic_cast<ModelElement *>(findMutable(element.id()));
        if (!model)
            continue;
        const QString equation = model->equation();
        const QString initial = model->kind() == ElementKind::Stock
            ? static_cast<const Stock *>(model)->initialEquation() : QString();
        model->setFormulaData(makeFormula(equation), model->dimensions(),
            makeElementFormulas(model->elementEquationData()));
        if (model->kind() == ElementKind::Stock)
            static_cast<Stock *>(model)->setInitialEquation(makeFormula(initial));
    }
    std::map<MacroSignature, std::unique_ptr<MacroDefinition>> rebuilt;
    for (const MacroDefinition &macro : macros()) {
        auto definition = makeMacro(macro.data());
        rebuilt.emplace(definition->signature(), std::move(definition));
    }
    m_macros = std::move(rebuilt);
}

bool Document::validFontData(ElementKind kind, const FontStyle &font)
{
    if (font.pointSize < 0)
        return false;
    return kind <= ElementKind::Lookup || kind == ElementKind::Comment || kind == ElementKind::LoopIdentifier
        || font == FontStyle {};
}

bool Document::validRouteData(ElementKind kind, const Route &route)
{
    if (kind != ElementKind::Flow && kind != ElementKind::Connector)
        return false;
    if (kind == ElementKind::Flow && route.mode == RouteMode::Orthogonal)
        return false;
    return route.mode != RouteMode::Bezier || route.controlPoints.size() <= 1;
}

bool Document::validArrayData(const QVector<QString> &dimensions,
    const QVector<ArrayElementEquation> &elementEquations, const QString &equation) const
{
    if (dimensions.isEmpty())
        return elementEquations.isEmpty();
    if (!equation.isEmpty() && !elementEquations.isEmpty())
        return false;
    for (const QString &name : dimensions) {
        if (!findDimension(name))
            return false;
    }
    QSet<QString> uniqueIndices;
    for (const ArrayElementEquation &entry : elementEquations) {
        if (entry.indices.size() != dimensions.size())
            return false;
        QString key;
        for (std::size_t index = 0; index < entry.indices.size(); ++index) {
            const Dimension *dimension = findDimension(dimensions[index]);
            if (entry.indices[index] >= dimension->elements.size())
                return false;
            key += QString::number(entry.indices[index]) + ",";
        }
        if (uniqueIndices.contains(key))
            return false;
        uniqueIndices.insert(key);
    }
    return true;
}

bool Document::validFlowEndpoint(EntityId id) const
{
    const DocumentElement *element = find(id);
    return element && (element->kind() == ElementKind::Stock || element->kind() == ElementKind::Cloud);
}

bool Document::validFlowConnection(EntityId ignoredId, EntityId from, EntityId to) const
{
    if (from == to || !validFlowEndpoint(from) || !validFlowEndpoint(to))
        return false;
    for (const DocumentElement &element : elements()) {
        if (element.id() == ignoredId || element.kind() != ElementKind::Flow)
            continue;
        const Flow &flow = static_cast<const Flow &>(element);
        if (flow.endpoints().from == from && flow.endpoints().to == to)
            return false;
    }
    return true;
}

bool Document::validConnectorEndpoints(EntityId from, EntityId to) const
{
    const DocumentElement *source = find(from);
    const DocumentElement *target = find(to);
    if (!source || !target || from == to || source->kind() == ElementKind::Cloud || target->kind() == ElementKind::Cloud
        || source->kind() == ElementKind::Connector || target->kind() == ElementKind::Connector)
        return false;
    return source->kind() != ElementKind::Comment || target->kind() != ElementKind::Comment;
}

bool Document::validConnectorConnection(EntityId ignoredId, EntityId from, EntityId to) const
{
    if (!validConnectorEndpoints(from, to))
        return false;
    for (const DocumentElement &element : elements()) {
        if (element.id() == ignoredId || element.kind() != ElementKind::Connector)
            continue;
        const Connector &connector = static_cast<const Connector &>(element);
        if (connector.from() == from && connector.to() == to)
            return false;
    }
    return true;
}

QString Document::uniqueName(ElementKind kind)
{
    const QString base = defaultName(kind);
    std::uint64_t &suffix = m_nextNameSuffix[kind];
    if (suffix == 0)
        suffix = 1;
    for (;;) {
        const QString candidate = base + QString::number(suffix++);
        if (!hasName(normalizeIdentifier(candidate)) && !isReservedIdentifier(candidate))
            return candidate;
    }
}

void Document::updateReferences(EntityId, const QString &oldName, const QString &newName)
{
    const FormulaReferenceRename rename {normalizeIdentifier(oldName), normalizeIdentifier(newName), newName};
    const QVector<FormulaSymbol> oldContext {{oldName, rename.oldNameKey}};
    const QVector<FormulaSymbol> symbols = formulaSymbols(oldContext);
    for (auto &entry : m_elements) {
        if (auto *model = dynamic_cast<ModelElement *>(entry.second.get())) {
            const QString equation = renameReferenceSource(model->equation(), oldName, symbols, rename);
            QVector<ArrayElementEquation> elementEquations = model->elementEquationData();
            bool changed = equation != model->equation();
            for (ArrayElementEquation &element : elementEquations) {
                const QString updated = renameReferenceSource(element.equation, oldName, symbols, rename);
                changed = changed || updated != element.equation;
                element.equation = updated;
            }
            if (changed)
                model->setFormulaData(makeFormula(equation), model->dimensions(), makeElementFormulas(elementEquations));
            if (auto *stock = dynamic_cast<Stock *>(model)) {
                const QString initial = renameReferenceSource(stock->initialEquation(), oldName, symbols, rename);
                if (initial != stock->initialEquation())
                    stock->setInitialEquation(makeFormula(initial));
            }
        }
    }
    QVector<QPair<MacroSignature, MacroDefinitionData>> updates;
    for (const MacroDefinition &macro : macros()) {
        MacroDefinitionData data = macro.data();
        bool mayRename = false;
        for (const MacroParameterData &parameter : data.parameters)
            mayRename = mayRename || mayReferenceName(parameter.defaultEquation, oldName, rename.oldNameKey);
        for (const MacroEquationData &equation : data.equations)
            mayRename = mayRename || mayReferenceName(equation.equation, oldName, rename.oldNameKey);
        if (!mayRename)
            continue;
        QVector<FormulaSymbol> locals;
        for (const MacroParameterData &parameter : data.parameters)
            locals.push_back({parameter.displayName, normalizeIdentifier(parameter.displayName)});
        for (const MacroOutputData &output : data.outputs)
            locals.push_back({output.displayName, normalizeIdentifier(output.displayName)});
        for (const MacroEquationData &equation : data.equations)
            locals.push_back({equation.displayName, normalizeIdentifier(equation.displayName)});
        const QVector<FormulaSymbol> scoped = formulaSymbols(locals + oldContext);
        for (MacroParameterData &parameter : data.parameters)
            parameter.defaultEquation = renameReferenceSource(parameter.defaultEquation, oldName, scoped, rename);
        for (MacroEquationData &equation : data.equations)
            equation.equation = renameReferenceSource(equation.equation, oldName, scoped, rename);
        updates.push_back({macro.signature(), std::move(data)});
    }
    for (auto &update : updates)
        updateMacro(update.first, update.second);
}

} // namespace qds::core
