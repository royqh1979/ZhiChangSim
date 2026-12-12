#include "TimeSeriesChartWidget.h"

#include <core/MissingValue.h>
#include <QApplication>
#include <QChart>
#include <QCursor>
#include <QGraphicsLayout>
#include <QLegend>
#include <QLineSeries>
#include <QMouseEvent>
#include <QScatterSeries>
#include <QToolTip>
#include <QValueAxis>
#include <QXYSeries>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

using qds::core::RunVariableInfo;

using namespace QtCharts;

TimeSeriesChartWidget::TimeSeriesChartWidget(QWidget *parent)
    : QChartView(parent)
    , m_chart(new QChart)
{
    setChart(m_chart);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
    const QBrush background(palette().color(QPalette::Base));
    setBackgroundBrush(background);
    m_chart->setBackgroundBrush(background);
    m_chart->setBackgroundVisible(true);
    m_chart->setPlotAreaBackgroundBrush(background);
    m_chart->setPlotAreaBackgroundVisible(true);
    setRenderHint(QPainter::Antialiasing);
    setRubberBand(QChartView::NoRubberBand);
    m_chart->setMargins(QMargins(2, 2, 2, 2));
    m_chart->layout()->setContentsMargins(0, 0, 0, 0);
    m_chart->legend()->setVisible(false);
    setRuns({}, QString());
}

void TimeSeriesChartWidget::setDefaultTimeRange(double minimum, double maximum)
{
    if (std::isfinite(minimum) && std::isfinite(maximum) && minimum < maximum)
        m_defaultTimeRange = qMakePair(minimum, maximum);
    else
        m_defaultTimeRange.reset();
}

void TimeSeriesChartWidget::refreshAppearance()
{
    const QFont font = QApplication::font();
    const QBrush background(palette().color(QPalette::Base));
    setBackgroundBrush(background);
    m_chart->setBackgroundBrush(background);
    m_chart->setPlotAreaBackgroundBrush(background);
    m_chart->setTitleFont(font);
    m_chart->legend()->setFont(font);
    const auto axes = m_chart->axes();
    for (QAbstractAxis *axis : axes) {
        axis->setLabelsFont(font);
        axis->setTitleFont(font);
    }
}

void TimeSeriesChartWidget::setRuns(const QVector<SimulationRun> &runs, const QString &nameKey)
{
    rebuildRuns(runs, nameKey.isEmpty() ? QVector<QString>() : QVector<QString> {nameKey}, false);
}

void TimeSeriesChartWidget::setRuns(const QVector<SimulationRun> &runs, const QVector<QString> &nameKeys)
{
    rebuildRuns(runs, nameKeys, false);
}

void TimeSeriesChartWidget::updateRuns(const QVector<SimulationRun> &runs, const QString &nameKey)
{
    rebuildRuns(runs, nameKey.isEmpty() ? QVector<QString>() : QVector<QString> {nameKey}, true);
}

void TimeSeriesChartWidget::updateRuns(const QVector<SimulationRun> &runs, const QVector<QString> &nameKeys)
{
    rebuildRuns(runs, nameKeys, true);
}

void TimeSeriesChartWidget::applyRunPresentation(const SimulationController *controller)
{
    if (!controller)
        return;
    for (QtCharts::QAbstractSeries *abstract : m_chart->series()) {
        const RunPresentation presentation = controller->runPresentation(abstract->property("runId").toULongLong());
        if (auto *line = qobject_cast<QtCharts::QLineSeries *>(abstract)) {
            QPen pen = line->pen();
            if (presentation.color.isValid())
                pen.setColor(presentation.color);
            pen.setWidth(2);
            pen.setStyle(presentation.lineStyle);
            line->setPen(pen);
        } else if (auto *scatter = qobject_cast<QtCharts::QScatterSeries *>(abstract)) {
            if (presentation.color.isValid())
                scatter->setColor(presentation.color);
        }
    }
}

