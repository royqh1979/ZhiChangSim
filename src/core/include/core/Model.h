#pragma once

#include <core/Data.h>
#include <core/Element.h>
#include <core/ElementRange.h>
#include <core/formula/Formula.h>
#include <core/Lookup.h>
#include <core/SimulationAssertions.h>

#include <algorithm>
#include <cstddef>
#include <cmath>
#include <optional>
#include <QString>
#include <utility>
#include <QVector>
#include <vector>

namespace qds::core {

struct ArrayElementEquation {
    QVector<std::size_t> indices;
    QString equation;

    bool operator==(const ArrayElementEquation &other) const { return indices == other.indices && equation == other.equation; }
    bool operator!=(const ArrayElementEquation &other) const { return !(*this == other); }
};

class ArrayElementFormula
{
public:
    ArrayElementFormula(QVector<std::size_t> indices, Formula formula)
        : m_indices(std::move(indices))
        , m_formula(std::move(formula))
    {
    }

    const QVector<std::size_t> &indices() const { return m_indices; }
    const Formula &formula() const { return m_formula; }
    const QString &equation() const { return m_formula.source(); }

private:
    QVector<std::size_t> m_indices;
    Formula m_formula;
};

enum class ScalarLiteralTargetKind {
    LiteralVariable,
    StockInitialValue,
    ConstantFlow
};

struct SimulationRange {
    double minimum = 0.0;
    double maximum = 0.0;
    double step = 0.0;

    bool isValid() const
    {
        return std::isfinite(minimum) && std::isfinite(maximum) && std::isfinite(step)
            && minimum <= maximum && step > 0.0;
    }
    bool operator==(const SimulationRange &other) const
    {
        return minimum == other.minimum && maximum == other.maximum && step == other.step;
    }
    bool operator!=(const SimulationRange &other) const { return !(*this == other); }
};

inline SimulationRange defaultSimulationRange(double value)
{
    const double span = std::max(1.0, std::abs(value));
    return {value - span, value + span, span / 100.0};
}

class ModelElement : public DocumentElement
{
public:
    const QString &displayName() const { return m_displayName; }
    const QString &nameKey() const { return m_nameKey; }
    const QString &equation() const { return m_formula.source(); }
    const Formula &formula() const { return m_formula; }
    const QVector<QString> &dimensions() const { return m_dimensions; }
    const std::vector<ArrayElementFormula> &elementEquations() const { return m_elementFormulas; }
    const QString &unit() const { return m_unit; }
    const QString &comment() const { return m_comment; }
    virtual const LookupDefinition *lookup() const { return m_lookup ? &*m_lookup : nullptr; }
    const std::optional<SimulationRange> &parameterRange() const { return m_parameterRange; }
    const std::optional<BoundaryCheck> &boundaryCheck() const { return m_boundaryCheck; }
    bool isModelParameter() const { return m_modelParameter; }

protected:
    ModelElement(EntityId id, ElementKind kind)
        : DocumentElement(id, kind)
    {
        if (kind == ElementKind::Stock || kind == ElementKind::Flow || kind == ElementKind::Variable) {
            m_boundaryCheck = BoundaryCheck {kind == ElementKind::Stock || kind == ElementKind::Flow,
                0.0, std::numeric_limits<double>::infinity()};
        }
    }

private:
    friend class Document;

    void setName(QString displayName, QString nameKey)
    {
        m_displayName = std::move(displayName);
        m_nameKey = std::move(nameKey);
    }
    void setFormulaData(Formula formula, QVector<QString> dimensions,
        std::vector<ArrayElementFormula> elementFormulas)
    {
        m_formula = std::move(formula);
        m_dimensions = std::move(dimensions);
        m_elementFormulas = std::move(elementFormulas);
    }
    void setEquation(Formula formula)
    {
        m_formula = std::move(formula);
        m_elementFormulas.clear();
    }
    void setDimensions(QVector<QString> dimensions)
    {
        m_dimensions = std::move(dimensions);
        m_elementFormulas.clear();
    }
    void setElementEquations(std::vector<ArrayElementFormula> equations)
    {
        m_formula = Formula {};
        m_elementFormulas = std::move(equations);
    }
    void setUnit(QString unit) { m_unit = std::move(unit); }
    void setComment(QString comment) { m_comment = std::move(comment); }
    void setLookup(std::optional<LookupDefinition> lookup) { m_lookup = std::move(lookup); }
    void setParameterRange(std::optional<SimulationRange> range) { m_parameterRange = range; }
    void setBoundaryCheck(std::optional<BoundaryCheck> boundary) { m_boundaryCheck = std::move(boundary); }
    void setModelParameter(bool parameter) { m_modelParameter = parameter; }

