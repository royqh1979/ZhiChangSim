#pragma once

#include <QHash>
#include <QString>
#include <QVector>

#include <cstddef>
#include <memory>
#include <optional>
#include <utility>

namespace qds::core {

class Document;
class SimulationPlan;

enum class LookupKind {
    Continuous,
    Extrapolate,
    Discrete
};

class LookupDefinition
{
public:
    static std::optional<LookupDefinition> create(QVector<double> x, QVector<double> y, LookupKind kind);

    LookupKind kind() const { return m_kind; }
    const QVector<double> &x() const { return m_x; }
    const QVector<double> &y() const { return m_y; }
    double evaluate(double input) const;
    double evaluateExtrapolate(double input) const;
    double evaluateForward(double input) const;
    double evaluateBackward(double input) const;
    double area(double start, double end) const;
    double areaExtrapolate(double start, double end) const;
    double invert(double output) const;
    double invertExtrapolate(double output) const;
    double slope(double input, int mode) const;

    bool operator==(const LookupDefinition &other) const
    {
        return m_kind == other.m_kind && m_x == other.m_x && m_y == other.m_y;
    }
    bool operator!=(const LookupDefinition &other) const { return !(*this == other); }

private:
    LookupDefinition(QVector<double> x, QVector<double> y, LookupKind kind);
    double valueAt(double input, bool extrapolate) const;
    double areaImpl(double start, double end, bool extrapolate) const;

    LookupKind m_kind;
    QVector<double> m_x;
    QVector<double> m_y;
};

class LookupAlternative
{
public:
    LookupAlternative(QString choiceKey, QString displayName, LookupDefinition definition)
        : m_choiceKey(std::move(choiceKey))
        , m_displayName(std::move(displayName))
        , m_definition(std::move(definition))
    {
    }

    const QString &choiceKey() const { return m_choiceKey; }
    const QString &displayName() const { return m_displayName; }
    const LookupDefinition &definition() const { return m_definition; }

    bool operator==(const LookupAlternative &other) const
    {
        return m_choiceKey == other.m_choiceKey && m_displayName == other.m_displayName
            && m_definition == other.m_definition;
    }
    bool operator!=(const LookupAlternative &other) const { return !(*this == other); }

private:
    QString m_choiceKey;
    QString m_displayName;
    LookupDefinition m_definition;
};

class LookupAlternatives
{
public:
    static std::optional<LookupAlternatives> create(QVector<LookupAlternative> choices, QString defaultChoiceKey);

    const QVector<LookupAlternative> &choices() const { return m_choices; }
    const QString &defaultChoiceKey() const { return m_defaultChoiceKey; }
    const LookupAlternative *find(const QString &choiceKey) const;
    const LookupAlternative *defaultAlternative() const { return find(m_defaultChoiceKey); }
    LookupAlternatives withDefaultDefinition(const LookupDefinition &definition) const;
    std::optional<LookupAlternatives> withDefaultChoice(const QString &choiceKey) const;

    bool operator==(const LookupAlternatives &other) const
    {
        return m_choices == other.m_choices && m_defaultChoiceKey == other.m_defaultChoiceKey;
    }
    bool operator!=(const LookupAlternatives &other) const { return !(*this == other); }

private:
    LookupAlternatives(QVector<LookupAlternative> choices, QString defaultChoiceKey)
        : m_choices(std::move(choices))
        , m_defaultChoiceKey(std::move(defaultChoiceKey))
    {
    }

    QVector<LookupAlternative> m_choices;
    QString m_defaultChoiceKey;
};

using LookupAlternativesValues = QHash<QString, LookupAlternatives>;

class SimulationLookupValues
{
public:
    int size() const { return m_values.size(); }
    const LookupDefinition *lookup(std::size_t index) const
    {
        return index < static_cast<std::size_t>(m_values.size()) ? &m_values[static_cast<int>(index)] : nullptr;
    }

    std::shared_ptr<const SimulationLookupValues> withChoices(const QHash<QString, QString> &choiceKeys,
        const QHash<QString, LookupAlternatives> &alternatives) const;

    bool operator==(const SimulationLookupValues &other) const
    {
        return m_nameKeys == other.m_nameKeys && m_values == other.m_values;
    }
    bool operator!=(const SimulationLookupValues &other) const { return !(*this == other); }

private:
    friend std::shared_ptr<const SimulationLookupValues> prepareSimulationLookupValues(
        const SimulationPlan &plan, const Document &document);
    explicit SimulationLookupValues(QVector<QString> nameKeys, QVector<LookupDefinition> values)
        : m_nameKeys(std::move(nameKeys))
        , m_values(std::move(values))
    {
    }

    QVector<QString> m_nameKeys;
    QVector<LookupDefinition> m_values;
};

std::shared_ptr<const SimulationLookupValues> prepareSimulationLookupValues(
    const SimulationPlan &plan, const Document &document);

} // namespace qds::core
