#pragma once

#include "SimulationController.h"

#include <QChartView>
#include <QPair>

#include <optional>

class TimeSeriesChartWidget : public QtCharts::QChartView
{
    Q_OBJECT

public:
    explicit TimeSeriesChartWidget(QWidget *parent = nullptr);

    void setRuns(const QVector<SimulationRun> &runs, const QString &nameKey);
    void setRuns(const QVector<SimulationRun> &runs, const QVector<QString> &nameKeys);
    void updateRuns(const QVector<SimulationRun> &runs, const QString &nameKey);
    void updateRuns(const QVector<SimulationRun> &runs, const QVector<QString> &nameKeys);
    void setSeriesStyle(qds::core::ChartDefinition::SeriesStyle style) { m_seriesStyle = style; }
    qds::core::ChartDefinition::SeriesStyle seriesStyle() const { return m_seriesStyle; }
    void setVariableTitleVisible(bool visible) { m_variableTitleVisible = visible; }
    void setEmptyAxesVisible(bool visible) { m_emptyAxesVisible = visible; }
    void setDefaultTimeRange(double minimum, double maximum);
    void setEmptyMessage(const QString &message) { m_emptyMessage = message; }
    void applyRunPresentation(const SimulationController *controller);
    void refreshAppearance();
    void resetZoom();
    QPair<double, double> timeRange() const;
    void setTimeRange(double minimum, double maximum);

signals:
    void timeRangeChanged(double minimum, double maximum);

protected:
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    void rebuildRuns(const QVector<SimulationRun> &runs, const QVector<QString> &nameKeys, bool preserveView);
    void applyFullRange();
    void emitCurrentTimeRange();

    QtCharts::QChart *m_chart;
    double m_minimumTime = 0.0;
    double m_maximumTime = 0.0;
    double m_minimumValue = 0.0;
    double m_maximumValue = 0.0;
    bool m_hasRange = false;
    bool m_panning = false;
    bool m_timeRangeGuard = false;
    QString m_emptyMessage;
    qds::core::ChartDefinition::SeriesStyle m_seriesStyle = qds::core::ChartDefinition::SeriesStyle::Line;
    bool m_variableTitleVisible = true;
    bool m_emptyAxesVisible = false;
    bool m_viewAdjusted = false;
    std::optional<QPair<double, double>> m_defaultTimeRange;
    QPoint m_lastPanPosition;
};
