#pragma once

#include "SimulationController.h"

#include <QWidget>

class QScrollArea;
class QVBoxLayout;
class TimeSeriesChartWidget;

class CausesStripWidget : public QWidget
{
    Q_OBJECT

public:
    explicit CausesStripWidget(QWidget *parent = nullptr);

    void setRuns(const QVector<SimulationRun> &runs, const QString &rootNameKey);
    void updateRuns(const QVector<SimulationRun> &runs, const QString &rootNameKey);
    void setSeriesStyle(qds::core::ChartDefinition::SeriesStyle style);
    void setEmptyMessage(const QString &message);
    void applyRunPresentation(const SimulationController *controller);
    const QVector<TimeSeriesChartWidget *> &charts() const { return m_charts; }
    void synchronizeTimeRange(TimeSeriesChartWidget *source, double minimum, double maximum);

signals:
    void chartAdded(TimeSeriesChartWidget *chart);

private:
    void rebuildRuns(const QVector<SimulationRun> &runs, const QString &rootNameKey, bool preserveView);

    QScrollArea *m_scrollArea;
    QWidget *m_container;
    QVBoxLayout *m_layout;
    QVector<TimeSeriesChartWidget *> m_charts;
    QVector<QString> m_nameKeys;
    QString m_emptyMessage;
    qds::core::ChartDefinition::SeriesStyle m_seriesStyle = qds::core::ChartDefinition::SeriesStyle::Line;
    bool m_updatingRange = false;
};