    QVector<ArrayElementEquation> elementEquationData() const
    {
        QVector<ArrayElementEquation> result;
        for (const ArrayElementFormula &entry : m_elementFormulas)
            result.push_back({entry.indices(), entry.equation()});
        return result;
    }

    QString m_displayName;
    QString m_nameKey;
    Formula m_formula;
    QVector<QString> m_dimensions;
    std::vector<ArrayElementFormula> m_elementFormulas;
    QString m_unit;
    QString m_comment;
    std::optional<LookupDefinition> m_lookup;
    std::optional<SimulationRange> m_parameterRange;
    std::optional<BoundaryCheck> m_boundaryCheck;
    bool m_modelParameter = false;
};

class Stock final : public ModelElement
{
public:
    explicit Stock(EntityId id)
        : ModelElement(id, ElementKind::Stock)
    {
    }

    const QString &initialEquation() const { return m_initialFormula.source(); }
    const Formula &initialFormula() const { return m_initialFormula; }

private:
    friend class Document;
    void setInitialEquation(Formula formula) { m_initialFormula = std::move(formula); }

    Formula m_initialFormula;
};

class Variable final : public ModelElement
{
public:
    Variable(EntityId id, ElementKind kind)
        : ModelElement(id, kind)
    {
    }
};

class DataVariable final : public ModelElement
{
public:
    explicit DataVariable(EntityId id)
        : ModelElement(id, ElementKind::Data)
    {
    }

    DataInterpolationMode interpolationMode() const { return m_interpolationMode; }
    const DataSeries &rawSeries() const { return m_rawSeries; }

private:
    friend class Document;

    void setInterpolationMode(DataInterpolationMode mode) { m_interpolationMode = mode; }
    void setRawSeries(DataSeries series) { m_rawSeries = std::move(series); }

    DataInterpolationMode m_interpolationMode = DataInterpolationMode::Interpolate;
    DataSeries m_rawSeries;
};

class Lookup final : public ModelElement
{
public:
    Lookup(EntityId id, LookupAlternatives alternatives)
        : ModelElement(id, ElementKind::Lookup)
        , m_alternatives(std::move(alternatives))
    {
    }

    const LookupAlternatives &alternatives() const { return m_alternatives; }
    const LookupDefinition *lookup() const override
    {
        const LookupAlternative *choice = m_alternatives.defaultAlternative();
        return choice ? &choice->definition() : nullptr;
    }

private:
    friend class Document;
    void setAlternatives(LookupAlternatives alternatives) { m_alternatives = std::move(alternatives); }

    LookupAlternatives m_alternatives;
};

struct FlowEndpoints {
    EntityId from = 0;
    EntityId to = 0;

    bool operator==(const FlowEndpoints &other) const { return from == other.from && to == other.to; }
    bool operator!=(const FlowEndpoints &other) const { return !(*this == other); }
};

class Flow final : public ModelElement
{
public:
    explicit Flow(EntityId id)
        : ModelElement(id, ElementKind::Flow)
    {
    }

    const FlowEndpoints &endpoints() const { return m_endpoints; }

private:
    friend class Document;
    void setEndpoints(FlowEndpoints endpoints) { m_endpoints = endpoints; }

    FlowEndpoints m_endpoints;
};

class Document;
using ModelRange = ElementRange<ModelElement>;

class Model
{
public:
    explicit Model(const Document &document)
        : m_document(document)
    {
    }

    ModelRange elements() const;
    const ModelElement *findByName(const QString &name) const;
    const ModelElement *findByNameKey(const QString &nameKey) const;

private:
    const Document &m_document;
};

} // namespace qds::core
