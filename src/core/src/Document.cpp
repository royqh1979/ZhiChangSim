#include <core/Document.h>

#include <core/Identifier.h>
#include <core/formula/FormulaConversion.h>

#include <QSet>

#include <algorithm>
#include <unordered_set>

namespace qds::core {

static std::optional<double> finiteNumericLiteralValue(const QString &source)
{
    const std::optional<double> value = numericLiteralValue(analyzeFormula(source));
    return value && std::isfinite(*value) ? value : std::nullopt;
}

std::optional<ScalarLiteralTargetKind> scalarLiteralTargetKind(const ElementSnapshot &data)
{
    if (!data.dimensions.isEmpty())
        return std::nullopt;
    if (data.kind == ElementKind::Variable
        && normalizeIdentifier(trimDisplayName(data.displayName)) != QStringLiteral("noise_seed")
        && finiteNumericLiteralValue(data.equation)) {
        return ScalarLiteralTargetKind::LiteralVariable;
    }
    if (data.kind == ElementKind::Stock && finiteNumericLiteralValue(data.initialEquation))
        return ScalarLiteralTargetKind::StockInitialValue;
    if (data.kind == ElementKind::Flow && finiteNumericLiteralValue(data.equation))
        return ScalarLiteralTargetKind::ConstantFlow;
    return std::nullopt;
}

std::optional<double> scalarLiteralTargetValue(const ElementSnapshot &data)
{
    const auto kind = scalarLiteralTargetKind(data);
    if (!kind)
        return std::nullopt;
    return finiteNumericLiteralValue(
        *kind == ScalarLiteralTargetKind::StockInitialValue ? data.initialEquation : data.equation);
}

void applyImportedParameterDefaults(ElementSnapshot &data)
{
    const auto kind = scalarLiteralTargetKind(data);
    data.modelParameter = kind && *kind == ScalarLiteralTargetKind::LiteralVariable;
    if (!data.modelParameter) {
        data.parameterRange.reset();
        return;
    }
    const double value = *scalarLiteralTargetValue(data);
    if (!data.parameterRange || !data.parameterRange->isValid())
        data.parameterRange = defaultSimulationRange(value);
}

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

std::optional<LookupAlternatives> normalizedLookupAlternatives(const ElementSnapshot &data)
{
    if (data.lookupAlternatives)
        return data.lookupAlternatives;
    if (data.kind == ElementKind::Lookup && data.lookup) {
        return LookupAlternatives::create({
            LookupAlternative(QStringLiteral("default"), QStringLiteral("Default"), *data.lookup)},
            QStringLiteral("default"));
    }
    return std::nullopt;
}

bool validLookupData(const ElementSnapshot &data)
{
    if (data.kind == ElementKind::Lookup)
        return data.lookup.has_value() != data.lookupAlternatives.has_value();
    return !data.lookupAlternatives
        && (!data.lookup || data.kind == ElementKind::Variable || data.kind == ElementKind::Flow);
}

bool validParameterData(const ElementSnapshot &data)
{
    if (data.kind == ElementKind::Lookup)
        return !data.parameterRange;
    const auto kind = qds::core::scalarLiteralTargetKind(data);
    if (!data.modelParameter)
        return !data.parameterRange;
    return kind && data.parameterRange && data.parameterRange->isValid();
}

bool validBoundaryValues(ElementKind kind, const BoundaryCheck &boundary)
{
    if (std::isnan(boundary.minimum) || std::isnan(boundary.maximum)
        || boundary.minimum == std::numeric_limits<double>::infinity()
        || boundary.maximum == -std::numeric_limits<double>::infinity()
        || boundary.minimum >= boundary.maximum) {
        return false;
    }
    if (kind == ElementKind::Stock)
        return boundary.maximum >= 0.0;
    if (kind == ElementKind::Flow)
        return boundary.maximum > 0.0;
    return kind == ElementKind::Variable;
}

bool literalVariableData(const ElementSnapshot &data)
{
    return data.kind == ElementKind::Variable && numericLiteralValue(analyzeFormula(data.equation)).has_value();
}

bool validBoundaryData(const ElementSnapshot &data)
{
    if (!data.boundaryCheck)
        return true;
    if (data.kind != ElementKind::Stock && data.kind != ElementKind::Flow && data.kind != ElementKind::Variable)
        return false;
    return !literalVariableData(data) && validBoundaryValues(data.kind, *data.boundaryCheck);
}

std::optional<BoundaryCheck> defaultBoundaryData(const ElementSnapshot &data)
{
    if (data.kind == ElementKind::Stock || data.kind == ElementKind::Flow)
        return data.boundaryCheck.value_or(BoundaryCheck {true, 0.0, std::numeric_limits<double>::infinity()});
    if (data.kind == ElementKind::Variable && !literalVariableData(data))
        return data.boundaryCheck.value_or(BoundaryCheck {});
    return std::nullopt;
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
    return dataSeriesMatchesLayout(series, normalizedDimensions, shape);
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
{
    m_views.push_back(std::make_unique<ViewDefinition>(*this, kDefaultViewId, QStringLiteral("Default"), 1));
}

Document::Document(Document &&other) noexcept
    : m_elements(std::move(other.m_elements))
    , m_namedIndex(std::move(other.m_namedIndex))
    , m_dimensions(std::move(other.m_dimensions))
    , m_invokableIndex(std::move(other.m_invokableIndex))
    , m_macros(std::move(other.m_macros))
    , m_assertions(std::move(other.m_assertions))
    , m_nextNameSuffix(std::move(other.m_nextNameSuffix))
    , m_nextId(other.m_nextId)
    , m_model(*this)
    , m_nextViewId(other.m_nextViewId)
    , m_nextLayerId(other.m_nextLayerId)
    , m_simulationSettings(other.m_simulationSettings)
    , m_interactiveSimulationSettings(other.m_interactiveSimulationSettings)
    , m_monteCarloSettings(other.m_monteCarloSettings)
{
    for (auto &view : other.m_views) {
        auto copy = std::make_unique<ViewDefinition>(*this, view->m_id, view->m_name, view->m_defaultLayerId);
        copy->m_layers = std::move(view->m_layers);
        copy->m_projections = std::move(view->m_projections);
        m_views.push_back(std::move(copy));
    }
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
    m_assertions = std::move(other.m_assertions);
    m_nextNameSuffix = std::move(other.m_nextNameSuffix);
    m_nextId = other.m_nextId;
    m_views.clear();
    for (auto &view : other.m_views) {
        auto copy = std::make_unique<ViewDefinition>(*this, view->m_id, view->m_name, view->m_defaultLayerId);
        copy->m_layers = std::move(view->m_layers);
        copy->m_projections = std::move(view->m_projections);
        m_views.push_back(std::move(copy));
    }
    m_nextViewId = other.m_nextViewId;
    m_nextLayerId = other.m_nextLayerId;
    m_simulationSettings = other.m_simulationSettings;
    m_interactiveSimulationSettings = other.m_interactiveSimulationSettings;
    m_monteCarloSettings = other.m_monteCarloSettings;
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

std::optional<ScalarLiteralTargetKind> Document::scalarLiteralTargetKind(EntityId id) const
{
    const auto *element = dynamic_cast<const ModelElement *>(find(id));
    if (!element || !element->dimensions().isEmpty())
        return std::nullopt;
    if (element->kind() == ElementKind::Stock) {
        const std::optional<double> value = numericLiteralValue(static_cast<const Stock *>(element)->initialFormula());
        return value && std::isfinite(*value)
            ? std::optional<ScalarLiteralTargetKind>(ScalarLiteralTargetKind::StockInitialValue) : std::nullopt;
    }
    if (element->kind() == ElementKind::Flow) {
        const std::optional<double> value = numericLiteralValue(element->formula());
        return value && std::isfinite(*value)
            ? std::optional<ScalarLiteralTargetKind>(ScalarLiteralTargetKind::ConstantFlow) : std::nullopt;
    }
    if (isScalarLiteralVariable(id)) {
        const std::optional<double> value = numericLiteralValue(element->formula());
        if (value && std::isfinite(*value))
            return ScalarLiteralTargetKind::LiteralVariable;
    }
    return std::nullopt;
}

std::optional<double> Document::scalarLiteralTargetValue(EntityId id) const
{
    const auto *element = dynamic_cast<const ModelElement *>(find(id));
    const auto kind = scalarLiteralTargetKind(id);
    if (!element || !kind)
        return std::nullopt;
    return numericLiteralValue(*kind == ScalarLiteralTargetKind::StockInitialValue
        ? static_cast<const Stock *>(element)->initialFormula() : element->formula());
}

bool Document::isModelParameter(EntityId id) const
{
    const auto *element = dynamic_cast<const ModelElement *>(find(id));
    return element && element->isModelParameter();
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
    ElementSnapshot data;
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

bool Document::removeDimension(const QString &nameKey)
{
    for (const ModelElement &element : m_model.elements()) {
        if (element.dimensions().contains(nameKey))
            return false;
    }
    for (int index = 0; index < m_dimensions.size(); ++index) {
        if (m_dimensions[index].nameKey != nameKey)
            continue;
        m_dimensions.removeAt(index);
        m_namedIndex.remove(nameKey);
        for (int dimension = 0; dimension < m_dimensions.size(); ++dimension)
            m_namedIndex[m_dimensions[dimension].nameKey].dimension = dimension;
        return true;
    }
    return false;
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

std::optional<ConditionalAssertion> Document::makeAssertion(ConditionalAssertionData data) const
{
    data.displayName = trimDisplayName(data.displayName);
    const QString nameKey = normalizeIdentifier(data.displayName);
    if (hasExplicitLineBreak(data.displayName) || nameKey.isEmpty() || data.consequences.isEmpty())
        return std::nullopt;
    std::vector<Formula> consequences;
    consequences.reserve(static_cast<std::size_t>(data.consequences.size()));
    for (const QString &source : data.consequences)
        consequences.push_back(makeFormula(source));
    return ConditionalAssertion(data.displayName, nameKey, data.enabled, makeFormula(data.precondition),
        std::move(consequences));
}

bool Document::defineAssertion(ConditionalAssertionData data)
{
    auto assertion = makeAssertion(std::move(data));
    if (!assertion || findAssertion(assertion->nameKey()))
        return false;
    m_assertions.push_back(std::move(*assertion));
    return true;
}

bool Document::restoreAssertion(ConditionalAssertionData data, int index)
{
    auto assertion = makeAssertion(std::move(data));
    if (!assertion || findAssertion(assertion->nameKey()) || index < 0
        || index > static_cast<int>(m_assertions.size())) {
        return false;
    }
    m_assertions.insert(m_assertions.begin() + index, std::move(*assertion));
    return true;
}

bool Document::setAssertion(const QString &nameKey, ConditionalAssertionData data)
{
    auto found = std::find_if(m_assertions.begin(), m_assertions.end(), [&nameKey](const ConditionalAssertion &entry) {
        return entry.nameKey() == nameKey;
    });
    if (found == m_assertions.end())
        return false;
    auto replacement = makeAssertion(std::move(data));
    if (!replacement)
        return false;
    for (auto it = m_assertions.begin(); it != m_assertions.end(); ++it) {
        if (it != found && it->nameKey() == replacement->nameKey())
            return false;
    }
    *found = std::move(*replacement);
    return true;
}

bool Document::removeAssertion(const QString &nameKey)
{
    const auto found = std::find_if(m_assertions.begin(), m_assertions.end(), [&nameKey](const ConditionalAssertion &entry) {
        return entry.nameKey() == nameKey;
    });
    if (found == m_assertions.end())
        return false;
    m_assertions.erase(found);
    return true;
}

const ConditionalAssertion *Document::findAssertion(const QString &nameKey) const
{
    for (const ConditionalAssertion &assertion : m_assertions) {
        if (assertion.nameKey() == nameKey)
            return &assertion;
    }
    return nullptr;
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
EntityId Document::insert(ViewId viewId, std::unique_ptr<T> element, Vec2 position)
{
    ViewDefinition *view = viewData(viewId);
    const EntityId id = element->id();
    const ElementKind kind = element->kind();
    if (!view || id == 0 || m_elements.count(id))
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
    ViewProjection projection;
    projection.position = position;
    projection.layerId = view->m_defaultLayerId;
    if (kind == ElementKind::Flow || kind == ElementKind::Connector)
        projection.route = kind == ElementKind::Connector ? defaultConnectorRoute() : Route {};
    view->m_projections[id] = projection;
    return id;
}

ViewDefinition *Document::viewData(ViewId id)
{
    for (auto &view : m_views) {
        if (view->id() == id)
            return view.get();
    }
    return nullptr;
}

const ViewDefinition *Document::viewData(ViewId id) const
{
    for (const auto &view : m_views) {
        if (view->id() == id)
            return view.get();
    }
    return nullptr;
}

QVector<const ViewDefinition *> Document::views() const
{
    QVector<const ViewDefinition *> result;
    for (const auto &view : m_views)
        result.push_back(view.get());
    return result;
}

const ViewDefinition &Document::view(ViewId id) const
{
    const ViewDefinition *result = viewData(id);
    Q_ASSERT(result);
    return *result;
}

bool Document::validViewName(ViewId id, const QString &name) const
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return false;
    for (const auto &view : m_views) {
        if (view->id() != id && view->name().compare(trimmed, Qt::CaseInsensitive) == 0)
            return false;
    }
    return true;
}

ViewId Document::createView(const QString &name)
{
    QString candidate = name.trimmed();
    if (candidate.isEmpty()) {
        for (int suffix = 1;; ++suffix) {
            candidate = QStringLiteral("View %1").arg(suffix);
            if (validViewName(0, candidate))
                break;
        }
    }
    if (!validViewName(0, candidate))
        return 0;
    const ViewId id = m_nextViewId++;
    const LayerId defaultLayerId = m_nextLayerId++;
    m_views.push_back(std::make_unique<ViewDefinition>(*this, id, candidate, defaultLayerId));
    return id;
}

bool Document::renameView(ViewId id, const QString &name)
{
    ViewDefinition *view = viewData(id);
    if (!view || !validViewName(id, name))
        return false;
    view->m_name = name.trimmed();
    return true;
}

bool Document::moveView(ViewId id, int newIndex)
{
    int oldIndex = -1;
    for (int index = 0; index < m_views.size(); ++index) {
        if (m_views[index]->id() == id)
            oldIndex = index;
    }
    if (oldIndex < 0 || newIndex < 0 || newIndex >= m_views.size() || oldIndex == newIndex)
        return false;
    auto view = std::move(m_views[oldIndex]);
    m_views.erase(m_views.begin() + oldIndex);
    m_views.insert(m_views.begin() + newIndex, std::move(view));
    return true;
}

ViewSnapshot Document::captureView(ViewId id) const
{
    const ViewDefinition *view = viewData(id);
    if (!view)
        return {};
    ViewSnapshot snapshot;
    snapshot.id = view->id();
    snapshot.name = view->name();
    snapshot.defaultLayerId = view->defaultLayerId();
    snapshot.layers = view->layers();
    for (const auto &entry : view->m_projections) {
        snapshot.projections.push_back({id, entry.first, entry.second});
        const DocumentElement *element = find(entry.first);
        const bool shared = dynamic_cast<const ModelElement *>(element) || element->kind() == ElementKind::Cloud;
        if (!shared)
            snapshot.ownedElements.push_back(*capture(entry.first));
    }
    return snapshot;
}

bool Document::removeView(ViewId id)
{
    if (m_views.size() <= 1)
        return false;
    const ViewSnapshot snapshot = captureView(id);
    if (snapshot.id == 0)
        return false;
    for (const ElementViewSnapshot &projection : snapshot.projections) {
        const DocumentElement *element = find(projection.elementId);
        if (!element)
            continue;
        if (dynamic_cast<const ModelElement *>(element) || element->kind() == ElementKind::Cloud) {
            viewData(id)->m_projections.erase(projection.elementId);
            continue;
        }
        bool projectedElsewhere = false;
        for (const auto &other : m_views) {
            if (other->id() != id && other->isProjected(projection.elementId))
                projectedElsewhere = true;
        }
        if (projectedElsewhere)
            viewData(id)->m_projections.erase(projection.elementId);
        else
            remove(projection.elementId);
    }
    for (int index = 0; index < m_views.size(); ++index) {
        if (m_views[index]->id() == id) {
            m_views.erase(m_views.begin() + index);
            break;
        }
    }
    return true;
}

bool Document::applyView(const ViewSnapshot &snapshot, int index)
{
    if (snapshot.id == 0 || snapshot.defaultLayerId == 0)
        return false;
    for (const ElementSnapshot &element : snapshot.ownedElements) {
        if (!find(element.id) && !restore(element))
            return false;
    }
    ViewDefinition *view = viewData(snapshot.id);
    if (!view) {
        auto created = std::make_unique<ViewDefinition>(*this, snapshot.id, snapshot.name, snapshot.defaultLayerId);
        const int count = static_cast<int>(m_views.size());
        const int target = index < 0 ? count : std::clamp(index, 0, count);
        m_views.insert(m_views.begin() + target, std::move(created));
        view = viewData(snapshot.id);
    }
    view->m_name = snapshot.name;
    view->m_defaultLayerId = snapshot.defaultLayerId;
    view->m_layers = snapshot.layers;
    view->m_projections.clear();
    for (const ElementViewSnapshot &projection : snapshot.projections) {
        if (find(projection.elementId))
            view->m_projections[projection.elementId] = projection.projection;
    }
    m_nextViewId = std::max(m_nextViewId, snapshot.id + 1);
    for (const LayerData &layer : snapshot.layers)
        m_nextLayerId = std::max(m_nextLayerId, layer.id + 1);
    if (index >= 0) {
        int current = 0;
        while (current < m_views.size() && m_views[current]->id() != snapshot.id)
            ++current;
        const int target = std::clamp(index, 0, static_cast<int>(m_views.size()) - 1);
        if (current < m_views.size() && current != target) {
            auto moved = std::move(m_views[current]);
            m_views.erase(m_views.begin() + current);
            m_views.insert(m_views.begin() + target, std::move(moved));
        }
    }
    return true;
}

ViewId Document::duplicateView(ViewId id)
{
    const ViewDefinition *source = viewData(id);
    if (!source)
        return 0;
    QString name = source->name() + QStringLiteral(" Copy");
    const QString base = name;
    for (int suffix = 2; !validViewName(0, name); ++suffix)
        name = base + QStringLiteral(" %1").arg(suffix);
    const ViewId copy = createView(name);
    if (copy == 0)
        return 0;
    ViewDefinition *target = viewData(copy);
    QHash<LayerId, LayerId> layerMap {{source->defaultLayerId(), target->defaultLayerId()}};
    target->m_layers.clear();
    for (const LayerData &old : source->m_layers) {
        LayerData replacement = old;
        if (old.id != source->defaultLayerId())
            replacement.id = m_nextLayerId++;
        else
            replacement.id = target->defaultLayerId();
        layerMap.insert(old.id, replacement.id);
        target->m_layers.push_back(replacement);
    }
    QVector<ElementViewSnapshot> projections;
    for (const auto &entry : source->m_projections)
        projections.push_back({id, entry.first, entry.second});
    std::sort(projections.begin(), projections.end(), [this](const auto &left, const auto &right) {
        const ElementKind a = find(left.elementId)->kind();
        const ElementKind b = find(right.elementId)->kind();
        const int ar = a == ElementKind::Connector ? 2 : a == ElementKind::Flow ? 1 : 0;
        const int br = b == ElementKind::Connector ? 2 : b == ElementKind::Flow ? 1 : 0;
        return ar != br ? ar < br : left.elementId < right.elementId;
    });
    for (ElementViewSnapshot projection : projections) {
        const DocumentElement *element = find(projection.elementId);
        EntityId targetId = projection.elementId;
        if (element->kind() == ElementKind::Comment || element->kind() == ElementKind::LoopIdentifier
            || element->kind() == ElementKind::Chart || element->kind() == ElementKind::SliderGroup) {
            ElementSnapshot semantic = *capture(targetId);
            semantic.id = m_nextId++;
            if (!restore(semantic))
                continue;
            targetId = semantic.id;
        }
        projection.viewId = copy;
        projection.elementId = targetId;
        projection.projection.layerId = layerMap.value(projection.projection.layerId, target->defaultLayerId());
        target->m_projections[targetId] = projection.projection;
    }
    return copy;
}

bool Document::validLayerName(ViewId viewId, LayerId id, const QString &name) const
{
    const ViewDefinition *view = viewData(viewId);
    const QString trimmed = name.trimmed();
    if (!view || trimmed.isEmpty())
        return false;
    for (const LayerData &layer : view->m_layers) {
        if (layer.id != id && layer.name.compare(trimmed, Qt::CaseInsensitive) == 0)
            return false;
    }
    return true;
}

LayerId Document::createLayer(ViewId viewId, const QString &name)
{
    ViewDefinition *view = viewData(viewId);
    const QString candidate = name.trimmed();
    if (!view || !validLayerName(viewId, 0, candidate))
        return 0;
    const LayerId id = m_nextLayerId++;
    view->m_layers.prepend({id, candidate, true, true, false});
    return id;
}

bool Document::restoreLayer(ViewId viewId, const LayerData &data, int index)
{
    ViewDefinition *view = viewData(viewId);
    if (!view || data.id == 0 || !validLayerName(viewId, data.id, data.name))
        return false;
    LayerData normalized = data;
    normalized.name = normalized.name.trimmed();
    const int current = view->layerIndex(data.id);
    if (current >= 0)
        view->m_layers.removeAt(current);
    const int target = index < 0 ? (current < 0 ? view->m_layers.size() : current)
                                 : std::clamp(index, 0, view->m_layers.size());
    view->m_layers.insert(target, normalized);
    m_nextLayerId = std::max(m_nextLayerId, data.id + 1);
    return true;
}

bool Document::renameLayer(ViewId viewId, LayerId id, const QString &name)
{
    ViewDefinition *view = viewData(viewId);
    if (!view || !validLayerName(viewId, id, name))
        return false;
    view->m_layers[view->layerIndex(id)].name = name.trimmed();
    return true;
}

bool Document::setLayerState(ViewId viewId, LayerId id, bool visible, bool selectable, bool locked)
{
    ViewDefinition *view = viewData(viewId);
    if (!view)
        return false;
    for (LayerData &layer : view->m_layers) {
        if (layer.id == id) {
            layer.visible = visible;
            layer.selectable = selectable;
            layer.locked = locked;
            return true;
        }
    }
    return false;
}

bool Document::moveLayer(ViewId viewId, LayerId id, int newIndex)
{
    ViewDefinition *view = viewData(viewId);
    if (!view)
        return false;
    const int oldIndex = view->layerIndex(id);
    if (oldIndex < 0 || newIndex < 0 || newIndex >= view->m_layers.size() || oldIndex == newIndex)
        return false;
    const LayerData layer = view->m_layers.takeAt(oldIndex);
    view->m_layers.insert(newIndex, layer);
    return true;
}

bool Document::removeLayer(ViewId viewId, LayerId id)
{
    ViewDefinition *view = viewData(viewId);
    if (!view || id == view->defaultLayerId())
        return false;
    const int index = view->layerIndex(id);
    if (index < 0)
        return false;
    for (auto &entry : view->m_projections) {
        if (entry.second.layerId == id)
            entry.second.layerId = view->defaultLayerId();
    }
    view->m_layers.removeAt(index);
    return true;
}

bool Document::setElementLayer(ViewId viewId, EntityId id, LayerId layerId)
{
    ViewDefinition *view = viewData(viewId);
    if (!view || !view->isProjected(id) || !view->findLayer(layerId))
        return false;
    view->m_projections[id].layerId = layerId;
    return true;
}

QVector<EntityId> Document::projectionCascade(ViewId viewId, const QVector<EntityId> &ids) const
{
    const ViewDefinition *view = viewData(viewId);
    if (!view)
        return {};
    std::unordered_set<EntityId> included;
    QVector<EntityId> pending;
    for (EntityId id : ids) {
        if (view->isProjected(id))
            pending.push_back(id);
    }
    for (int index = 0; index < pending.size(); ++index) {
        const EntityId current = pending[index];
        if (!included.insert(current).second)
            continue;
        for (const DocumentElement *element : view->projectedElements()) {
            if (element->kind() == ElementKind::Flow) {
                const Flow &flow = static_cast<const Flow &>(*element);
                if (flow.endpoints().from == current || flow.endpoints().to == current)
                    pending.push_back(element->id());
            } else if (element->kind() == ElementKind::Connector) {
                const Connector &connector = static_cast<const Connector &>(*element);
                if (connector.from() == current || connector.to() == current)
                    pending.push_back(element->id());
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

bool Document::removeProjection(ViewId viewId, EntityId id)
{
    ViewDefinition *view = viewData(viewId);
    if (!view || !view->isProjected(id))
        return false;
    const QVector<EntityId> affected = projectionCascade(viewId, {id});
    for (EntityId removed : affected) {
        if (!find(removed) || !view->isProjected(removed))
            continue;
        const ElementKind kind = find(removed)->kind();
        if (kind == ElementKind::Comment || kind == ElementKind::LoopIdentifier || kind == ElementKind::Chart
            || kind == ElementKind::SliderGroup) {
            remove(removed);
            continue;
        }
        bool projectedElsewhere = false;
        if (kind == ElementKind::Connector) {
            for (const auto &other : m_views) {
                if (other->id() != viewId && other->isProjected(removed))
                    projectedElsewhere = true;
            }
        }
        view->m_projections.erase(removed);
        if (kind == ElementKind::Connector && !projectedElsewhere)
            remove(removed);
    }
    return true;
}

bool Document::addProjection(ViewId viewId, EntityId id, const ViewProjection &projection)
{
    ViewDefinition *view = viewData(viewId);
    if (!view || !find(id) || view->isProjected(id) || !view->findLayer(projection.layerId))
        return false;
    if (const auto *flow = dynamic_cast<const Flow *>(find(id))) {
        if (!view->isProjected(flow->endpoints().from) || !view->isProjected(flow->endpoints().to))
            return false;
    }
    if (const auto *connector = dynamic_cast<const Connector *>(find(id))) {
        if (!view->isProjected(connector->from()) || !view->isProjected(connector->to()))
            return false;
    }
    view->m_projections[id] = projection;
    return true;
}

std::optional<ElementViewSnapshot> Document::captureProjection(ViewId viewId, EntityId id) const
{
    const ViewDefinition *view = viewData(viewId);
    const ViewProjection *projection = view ? view->projection(id) : nullptr;
    if (!projection)
        return std::nullopt;
    return ElementViewSnapshot {viewId, id, *projection};
}

bool Document::applyProjection(const ElementViewSnapshot &snapshot)
{
    ViewDefinition *view = viewData(snapshot.viewId);
    if (!view || !find(snapshot.elementId) || !view->findLayer(snapshot.projection.layerId))
        return false;
    view->m_projections[snapshot.elementId] = snapshot.projection;
    return true;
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

EntityId Document::createVariable(ViewId viewId, ElementKind kind, Vec2 position)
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
    return insert(viewId, std::move(variable), position);
}

EntityId Document::createLookup(ViewId viewId, Vec2 position)
{
    const auto definition = LookupDefinition::create({0.0, 1.0}, {0.0, 1.0}, LookupKind::Continuous);
    if (!definition)
        return 0;
    auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("default"), QStringLiteral("Default"), *definition)},
        QStringLiteral("default"));
    if (!alternatives)
        return 0;
    auto lookup = std::make_unique<Lookup>(m_nextId++, std::move(*alternatives));
    const QString name = uniqueName(ElementKind::Lookup);
    lookup->setName(name, normalizeIdentifier(name));
    return insert(viewId, std::move(lookup), position);
}

EntityId Document::createFlow(ViewId viewId, EntityId from, EntityId to)
{
    if (!validFlowConnection(0, from, to))
        return 0;
    auto flow = std::make_unique<Flow>(m_nextId++);
    const QString name = uniqueName(ElementKind::Flow);
    flow->setName(name, normalizeIdentifier(name));
    flow->setEndpoints({from, to});
    const Vec2 source = view(viewId).position(from);
    const Vec2 target = view(viewId).position(to);
    return insert(viewId, std::move(flow), {(source.x + target.x) / 2.0, (source.y + target.y) / 2.0});
}

EntityId Document::createConnector(ViewId viewId, EntityId from, EntityId to, ConnectorPolarity polarity)
{
    if (!validConnectorConnection(0, from, to))
        return 0;
    auto connector = std::make_unique<Connector>(m_nextId++);
    connector->setEndpoints(from, to);
    connector->setAnnotations(polarity, false);
    return insert(viewId, std::move(connector), {});
}

EntityId Document::createCloud(ViewId viewId, Vec2 position)
{
    return insert(viewId, std::make_unique<Cloud>(m_nextId++), position);
}

EntityId Document::createComment(ViewId viewId, const QString &text, Vec2 position)
{
    auto comment = std::make_unique<Comment>(m_nextId++);
    comment->setContent(text);
    return insert(viewId, std::move(comment), position);
}

EntityId Document::createLoopIdentifier(ViewId viewId, LoopKind kind, LoopDirection direction,
    QString name, Vec2 position)
{
    int serial = 1;
    for (const DocumentElement *element : view(viewId).projectedElements()) {
        const auto *loop = dynamic_cast<const LoopIdentifier *>(element);
        if (loop && loop->loopKind() == kind)
            serial = std::max(serial, loop->serial() + 1);
    }
    auto loop = std::make_unique<LoopIdentifier>(m_nextId++);
    loop->setData(kind, direction, std::move(name), serial);
    return insert(viewId, std::move(loop), position);
}

EntityId Document::createChart(ViewId viewId, ChartDefinition::Data data, Vec2 position)
{
    if (!validChartData(data))
        return 0;
    return insert(viewId, std::make_unique<ChartDefinition>(m_nextId++, std::move(data)), position);
}

EntityId Document::createSliderGroup(ViewId viewId, SliderGroupDefinition::Data data, Vec2 position)
{
    if (!validSliderGroupData(data))
        return 0;
    for (const EntityId id : data.parameterIds) {
        if (!isModelParameter(id))
            return 0;
    }
    return insert(viewId, std::make_unique<SliderGroupDefinition>(m_nextId++, std::move(data)), position);
}

void Document::renumberLoops(ViewId viewId, LoopKind kind)
{
    QVector<LoopIdentifier *> loops;
    for (const DocumentElement *element : view(viewId).projectedElements()) {
        auto *loop = dynamic_cast<LoopIdentifier *>(findMutable(element->id()));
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
    for (EntityId removedId : removed) {
        if (auto *model = dynamic_cast<ModelElement *>(findMutable(removedId))) {
            if (model->kind() == ElementKind::Lookup)
                m_invokableIndex.remove(model->nameKey());
            else
                m_namedIndex.remove(model->nameKey());
        }
        m_elements.erase(removedId);
        for (auto &view : m_views)
            view->m_projections.erase(removedId);
    }
    for (auto &entry : m_elements) {
        auto *group = dynamic_cast<SliderGroupDefinition *>(entry.second.get());
        if (!group)
            continue;
        SliderGroupDefinition::Data data = group->data();
        for (EntityId removedId : removed)
            data.parameterIds.removeAll(removedId);
        group->setData(std::move(data));
    }
    for (auto &view : m_views) {
        for (LoopKind kind : {LoopKind::Generic, LoopKind::Reinforcing, LoopKind::Balancing})
            renumberLoops(view->id(), kind);
    }
    return removed;
}

std::optional<ElementSnapshot> Document::capture(EntityId id) const
{
    const DocumentElement *element = find(id);
    if (!element)
        return std::nullopt;
    ElementSnapshot data;
    data.id = id;
    data.kind = element->kind();
    if (auto *model = dynamic_cast<const ModelElement *>(element)) {
        data.displayName = model->displayName();
        data.equation = model->equation();
        data.dimensions = displayDimensions(*this, model->dimensions());
        data.elementEquations = model->elementEquationData();
        data.unit = model->unit();
        data.comment = model->comment();
        if (const auto *lookup = dynamic_cast<const Lookup *>(model)) {
            data.lookupAlternatives = lookup->alternatives();
        } else if (model->lookup()) {
            data.lookup = *model->lookup();
        }
        data.parameterRange = model->parameterRange();
        data.boundaryCheck = model->boundaryCheck();
        data.modelParameter = model->isModelParameter();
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
    if (const auto *chart = dynamic_cast<const ChartDefinition *>(element))
        data.chartData = chart->data();
    if (const auto *group = dynamic_cast<const SliderGroupDefinition *>(element))
        data.sliderGroupData = group->data();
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

std::unique_ptr<DocumentElement> Document::makeElement(const ElementSnapshot &data, EntityId id, bool replacing)
{
    const QString normalized = normalizeIdentifier(data.displayName);
    if (data.kind <= ElementKind::Lookup && (hasExplicitLineBreak(data.displayName)
            || normalized.isEmpty() || (replacing ? !validRename(id, data.displayName) : hasName(normalized))
            || !validArrayData(data.dimensions, data.elementEquations,
                data.kind == ElementKind::Stock ? data.initialEquation : data.equation)))
        return nullptr;
    if ((data.kind == ElementKind::LoopIdentifier && data.loopSerial <= 0)
        || (data.kind != ElementKind::LoopIdentifier && data.loopSerial != 0)
        || (data.kind == ElementKind::Chart && !validChartData(data.chartData))
        || (data.kind == ElementKind::SliderGroup && !validSliderGroupData(data.sliderGroupData)))
        return nullptr;
    if (!validLookupData(data)
        || !validParameterData(data)
        || !validBoundaryData(data)
        || !validDataDefinition(*this, data.kind, data.equation, data.dimensions, data.rawSeries))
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
    } else if (data.kind == ElementKind::Chart) {
        element = std::make_unique<ChartDefinition>(id, data.chartData);
    } else if (data.kind == ElementKind::SliderGroup) {
        element = std::make_unique<SliderGroupDefinition>(id, data.sliderGroupData);
    } else if (data.kind == ElementKind::Stock) {
        element = std::make_unique<Stock>(id);
    } else if (data.kind == ElementKind::Data) {
        element = std::make_unique<DataVariable>(id);
    } else if (data.kind == ElementKind::Lookup) {
        auto alternatives = normalizedLookupAlternatives(data);
        if (!alternatives)
            return nullptr;
        element = std::make_unique<Lookup>(id, std::move(*alternatives));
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
        if (model->kind() != ElementKind::Lookup)
            model->setLookup(data.lookup);
        model->setParameterRange(data.parameterRange);
        model->setBoundaryCheck(defaultBoundaryData(data));
        model->setModelParameter(data.modelParameter);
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

bool Document::restore(const ElementSnapshot &data)
{
    const EntityId id = data.id == 0 ? m_nextId++ : data.id;
    if (find(id))
        return false;
    const QString normalized = normalizeIdentifier(data.displayName);
    if (data.kind <= ElementKind::Lookup && isReservedIdentifier(normalized)
        && !isConfigurationIdentifier(normalized))
        return false;
    std::unique_ptr<DocumentElement> element = makeElement(data, id, false);
    if (!element)
        return false;
    if (auto *model = dynamic_cast<ModelElement *>(element.get())) {
        if (model->kind() == ElementKind::Lookup)
            m_invokableIndex.insert(model->nameKey(), {InvokableKind::Lookup, id});
        else
            m_namedIndex.insert(model->nameKey(), {NamedKind::ModelElement, id, -1});
    }
    m_elements.emplace(id, std::move(element));
    m_nextId = std::max(m_nextId, id + 1);
    return true;
}

EntityId Document::restoreElement(const ElementSnapshot &data)
{
    const EntityId id = data.id == 0 ? m_nextId : data.id;
    return restore(data) ? id : 0;
}

bool Document::replaceDefinition(const ElementSnapshot &data)
{
    const ModelElement *current = dynamic_cast<const ModelElement *>(find(data.id));
    if (!current || !replaceableDefinitionKind(current->kind()) || !replaceableDefinitionKind(data.kind)
        || current->kind() == data.kind)
        return false;
    ElementSnapshot replacementData = data;
    replacementData.boundaryCheck.reset();
    std::unique_ptr<DocumentElement> replacement = makeElement(replacementData, data.id, true);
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
    if (oldName != model->displayName())
        updateReferences(data.id, oldName, model->displayName());
    return true;
}

bool Document::apply(const ElementSnapshot &data)
{
    DocumentElement *element = findMutable(data.id);
    if (!element)
        return restore(data);
    if (element->kind() != data.kind)
        return replaceDefinition(data);
    ElementSnapshot normalized = data;
    if (data.kind == ElementKind::Variable && literalVariableData(data))
        normalized.boundaryCheck.reset();
    if ((data.kind == ElementKind::LoopIdentifier && data.loopSerial <= 0)
        || (data.kind != ElementKind::LoopIdentifier && data.loopSerial != 0)
        || (data.kind == ElementKind::Chart && !validChartData(data.chartData))
        || (data.kind == ElementKind::SliderGroup && !validSliderGroupData(data.sliderGroupData)))
        return false;
    if (!validLookupData(data) || !validParameterData(data) || !validBoundaryData(normalized))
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
        if (model->kind() != ElementKind::Lookup)
            model->setLookup(data.lookup);
        model->setParameterRange(data.parameterRange);
        model->setBoundaryCheck(defaultBoundaryData(normalized));
        model->setModelParameter(data.modelParameter);
        if (auto *lookup = dynamic_cast<Lookup *>(model)) {
            auto alternatives = normalizedLookupAlternatives(data);
            if (!alternatives)
                return false;
            lookup->setAlternatives(std::move(*alternatives));
        }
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
    if (auto *chart = dynamic_cast<ChartDefinition *>(element))
        chart->setData(data.chartData);
    if (auto *group = dynamic_cast<SliderGroupDefinition *>(element))
        group->setData(data.sliderGroupData);
    if (auto *flow = dynamic_cast<Flow *>(element)) {
        if (flow->endpoints() != data.flowEndpoints)
            reconnectFlow(data.id, data.flowEndpoints.from, data.flowEndpoints.to);
    }
    if (auto *connector = dynamic_cast<Connector *>(element)) {
        if (connector->from() != data.from || connector->to() != data.to)
            reconnectConnector(data.id, data.from, data.to);
        connector->setAnnotations(data.polarity, data.delayMark);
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
    const QString oldNameKey = model->nameKey();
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
    for (auto it = m_monteCarloSettings.parameters.begin(); it != m_monteCarloSettings.parameters.end(); ++it) {
        if (!it.value().table)
            continue;
        auto *reference = std::get_if<DistributionLookupReference>(&*it.value().table);
        if (reference && reference->nameKey == oldNameKey)
            reference->nameKey = model->nameKey();
    }
    auto lookupSetting = m_monteCarloSettings.lookupParameters.find(oldNameKey);
    if (lookupSetting != m_monteCarloSettings.lookupParameters.end()) {
        const LookupChoiceDistributionSpec value = lookupSetting.value();
        m_monteCarloSettings.lookupParameters.erase(lookupSetting);
        m_monteCarloSettings.lookupParameters.insert(model->nameKey(), value);
    }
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
    Formula formula = makeFormula(equation);
    const std::optional<double> literal = numericLiteralValue(formula);
    const bool wasLiteral = numericLiteralValue(model->formula()).has_value();
    if (model->isModelParameter()
        && (!model->dimensions().isEmpty() || !literal || !std::isfinite(*literal))) {
        return false;
    }
    model->setEquation(std::move(formula));
    if (model->kind() == ElementKind::Variable) {
        if (literal)
            model->setBoundaryCheck(std::nullopt);
        else if (wasLiteral || !model->boundaryCheck())
            model->setBoundaryCheck(BoundaryCheck {});
    }
    if (model->isModelParameter()) {
        const auto &range = model->parameterRange();
        if (!range || *literal < range->minimum || *literal > range->maximum)
            model->setParameterRange(defaultSimulationRange(*literal));
    }
    return true;
}

bool Document::setInitialEquation(EntityId id, const QString &equation)
{
    auto *stock = dynamic_cast<Stock *>(findMutable(id));
    if (!stock)
        return false;
    Formula formula = makeFormula(equation);
    const std::optional<double> literal = numericLiteralValue(formula);
    if (stock->isModelParameter()
        && (!stock->dimensions().isEmpty() || !literal || !std::isfinite(*literal))) {
        return false;
    }
    stock->setInitialEquation(std::move(formula));
    if (stock->isModelParameter()) {
        const auto &range = stock->parameterRange();
        if (!range || *literal < range->minimum || *literal > range->maximum)
            stock->setParameterRange(defaultSimulationRange(*literal));
    }
    return true;
}

bool Document::setDimensions(EntityId id, const QVector<QString> &dimensions)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model || model->kind() == ElementKind::Lookup
        || (model->isModelParameter() && !dimensions.isEmpty())) {
        return false;
    }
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
    if (!model || model->isModelParameter())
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
    ViewId owner = 0;
    for (const auto &view : m_views) {
        if (view->isProjected(id))
            owner = view->id();
    }
    if (owner == 0)
        return false;
    const LoopKind previousKind = loop->loopKind();
    int serial = loop->serial();
    if (kind != previousKind) {
        serial = 1;
        for (const DocumentElement *element : view(owner).projectedElements()) {
            const auto *candidate = dynamic_cast<const LoopIdentifier *>(element);
            if (candidate && candidate->id() != id && candidate->loopKind() == kind)
                serial = std::max(serial, candidate->serial() + 1);
        }
    }
    loop->setData(kind, direction, name, serial);
    renumberLoops(owner, previousKind);
    if (kind != previousKind)
        renumberLoops(owner, kind);
    return true;
}

bool Document::setChart(EntityId id, ChartDefinition::Data data)
{
    auto *chart = dynamic_cast<ChartDefinition *>(findMutable(id));
    if (!chart || !validChartData(data))
        return false;
    chart->setData(std::move(data));
    return true;
}

bool Document::setSliderGroup(EntityId id, SliderGroupDefinition::Data data)
{
    auto *group = dynamic_cast<SliderGroupDefinition *>(findMutable(id));
    if (!group || !validSliderGroupData(data))
        return false;
    group->setData(std::move(data));
    return true;
}

bool Document::setLookup(EntityId id, const std::optional<LookupDefinition> &lookup)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model)
        return false;
    if (auto *independent = dynamic_cast<Lookup *>(model)) {
        if (!lookup)
            return false;
        independent->setAlternatives(independent->alternatives().withDefaultDefinition(*lookup));
        return true;
    }
    if (lookup && model->kind() != ElementKind::Variable && model->kind() != ElementKind::Flow)
        return false;
    model->setLookup(lookup);
    return true;
}

bool Document::setLookupAlternatives(EntityId id, const LookupAlternatives &alternatives)
{
    auto *lookup = dynamic_cast<Lookup *>(findMutable(id));
    if (!lookup)
        return false;
    lookup->setAlternatives(alternatives);
    return true;
}

bool Document::setModelParameterChoice(EntityId id, const QString &choiceKey)
{
    auto *lookup = dynamic_cast<Lookup *>(findMutable(id));
    if (!lookup || !lookup->isModelParameter())
        return false;
    auto alternatives = lookup->alternatives().withDefaultChoice(choiceKey);
    if (!alternatives)
        return false;
    lookup->setAlternatives(std::move(*alternatives));
    return true;
}

bool Document::setParameterRange(EntityId id, const std::optional<SimulationRange> &range)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model || !model->isModelParameter() || !range || !range->isValid())
        return false;
    model->setParameterRange(range);
    return true;
}

bool Document::setBoundaryCheck(EntityId id, const BoundaryCheck &boundary)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model || (model->kind() != ElementKind::Stock && model->kind() != ElementKind::Flow
            && model->kind() != ElementKind::Variable)
        || (model->kind() == ElementKind::Variable && numericLiteralValue(model->formula()))
        || !validBoundaryValues(model->kind(), boundary)) {
        return false;
    }
    model->setBoundaryCheck(boundary);
    return true;
}

bool Document::setModelParameter(EntityId id, bool parameter)
{
    auto *model = dynamic_cast<ModelElement *>(findMutable(id));
    if (!model)
        return false;
    if (!parameter) {
        model->setModelParameter(false);
        model->setParameterRange(std::nullopt);
        return true;
    }
    if (dynamic_cast<Lookup *>(model)) {
        model->setModelParameter(true);
        model->setParameterRange(std::nullopt);
        return true;
    }
    const auto kind = scalarLiteralTargetKind(id);
    const std::optional<double> value = scalarLiteralTargetValue(id);
    if (!kind || !value)
        return false;
    model->setModelParameter(true);
    model->setParameterRange(defaultSimulationRange(*value));
    return true;
}

bool Document::setPosition(ViewId viewId, EntityId id, Vec2 position)
{
    ViewDefinition *view = viewData(viewId);
    if (!view || !view->isProjected(id))
        return false;
    view->m_projections[id].position = position;
    for (const DocumentElement *element : view->projectedElements()) {
        if (element->kind() != ElementKind::Flow)
            continue;
        const Flow &flow = static_cast<const Flow &>(*element);
        if (flow.endpoints().from != id && flow.endpoints().to != id)
            continue;
        if (!view->isProjected(flow.endpoints().from) || !view->isProjected(flow.endpoints().to))
            continue;
        const Vec2 source = view->position(flow.endpoints().from);
        const Vec2 target = view->position(flow.endpoints().to);
        view->m_projections[element->id()].position = {(source.x + target.x) / 2.0, (source.y + target.y) / 2.0};
    }
    return true;
}

bool Document::setFontStyle(ViewId viewId, EntityId id, const FontStyle &font)
{
    ViewDefinition *view = viewData(viewId);
    const DocumentElement *element = find(id);
    if (!view || !view->isProjected(id) || !element || !validFontData(element->kind(), font))
        return false;
    view->m_projections[id].font = font;
    return true;
}

bool Document::reconnectFlow(EntityId id, EntityId from, EntityId to)
{
    auto *flow = dynamic_cast<Flow *>(findMutable(id));
    if (!flow || !validFlowConnection(id, from, to))
        return false;
    flow->setEndpoints({from, to});
    for (auto &view : m_views) {
        if (!view->isProjected(id) || !view->isProjected(from) || !view->isProjected(to))
            continue;
        const Vec2 source = view->position(from);
        const Vec2 target = view->position(to);
        view->m_projections[id].position = {(source.x + target.x) / 2.0, (source.y + target.y) / 2.0};
    }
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

bool Document::setRoute(ViewId viewId, EntityId id, const Route &route)
{
    ViewDefinition *view = viewData(viewId);
    const DocumentElement *element = find(id);
    if (!view || !view->isProjected(id) || !element || !validRouteData(element->kind(), route))
        return false;
    view->m_projections[id].route = route;
    return true;
}

bool Document::setSimulationSettings(const SimulationSettings &settings)
{
    if (!settings.isValid())
        return false;
    m_simulationSettings = settings;
    return true;
}

bool Document::setInteractiveSimulationSettings(const InteractiveSimulationSettings &settings)
{
    if (!settings.isValid())
        return false;
    m_interactiveSimulationSettings = settings;
    return true;
}

bool Document::setMonteCarloSettings(const MonteCarloSettings &settings)
{
    if (settings.sampleCount <= 0)
        return false;
    const DistributionTableValues lookupTables = distributionTableValues(*this);
    for (auto it = settings.parameters.constBegin(); it != settings.parameters.constEnd(); ++it) {
        const ModelElement *parameter = findByNameKey(it.key());
        if (!parameter || !isModelParameter(parameter->id())
            || !validateDistributionSpec(it.value(), lookupTables).isEmpty())
            return false;
    }
    for (auto it = settings.lookupParameters.constBegin(); it != settings.lookupParameters.constEnd(); ++it) {
        const ModelElement *parameter = findByNameKey(it.key());
        if (!parameter || parameter->kind() != ElementKind::Lookup || !isModelParameter(parameter->id())
            || !validateLookupChoiceDistributionSpec(it.value(), static_cast<const Lookup *>(parameter)->alternatives()).isEmpty())
            return false;
    }
    m_monteCarloSettings = settings;
    return true;
}

void Document::clear()
{
    m_elements.clear();
    m_namedIndex.clear();
    m_dimensions.clear();
    m_invokableIndex.clear();
    m_macros.clear();
    m_assertions.clear();
    m_nextNameSuffix.clear();
    m_views.clear();
    m_views.push_back(std::make_unique<ViewDefinition>(*this, kDefaultViewId, QStringLiteral("Default"), 1));
    m_nextViewId = kDefaultViewId + 1;
    m_nextLayerId = 2;
    m_simulationSettings = {};
    m_interactiveSimulationSettings = {};
    m_monteCarloSettings = {};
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
    for (ConditionalAssertion &assertion : m_assertions) {
        auto rebuiltAssertion = makeAssertion(assertion.data());
        if (rebuiltAssertion)
            assertion = std::move(*rebuiltAssertion);
    }
}

bool Document::validChartData(const ChartDefinition::Data &data)
{
    if (!std::isfinite(data.width) || !std::isfinite(data.height) || data.width < 240.0 || data.height < 180.0)
        return false;
    if (!data.variableNameKey.isEmpty() && data.variableNameKey.trimmed().isEmpty())
        return false;
    if (data.timeRange && (!std::isfinite(data.timeRange->minimum) || !std::isfinite(data.timeRange->maximum)
            || data.timeRange->minimum >= data.timeRange->maximum))
        return false;
    if (data.valueRange && (!std::isfinite(data.valueRange->minimum) || !std::isfinite(data.valueRange->maximum)
            || data.valueRange->minimum >= data.valueRange->maximum))
        return false;
    return true;
}

bool Document::validSliderGroupData(const SliderGroupDefinition::Data &data) const
{
    if (!std::isfinite(data.width) || !std::isfinite(data.height) || data.width < 200.0 || data.height < 60.0)
        return false;
    QSet<EntityId> unique;
    for (EntityId id : data.parameterIds) {
        if (id == 0 || !find(id) || unique.contains(id))
            return false;
        unique.insert(id);
    }
    return true;
}

bool Document::validFontData(ElementKind kind, const FontStyle &font)
{
    if (font.pointSize < 0)
        return false;
    return kind <= ElementKind::Lookup || kind == ElementKind::Comment || kind == ElementKind::LoopIdentifier
        || kind == ElementKind::Chart || kind == ElementKind::SliderGroup || font == FontStyle {};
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
    return source && target && from != to
        && dynamic_cast<const ModelElement *>(source) && dynamic_cast<const ModelElement *>(target);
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
        if (auto *chart = dynamic_cast<ChartDefinition *>(entry.second.get())) {
            ChartDefinition::Data data = chart->data();
            if (data.variableNameKey == rename.oldNameKey)
                data.variableNameKey = normalizeIdentifier(newName);
            chart->setData(std::move(data));
        }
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
    for (ConditionalAssertion &assertion : m_assertions) {
        ConditionalAssertionData data = assertion.data();
        const QString precondition = renameReferenceSource(data.precondition, oldName, symbols, rename);
        QVector<QString> consequences;
        bool changed = precondition != data.precondition;
        data.precondition = precondition;
        for (const QString &consequence : data.consequences) {
            const QString updated = renameReferenceSource(consequence, oldName, symbols, rename);
            changed = changed || updated != consequence;
            consequences.push_back(updated);
        }
        data.consequences = consequences;
        if (changed) {
            auto updated = makeAssertion(std::move(data));
            if (updated)
                assertion = std::move(*updated);
        }
    }
}

} // namespace qds::core
