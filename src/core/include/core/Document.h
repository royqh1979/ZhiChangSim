#pragma once

#include <core/Diagram.h>
#include <core/Dimension.h>
#include <core/Macro.h>
#include <core/Model.h>
#include <core/SimulationSettings.h>
#include <core/experiment/ParameterDistribution.h>

#include <QHash>
#include <QString>
#include <QVector>
#include <map>
#include <memory>
#include <optional>
#include <unordered_map>

namespace qds::core {

struct ElementSnapshot {
    EntityId id = 0;
    ElementKind kind = ElementKind::Stock;
    QString displayName;
    QString equation;
    QString initialEquation;
    QVector<QString> dimensions;
    QVector<ArrayElementEquation> elementEquations;
    QString unit;
    QString comment;
    std::optional<LookupDefinition> lookup;
    std::optional<LookupAlternatives> lookupAlternatives;
    std::optional<SimulationRange> parameterRange;
    std::optional<BoundaryCheck> boundaryCheck;
    bool modelParameter = false;
    DataInterpolationMode dataInterpolation = DataInterpolationMode::Interpolate;
    DataSeries rawSeries;
    QString content;
    LoopKind loopKind = LoopKind::Generic;
    LoopDirection loopDirection = LoopDirection::Clockwise;
    QString loopName;
    int loopSerial = 0;
    FlowEndpoints flowEndpoints;
    EntityId from = 0;
    EntityId to = 0;
    ConnectorPolarity polarity = ConnectorPolarity::None;
    bool delayMark = false;
    ChartDefinition::Data chartData;
    SliderGroupDefinition::Data sliderGroupData;

    bool operator==(const ElementSnapshot &other) const
    {
        return id == other.id && kind == other.kind && displayName == other.displayName && equation == other.equation
            && dimensions == other.dimensions && elementEquations == other.elementEquations
            && initialEquation == other.initialEquation && unit == other.unit && comment == other.comment
            && lookup == other.lookup && lookupAlternatives == other.lookupAlternatives
            && dataInterpolation == other.dataInterpolation && rawSeries == other.rawSeries
            && content == other.content && parameterRange == other.parameterRange && modelParameter == other.modelParameter
            && boundaryCheck == other.boundaryCheck
            && flowEndpoints == other.flowEndpoints && loopKind == other.loopKind
            && loopDirection == other.loopDirection && loopName == other.loopName && loopSerial == other.loopSerial
            && from == other.from && to == other.to && polarity == other.polarity && delayMark == other.delayMark
            && chartData == other.chartData && sliderGroupData == other.sliderGroupData;
    }
    bool operator!=(const ElementSnapshot &other) const { return !(*this == other); }
};

std::optional<ScalarLiteralTargetKind> scalarLiteralTargetKind(const ElementSnapshot &data);
std::optional<double> scalarLiteralTargetValue(const ElementSnapshot &data);
void applyImportedParameterDefaults(ElementSnapshot &data);

struct ViewSnapshot {
    ViewId id = 0;
    QString name;
    LayerId defaultLayerId = 0;
    QVector<LayerData> layers;
    QVector<ElementSnapshot> ownedElements;
    QVector<ElementViewSnapshot> projections;
};

class Document
{
public:
    Document();
    Document(Document &&other) noexcept;
    Document &operator=(Document &&other) noexcept;
    Document(const Document &) = delete;
    Document &operator=(const Document &) = delete;

    const DocumentElement *find(EntityId id) const;
    const ModelElement *findByName(const QString &name) const;
    const ModelElement *findByNameKey(const QString &nameKey) const;
    const Dimension *findDimensionByKey(const QString &nameKey) const;
    bool isLiteralVariable(EntityId id) const;
    bool isScalarLiteralVariable(EntityId id) const;
    std::optional<ScalarLiteralTargetKind> scalarLiteralTargetKind(EntityId id) const;
    std::optional<double> scalarLiteralTargetValue(EntityId id) const;
    bool isModelParameter(EntityId id) const;
    std::optional<quint32> noiseSeed() const;
    bool setNoiseSeed(std::optional<quint32> seed);
    const Dimension *findDimension(const QString &name) const;
    const QVector<Dimension> &dimensions() const { return m_dimensions; }
    bool defineDimension(const QString &displayName, std::size_t size);
    bool defineDimension(const QString &displayName, const QVector<QString> &elements);
    bool removeDimension(const QString &nameKey);
    bool defineMacro(MacroDefinitionData macro);
    bool setMacro(MacroDefinitionData macro);
    bool removeMacro(const MacroSignature &signature);
    bool updateMacro(const MacroSignature &signature, MacroDefinitionData macro);
    const MacroDefinition *findMacro(const QString &name, int argumentCount, int outputCount = 1) const;
    const MacroDefinition *findMacroByNameKey(const QString &nameKey, int argumentCount, int outputCount = 1) const;
    MacroRange macros() const { return MacroRange(m_macros); }
    bool defineAssertion(ConditionalAssertionData data);
    bool restoreAssertion(ConditionalAssertionData data, int index);
    bool setAssertion(const QString &nameKey, ConditionalAssertionData data);
    bool removeAssertion(const QString &nameKey);
    const ConditionalAssertion *findAssertion(const QString &nameKey) const;
    const std::vector<ConditionalAssertion> &assertions() const { return m_assertions; }