void TimeSeriesChartWidget::rebuildRuns(const QVector<SimulationRun> &runs,
    const QVector<QString> &nameKeys, bool preserveView)
{
    const bool restoreView = preserveView && m_viewAdjusted;
    QPair<double, double> previousTimeRange;
    QPair<double, double> previousValueRange;
    if (restoreView) {
        const auto *oldTimeAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Horizontal).value(0));
        const auto *oldValueAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Vertical).value(0));
        if (oldTimeAxis)
            previousTimeRange = qMakePair(oldTimeAxis->min(), oldTimeAxis->max());
        if (oldValueAxis)
            previousValueRange = qMakePair(oldValueAxis->min(), oldValueAxis->max());
    }
    m_viewAdjusted = false;
    QToolTip::hideText();
    m_chart->removeAllSeries();
    const auto axes = m_chart->axes();
    for (QAbstractAxis *axis : axes) {
        m_chart->removeAxis(axis);
        delete axis;
    }
    m_chart->legend()->setVisible(false);
    m_hasRange = false;
    m_chart->setTitle(nameKeys.isEmpty() ? tr("No variable selected") : nameKeys.front());

    double minimumTime = 0.0;
    double maximumTime = 0.0;
    double minimumValue = 0.0;
    double maximumValue = 0.0;
    bool hasSamples = false;
    bool hasTimeBounds = false;
    for (const SimulationRun &run : runs) {
        const qds::core::SimulationSettings &settings = run.settings();
        if (!std::isfinite(settings.initialTime()) || !std::isfinite(settings.finalTime())
            || settings.initialTime() >= settings.finalTime())
            continue;
        if (!hasTimeBounds) {
            minimumTime = settings.initialTime();
            maximumTime = settings.finalTime();
            hasTimeBounds = true;
        } else {
            minimumTime = std::min(minimumTime, settings.initialTime());
            maximumTime = std::max(maximumTime, settings.finalTime());
        }
    }
    QString displayName;
    for (const SimulationRun &run : runs) {
        for (const QString &nameKey : nameKeys) {
            const auto variable = std::find_if(run.variables().begin(), run.variables().end(), [&nameKey](const RunVariableInfo &candidate) {
                return candidate.nameKey() == nameKey;
            });
            if (variable == run.variables().end())
                continue;
            const QVector<double> values = run.series(nameKey);
            if (values.isEmpty())
                continue;
            displayName = variable->displayName();
            const QVector<double> &times = run.times();
            const int count = std::min(times.size(), values.size());
            QList<QPointF> points;
            points.reserve(count);
            for (int index = 0; index < count; ++index) {
                const double time = times[index];
                const double value = values[index];
                if (qds::core::isMissingValue(value))
                    continue;
                points.append(QPointF(time, value));
                if (!hasSamples) {
                    if (!hasTimeBounds) {
                        minimumTime = maximumTime = time;
                    }
                    minimumValue = maximumValue = value;
                    hasSamples = true;
                } else {
                    if (!hasTimeBounds) {
                        minimumTime = std::min(minimumTime, time);
                        maximumTime = std::max(maximumTime, time);
                    }
                    minimumValue = std::min(minimumValue, value);
                    maximumValue = std::max(maximumValue, value);
                }
            }
            if (points.isEmpty())
                continue;
            QXYSeries *series = nullptr;
            if (m_seriesStyle == qds::core::ChartDefinition::SeriesStyle::Points) {
                auto *scatter = new QScatterSeries(m_chart);
                scatter->setMarkerShape(QScatterSeries::MarkerShapeCircle);
                scatter->setMarkerSize(8.0);
                series = scatter;
            } else {
                auto *line = new QLineSeries(m_chart);
                line->setPointsVisible(m_seriesStyle == qds::core::ChartDefinition::SeriesStyle::LinePoints);
                series = line;
            }
            series->setName(nameKeys.size() == 1 ? run.name() : run.name() + QStringLiteral(" — ") + variable->displayName());
            series->setProperty("runId", QVariant::fromValue<qulonglong>(run.id()));
            series->setProperty("variableNameKey", nameKey);
            series->append(points);
            connect(series, &QXYSeries::hovered, this,
                [this, runName = run.name(), variableName = variable->displayName()](const QPointF &point, bool state) {
                    if (!state) {
                        QToolTip::hideText();
                        return;
                    }
                    QToolTip::showText(QCursor::pos(),
                        tr("%1 — %2\nTime: %3\nValue: %4")
                            .arg(runName, variableName, QString::number(point.x(), 'g', 15),
                                QString::number(point.y(), 'g', 15)),
                        this);
                });
            m_chart->addSeries(series);
        }
    }

    if (!hasSamples) {
        m_chart->setTitle(m_emptyMessage.isEmpty() ? tr("No loaded data for this variable") : m_emptyMessage);
        if (!hasTimeBounds && m_defaultTimeRange) {
            minimumTime = m_defaultTimeRange->first;
            maximumTime = m_defaultTimeRange->second;
            hasTimeBounds = true;
        }
        if (!hasTimeBounds) {
            minimumTime = 0.0;
            maximumTime = 1.0;
        }
        if (m_emptyAxesVisible) {
            auto *timeAxis = new QValueAxis(m_chart);
            auto *valueAxis = new QValueAxis(m_chart);
            m_chart->addAxis(timeAxis, Qt::AlignBottom);
            m_chart->addAxis(valueAxis, Qt::AlignLeft);
            timeAxis->setRange(minimumTime, maximumTime);
            valueAxis->setRange(0.0, 1.0);
            if (restoreView && previousTimeRange.second > previousTimeRange.first
                && previousValueRange.second > previousValueRange.first) {
                timeAxis->setRange(previousTimeRange.first, previousTimeRange.second);
                valueAxis->setRange(previousValueRange.first, previousValueRange.second);
                m_viewAdjusted = true;
            }
        }
        return;
    }
    m_chart->setTitle(m_variableTitleVisible ? displayName : QString());
    m_chart->createDefaultAxes();
    auto *timeAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Horizontal).value(0));
    auto *valueAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Vertical).value(0));
    if (!timeAxis || !valueAxis)
        return;
    if (minimumTime == maximumTime) {
        minimumTime -= 0.5;
        maximumTime += 0.5;
    }
    if (minimumValue == maximumValue) {
        const double margin = std::max(1.0, std::abs(minimumValue) * 0.05);
        minimumValue -= margin;
        maximumValue += margin;
    }
    m_minimumTime = minimumTime;
    m_maximumTime = maximumTime;
    m_minimumValue = minimumValue;
    m_maximumValue = maximumValue;
    m_hasRange = true;
    resetZoom();
    if (restoreView && previousTimeRange.second > previousTimeRange.first
        && previousValueRange.second > previousValueRange.first) {
        timeAxis->setRange(previousTimeRange.first, previousTimeRange.second);
        valueAxis->setRange(previousValueRange.first, previousValueRange.second);
        m_viewAdjusted = true;
    }
}

