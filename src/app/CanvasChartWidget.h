#pragma once

#include "SimulationController.h"
#include <core/Document.h>

#include <QColor>
#include <QHash>
#include <QPointer>
#include <QSet>
#include <QWidget>

class QCheckBox;
class QLabel;
class QScrollArea;
class QStackedWidget;
class DocumentController;
class CausesStripWidget;
class RunFlowLayout;
class TimeSeriesChartWidget;

class CanvasChartWidget : public QWidget
{
    Q_OBJECT

public:
    explicit CanvasChartWidget(QWidget *parent = nullptr);

    void setControllers(SimulationController *simulation, DocumentController *document);
    void setDefinition(const qds::core::ChartDefinition::Data &data);
    void setRunSelection(const QSet<qds::core::RunId> &visibleRunIds, const QHash<qds::core::RunId, QColor> &colors);
    void setLiveRun(const std::shared_ptr<const qds::core::SimulationRun> &run, bool visible);
    TimeSeriesChartWidget *chart() const { return m_chart; }
    CausesStripWidget *causesStrip() const { return m_causesStrip; }
    qds::core::ChartDefinition::Type chartType() const { return m_definition.type; }
    int legendItemCount() const { return m_items.size(); }
    int seriesRebuildCount() const { return m_seriesRebuildCount; }

signals:
    void runVisibilityChanged(qds::core::RunId id, bool visible);
    void liveVisibilityChanged(bool visible);
    void contextMenuRequested(const QPoint &globalPosition);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void refreshRuns(bool preserveView = false);
    void clearLegend();
    void updateLegendHeight();
    QString runToolTip(const qds::core::SimulationRun &run) const;
    QCheckBox *createLegendItem(const qds::core::SimulationRun &run, bool live);
    bool supportsRun(const qds::core::SimulationRun &run) const;
    void applyRunColors();
    void installContextMenuFilter(QWidget *widget);

    QPointer<SimulationController> m_simulation;
    QPointer<DocumentController> m_document;
    qds::core::ChartDefinition::Data m_definition;
    QSet<qds::core::RunId> m_visibleRunIds;
    QHash<qds::core::RunId, QColor> m_colors;
    QStackedWidget *m_chartStack;
    TimeSeriesChartWidget *m_chart;
    CausesStripWidget *m_causesStrip;
    QScrollArea *m_legendScroll;
    QWidget *m_legendContents;
    RunFlowLayout *m_legendLayout;
    QLabel *m_legendStatus;
    QHash<qds::core::RunId, QCheckBox *> m_items;
    std::shared_ptr<const qds::core::SimulationRun> m_liveRun;
    bool m_liveVisible = true;
    int m_seriesRebuildCount = 0;
};