    ElementRange<DocumentElement> elements() const { return ElementRange<DocumentElement>(m_elements); }
    const Model &model() const { return m_model; }
    QVector<const ViewDefinition *> views() const;
    const ViewDefinition &view(ViewId id) const;
    ViewId createView(const QString &name);
    ViewId duplicateView(ViewId id);
    bool renameView(ViewId id, const QString &name);
    bool moveView(ViewId id, int newIndex);
    bool removeView(ViewId id);
    ViewSnapshot captureView(ViewId id) const;
    bool applyView(const ViewSnapshot &snapshot, int index);

    LayerId createLayer(ViewId viewId, const QString &name = {});
    bool restoreLayer(ViewId viewId, const LayerData &data, int index = -1);
    bool renameLayer(ViewId viewId, LayerId id, const QString &name);
    bool setLayerState(ViewId viewId, LayerId id, bool visible, bool selectable, bool locked);
    bool moveLayer(ViewId viewId, LayerId id, int newIndex);
    bool removeLayer(ViewId viewId, LayerId id);
    bool setElementLayer(ViewId viewId, EntityId id, LayerId layerId);
    QVector<EntityId> projectionCascade(ViewId viewId, const QVector<EntityId> &ids) const;
    bool removeProjection(ViewId viewId, EntityId id);
    bool addProjection(ViewId viewId, EntityId id, const ViewProjection &projection);
    bool applyProjection(const ElementViewSnapshot &snapshot);
    std::optional<ElementViewSnapshot> captureProjection(ViewId viewId, EntityId id) const;
    EntityId findConnector(EntityId from, EntityId to) const;
    const SimulationSettings &simulationSettings() const { return m_simulationSettings; }
    bool setSimulationSettings(const SimulationSettings &settings);
    const InteractiveSimulationSettings &interactiveSimulationSettings() const { return m_interactiveSimulationSettings; }
    bool setInteractiveSimulationSettings(const InteractiveSimulationSettings &settings);
    const MonteCarloSettings &monteCarloSettings() const { return m_monteCarloSettings; }
    bool setMonteCarloSettings(const MonteCarloSettings &settings);

    EntityId createVariable(ViewId viewId, ElementKind kind, Vec2 position = {});
    EntityId createLookup(ViewId viewId, Vec2 position = {});
    EntityId createFlow(ViewId viewId, EntityId from, EntityId to);
    EntityId createConnector(ViewId viewId, EntityId from, EntityId to,
        ConnectorPolarity polarity = ConnectorPolarity::None);
    EntityId createCloud(ViewId viewId, Vec2 position = {});
    EntityId createComment(ViewId viewId, const QString &text, Vec2 position = {});
    EntityId createLoopIdentifier(ViewId viewId, LoopKind kind, LoopDirection direction,
        QString name = {}, Vec2 position = {});
    EntityId createChart(ViewId viewId, ChartDefinition::Data data, Vec2 position = {});
    EntityId createSliderGroup(ViewId viewId, SliderGroupDefinition::Data data, Vec2 position = {});

    QVector<EntityId> cascade(EntityId id) const;
    QVector<EntityId> remove(EntityId id);
    bool restore(const ElementSnapshot &data);
    EntityId restoreElement(const ElementSnapshot &data);
    bool replaceDefinition(const ElementSnapshot &data);
    bool apply(const ElementSnapshot &data);
    std::optional<ElementSnapshot> capture(EntityId id) const;

