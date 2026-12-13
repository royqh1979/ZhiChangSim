#include "MonteCarloPlotWidget.h"

#include <core/UnitCatalog.h>

#include <QAreaSeries>
#include <QBoxPlotSeries>
#include <QBoxSet>
#include <QGraphicsLayout>
#include <QLineSeries>
#include <QValueAxis>

#include <algorithm>
#include <limits>

using namespace qds::core;
using namespace QtCharts;

namespace {

QString unitDisplayName(const QString &unit)
{
    return unit.isEmpty() ? QString() : UnitCatalog::displayName(UnitCatalog::definition(unit).firstKey());
}

int axisDecimals(double minimum, double maximum, int tickCount)
{
    const double interval = std::abs(maximum - minimum) / qMax(1, tickCount - 1);
    if (!std::isfinite(interval) || interval <= 0.0)
        return 2;
    return qBound(0, 2 - static_cast<int>(std::floor(std::log10(interval))), 12);
}

}

MonteCarloPlotWidget::MonteCarloPlotWidget(Kind kind, QWidget *parent)
    : QChartView(parent)
    , m_kind(kind)
    , m_chart(new QChart)
{
    setChart(m_chart);
    setRenderHint(QPainter::Antialiasing);
    m_chart->setAnimationOptions(QChart::NoAnimation);
    m_chart->legend()->setVisible(false);
    m_chart->setMargins(QMargins(4, 4, 4, 4));
    m_chart->layout()->setContentsMargins(0, 0, 0, 0);
    rebuild();
}

void MonteCarloPlotWidget::setDistribution(const TargetDistribution &distribution)
{
    m_distribution = distribution;
    rebuild();
}

void MonteCarloPlotWidget::setTimeUnit(const QString &timeUnit)
{
    if (m_timeUnit == timeUnit)
        return;
    m_timeUnit = timeUnit;
    rebuild();
}

void MonteCarloPlotWidget::rebuild()
{
    m_chart->removeAllSeries();
    const auto axes = m_chart->axes();
    for (QAbstractAxis *axis : axes) {
        m_chart->removeAxis(axis);
        delete axis;
    }
    m_chart->setTitle(m_distribution.finalValues.isEmpty() ? tr("No distribution data") : QString());
    switch (m_kind) {
    case Kind::Histogram:
        rebuildHistogram();
        break;
    case Kind::BoxPlot:
        rebuildBoxPlot();
        break;
    case Kind::TimeBands:
        rebuildTimeBands();
        break;
    }
}

void MonteCarloPlotWidget::rebuildHistogram()
{
    const QVector<double> &values = m_distribution.finalValues;
    if (values.isEmpty())
        return;
    const double minimum = m_distribution.finalStatistics.minimum;
    const double maximum = m_distribution.finalStatistics.maximum;
    const int binCount = minimum == maximum ? 1 : qMin(20, values.size());
    QVector<int> counts(binCount, 0);
    const double width = maximum - minimum;
    for (const double value : values) {
        const int bin = width == 0.0 ? 0 : qMin(binCount - 1, static_cast<int>((value - minimum) / width * binCount));
        ++counts[bin];
    }
    auto *upper = new QLineSeries(this);
    auto *lower = new QLineSeries(this);
    for (int index = 0; index < binCount; ++index) {
        const double left = minimum + width * index / binCount;
        const double right = minimum + width * (index + 1) / binCount;
        const double displayRight = right > left ? right : std::nextafter(left, std::numeric_limits<double>::infinity());
        upper->append(left, counts[index]);
        upper->append(displayRight, counts[index]);
        lower->append(left, 0.0);
        lower->append(displayRight, 0.0);
    }
    auto *area = new QAreaSeries(upper, lower);
    area->setColor(QColor(35, 160, 220, 220));
    area->setBorderColor(QColor(35, 160, 220));
    connect(area, &QAreaSeries::hovered, this, [this, minimum, width, binCount, counts](const QPointF &point, bool state) {
        if (!state) {
            setToolTip(QString());
            return;
        }
        const int index = width == 0.0 ? 0
            : qBound(0, static_cast<int>((point.x() - minimum) / width * binCount), binCount - 1);
        const double left = minimum + width * index / binCount;
        const double right = minimum + width * (index + 1) / binCount;
        const QString range = (index == binCount - 1 ? QStringLiteral("[%1, %2]") : QStringLiteral("[%1, %2)"))
            .arg(left, 0, 'g', 12).arg(right, 0, 'g', 12);
        setToolTip(tr("%1\nCount: %2").arg(range).arg(counts[index]));
    });
    m_chart->addSeries(area);
    m_chart->createDefaultAxes();
    auto *valueAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Horizontal).value(0));
    if (valueAxis) {
        const int tickCount = qMin(11, binCount + 1);
        valueAxis->setTickCount(tickCount);
        if (minimum == maximum)
            valueAxis->setRange(minimum - 0.5, maximum + 0.5);
        else
            valueAxis->setRange(minimum, maximum);
        valueAxis->setLabelFormat(QStringLiteral("%.%1f")
            .arg(axisDecimals(valueAxis->min(), valueAxis->max(), tickCount)));
    }
    auto *countAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Vertical).value(0));
    if (countAxis) {
        countAxis->setTitleText(tr("Count"));
        countAxis->setMin(0.0);
    }
}

