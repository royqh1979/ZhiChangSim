#pragma once

#include <core/MissingValue.h>
#include <core/Value.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <QHash>
#include <QVector>

namespace qds::core {

class Document;
class SimulationPlan;
class SimulationExecution;
struct SimulationCompileResult;
struct SimulationDataPreparationResult;
struct SimulationDataPreparationContext;

enum class DataInterpolationMode {
    Interpolate,
    HoldBackward,
    LookForward,
    Raw
};

class DataSeries
{
public:
    DataSeries() = default;

    static std::optional<DataSeries> create(QVector<double> times, QVector<Value> values);

    int size() const { return m_times.size(); }
    bool isEmpty() const { return m_times.isEmpty(); }
    const QVector<double> &times() const { return m_times; }
    const QVector<Value> &values() const { return m_values; }
    bool hasMissingArrayElements() const { return m_hasMissingArrayElements; }

    bool operator==(const DataSeries &other) const { return m_times == other.m_times && m_values == other.m_values; }
    bool operator!=(const DataSeries &other) const { return !(*this == other); }

private:
    DataSeries(QVector<double> times, QVector<Value> values, bool hasMissingArrayElements)
        : m_times(std::move(times))
        , m_values(std::move(values))
        , m_hasMissingArrayElements(hasMissingArrayElements)
    {
    }

    QVector<double> m_times;
    QVector<Value> m_values;
    bool m_hasMissingArrayElements = false;
};

class SimulationDataOptions
{
public:
    int size() const { return m_modes.size(); }
    const DataInterpolationMode *interpolationMode(std::size_t index) const
    {
        return index < static_cast<std::size_t>(m_modes.size()) ? &m_modes[static_cast<int>(index)] : nullptr;
    }

    bool operator==(const SimulationDataOptions &other) const { return m_modes == other.m_modes; }
    bool operator!=(const SimulationDataOptions &other) const { return !(*this == other); }

private:
    friend std::shared_ptr<const SimulationDataOptions> prepareSimulationDataOptions(
        const SimulationPlan &plan, const Document &document);
    explicit SimulationDataOptions(QVector<DataInterpolationMode> modes)
        : m_modes(std::move(modes))
    {
    }

    QVector<DataInterpolationMode> m_modes;
};

std::shared_ptr<const SimulationDataOptions> prepareSimulationDataOptions(
    const SimulationPlan &plan, const Document &document);

class DataSnapshot
{
public:
    int size() const { return m_series.size(); }
    const DataSeries *series(std::size_t index) const
    {
        return index < static_cast<std::size_t>(m_series.size()) ? &m_series[static_cast<int>(index)] : nullptr;
    }

private:
    friend class SimulationExecution;
    friend SimulationCompileResult compileSimulationInternal(const Document &document, quint64 modelPlanRevision,
        const QHash<QString, DataSeries> *externalSeries, bool assertionsEnabled, bool includeDisabledAssertions);
    friend SimulationDataPreparationResult prepareSimulationDataSnapshot(const SimulationPlan &plan,
        const Document &document, const SimulationDataPreparationContext &context);
    explicit DataSnapshot(QVector<DataSeries> series)
        : m_series(std::move(series))
    {
    }

    QVector<DataSeries> m_series;
};

bool dataSeriesMatchesLayout(const DataSeries &series, const QVector<QString> &dimensions,
    const QVector<std::size_t> &shape);
bool isAvailableData(const Value &value);
Value sampleData(const DataSeries &series, DataInterpolationMode mode, double time);
Value dataAtTime(const DataSeries &series, double time);
Value dataBetweenTimes(const DataSeries &series, double time, DataInterpolationMode mode);
int dataTotalPoints(const DataSeries &series);
double dataFirstTime(const DataSeries &series);
double dataLastTime(const DataSeries &series);
double dataMin(const DataSeries &series, double start, double end);
double dataMax(const DataSeries &series, double start, double end);
double dataMean(const DataSeries &series, double start, double end);
double dataMedian(const DataSeries &series, double start, double end);
double dataStdv(const DataSeries &series, double start, double end);

} // namespace qds::core