void TimeSeriesChartWidget::resetZoom()
{
    m_viewAdjusted = false;
    applyFullRange();
}

void TimeSeriesChartWidget::applyFullRange()
{
    m_chart->zoomReset();
    if (!m_hasRange)
        return;
    auto *timeAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Horizontal).value(0));
    auto *valueAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Vertical).value(0));
    if (timeAxis && valueAxis) {
        timeAxis->setRange(m_minimumTime, m_maximumTime);
        valueAxis->setRange(m_minimumValue, m_maximumValue);
    }
    emitCurrentTimeRange();
}

QPair<double, double> TimeSeriesChartWidget::timeRange() const
{
    const auto *timeAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Horizontal).value(0));
    return timeAxis ? QPair<double, double>(timeAxis->min(), timeAxis->max()) : QPair<double, double>();
}

void TimeSeriesChartWidget::setTimeRange(double minimum, double maximum)
{
    if (m_timeRangeGuard || !std::isfinite(minimum) || !std::isfinite(maximum) || minimum >= maximum)
        return;
    auto *timeAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Horizontal).value(0));
    if (!timeAxis)
        return;
    m_viewAdjusted = true;
    m_timeRangeGuard = true;
    timeAxis->setRange(minimum, maximum);
    m_timeRangeGuard = false;
}

void TimeSeriesChartWidget::emitCurrentTimeRange()
{
    if (m_timeRangeGuard)
        return;
    const auto range = timeRange();
    if (range.second > range.first)
        emit timeRangeChanged(range.first, range.second);
}

void TimeSeriesChartWidget::wheelEvent(QWheelEvent *event)
{
    m_chart->zoom(std::pow(1.15, event->angleDelta().y() / 120.0));
    m_viewAdjusted = true;
    emitCurrentTimeRange();
    event->accept();
}

void TimeSeriesChartWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_panning = true;
        m_lastPanPosition = event->pos();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QChartView::mousePressEvent(event);
}

void TimeSeriesChartWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_panning) {
        const QPoint delta = event->pos() - m_lastPanPosition;
        m_chart->scroll(-delta.x(), delta.y());
        m_viewAdjusted = true;
        m_lastPanPosition = event->pos();
        emitCurrentTimeRange();
        event->accept();
        return;
    }
    QChartView::mouseMoveEvent(event);
}

void TimeSeriesChartWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_panning && event->button() == Qt::LeftButton) {
        m_panning = false;
        unsetCursor();
        event->accept();
        return;
    }
    QChartView::mouseReleaseEvent(event);
}

void TimeSeriesChartWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        resetZoom();
        event->accept();
        return;
    }
    QChartView::mouseDoubleClickEvent(event);
}
