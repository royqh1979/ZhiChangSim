#pragma once

#include <core/experiment/Distribution.h>

#include <QChartView>

class MonteCarloPlotWidget : public QtCharts::QChartView
{
    Q_OBJECT

public:
    enum class Kind {
        Histogram,
        BoxPlot,
        TimeBands
    };

    explicit MonteCarloPlotWidget(Kind kind, QWidget *parent = nullptr);
    void setDistribution(const qds::core::TargetDistribution &distribution);
    void setTimeUnit(const QString &timeUnit);
    Kind kind() const { return m_kind; }

private:
    void rebuild();
    void rebuildHistogram();
    void rebuildBoxPlot();
    void rebuildTimeBands();

    Kind m_kind;
    QtCharts::QChart *m_chart;
    qds::core::TargetDistribution m_distribution;
    QString m_timeUnit;
};