    bool canRename(EntityId id, const QString &displayName) const;
    bool rename(EntityId id, const QString &displayName);
    bool setEquation(EntityId id, const QString &equation);
    bool setInitialEquation(EntityId id, const QString &equation);
    bool setDimensions(EntityId id, const QVector<QString> &dimensions);
    bool setElementEquation(EntityId id, const QVector<std::size_t> &indices, const QString &equation);
    bool setUnit(EntityId id, const QString &unit);
    bool setComment(EntityId id, const QString &comment);
    bool setDataInterpolationMode(EntityId id, DataInterpolationMode mode);
    bool setRawSeries(EntityId id, const DataSeries &series);
    bool setDataDefinition(EntityId id, const QString &equation, DataInterpolationMode mode, const DataSeries &series);
    bool setCommentContent(EntityId id, const QString &content);
    bool setLoopIdentifier(EntityId id, LoopKind kind, LoopDirection direction, const QString &name);
    bool setChart(EntityId id, ChartDefinition::Data data);
    bool setSliderGroup(EntityId id, SliderGroupDefinition::Data data);
    bool setLookup(EntityId id, const std::optional<LookupDefinition> &lookup);
    bool setLookupAlternatives(EntityId id, const LookupAlternatives &alternatives);
    bool setModelParameterChoice(EntityId id, const QString &choiceKey);
    bool setParameterRange(EntityId id, const std::optional<SimulationRange> &range);
    bool setBoundaryCheck(EntityId id, const BoundaryCheck &boundary);
    bool setModelParameter(EntityId id, bool parameter);
    bool setPosition(ViewId viewId, EntityId id, Vec2 position);
    bool setFontStyle(ViewId viewId, EntityId id, const FontStyle &font);
    bool reconnectFlow(EntityId id, EntityId from, EntityId to);
    bool reconnectConnector(EntityId id, EntityId from, EntityId to);
    bool setConnectorAnnotations(EntityId id, ConnectorPolarity polarity, bool delayMark);
    bool setRoute(ViewId viewId, EntityId id, const Route &route);
    void clear();
    void rebuildFormulas();

private:
    friend class Model;
    friend class ViewDefinition;

    DocumentElement *findMutable(EntityId id);
    ViewDefinition *viewData(ViewId id);
    const ViewDefinition *viewData(ViewId id) const;
    std::unique_ptr<DocumentElement> makeElement(const ElementSnapshot &data, EntityId id, bool replacing);

    template <typename T>
    EntityId insert(ViewId viewId, std::unique_ptr<T> element, Vec2 position);
    bool defineDimensionData(Dimension dimension);
    bool validRename(EntityId id, const QString &displayName) const;
    bool validViewName(ViewId id, const QString &name) const;
    bool validLayerName(ViewId viewId, LayerId id, const QString &name) const;
    bool validFlowEndpoint(EntityId id) const;
    bool validFlowConnection(EntityId ignoredId, EntityId from, EntityId to) const;
    bool validConnectorEndpoints(EntityId from, EntityId to) const;
    bool validConnectorConnection(EntityId ignoredId, EntityId from, EntityId to) const;
    static bool validFontData(ElementKind kind, const FontStyle &font);
    static bool validRouteData(ElementKind kind, const Route &route);
    static bool validChartData(const ChartDefinition::Data &data);
    bool validSliderGroupData(const SliderGroupDefinition::Data &data) const;
    bool prepareMacro(MacroDefinitionData &macro) const;
    QVector<FormulaSymbol> formulaSymbols(const QVector<FormulaSymbol> &locals = {}) const;
    Formula makeFormula(const QString &source, const QVector<FormulaSymbol> &locals = {}) const;
    std::vector<ArrayElementFormula> makeElementFormulas(const QVector<ArrayElementEquation> &equations,
        const QVector<FormulaSymbol> &locals = {}) const;
    std::unique_ptr<MacroDefinition> makeMacro(const MacroDefinitionData &macro);
    std::optional<ConditionalAssertion> makeAssertion(ConditionalAssertionData data) const;
    bool hasMacroName(const QString &nameKey) const;
    bool hasName(const QString &nameKey) const;
    bool validArrayData(const QVector<QString> &dimensions, const QVector<ArrayElementEquation> &elementEquations,
        const QString &equation) const;
    QString uniqueName(ElementKind kind);
    void renumberLoops(ViewId viewId, LoopKind kind);
    void updateReferences(EntityId id, const QString &oldName, const QString &newName);

    enum class NamedKind { ModelElement, Dimension };
    struct NamedBinding {
        NamedKind kind = NamedKind::ModelElement;
        EntityId element = 0;
        int dimension = -1;
    };
    enum class InvokableKind { Macro, Lookup };
    struct InvokableBinding {
        InvokableKind kind = InvokableKind::Macro;
        EntityId element = 0;
    };

    std::unordered_map<EntityId, std::unique_ptr<DocumentElement>> m_elements;
    QHash<QString, NamedBinding> m_namedIndex;
    QVector<Dimension> m_dimensions;
    QHash<QString, InvokableBinding> m_invokableIndex;
    std::map<MacroSignature, std::unique_ptr<MacroDefinition>> m_macros;
    std::vector<ConditionalAssertion> m_assertions;
    std::unordered_map<ElementKind, std::uint64_t> m_nextNameSuffix;
    EntityId m_nextId = 1;
    Model m_model;
    std::vector<std::unique_ptr<ViewDefinition>> m_views;
    ViewId m_nextViewId = kDefaultViewId + 1;
    LayerId m_nextLayerId = 2;
    SimulationSettings m_simulationSettings;
    InteractiveSimulationSettings m_interactiveSimulationSettings;
    MonteCarloSettings m_monteCarloSettings;
};

} // namespace qds::core