void MonteCarloPlotWidget::rebuildBoxPlot()
{
    if (m_distribution.finalValues.isEmpty())
        return;
    const DistributionStatistics &stats = m_distribution.finalStatistics;
    auto *set = new QBoxSet(stats.p05, stats.p25, stats.p50, stats.p75, stats.p95);
    auto *series = new QBoxPlotSeries(this);
    series->append(set);
    m_chart->addSeries(series);
    m_chart->createDefaultAxes();
    auto *valueAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Vertical).value(0));
    if (valueAxis) {
        const double margin = stats.p05 == stats.p95 ? std::max(1.0, std::abs(stats.p50) * 0.01)
            : (stats.p95 - stats.p05) * 0.05;
        valueAxis->setRange(stats.p05 - margin, stats.p95 + margin);
        valueAxis->setTitleText(m_distribution.unit);
    }
}

void MonteCarloPlotWidget::rebuildTimeBands()
{
    if (m_distribution.timePoints.isEmpty())
        return;
    auto *upper = new QLineSeries(this);
    auto *lower = new QLineSeries(this);
    auto *innerUpper = new QLineSeries(this);
    auto *innerLower = new QLineSeries(this);
    auto *median = new QLineSeries(this);
    auto *mean = new QLineSeries(this);
    for (const DistributionTimePoint &point : m_distribution.timePoints) {
        upper->append(point.time, point.p95);
        lower->append(point.time, point.p05);
        innerUpper->append(point.time, point.p75);
        innerLower->append(point.time, point.p25);
        median->append(point.time, point.p50);
        mean->append(point.time, point.mean);
    }
    auto *outer = new QAreaSeries(upper, lower);
    outer->setColor(QColor(35, 120, 210, 35));
    auto *inner = new QAreaSeries(innerUpper, innerLower);
    inner->setColor(QColor(35, 120, 210, 65));
    median->setColor(QColor(35, 120, 210));
    mean->setColor(QColor(220, 80, 60));
    QPen dashed = mean->pen();
    dashed.setStyle(Qt::DashLine);
    mean->setPen(dashed);
    m_chart->addSeries(outer);
    m_chart->addSeries(inner);
    m_chart->addSeries(median);
    m_chart->addSeries(mean);
    m_chart->createDefaultAxes();
    if (auto *timeAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Horizontal).value(0))) {
        const QString unit = unitDisplayName(m_timeUnit);
        timeAxis->setTitleText(unit.isEmpty() ? tr("Time") : tr("Time: %1").arg(unit));
    }
    if (auto *valueAxis = qobject_cast<QValueAxis *>(m_chart->axes(Qt::Vertical).value(0)))
        valueAxis->setTitleText(unitDisplayName(m_distribution.unit));
}
