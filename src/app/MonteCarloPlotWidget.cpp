#include "MonteCarloPlotWidget.h"

#include <QAreaSeries>
#include <QBarCategoryAxis>
#include <QBarSeries>
#include <QBarSet>
#include <QBoxPlotSeries>
#include <QBoxSet>
#include <QGraphicsLayout>
#include <QLineSeries>
#include <QValueAxis>

#include <algorithm>

using namespace qds::core;
using namespace QtCharts;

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
    auto *set = new QBarSet(tr("Count"), this);
    auto *categories = new QBarCategoryAxis(this);
    QStringList ranges;
    const int labelStep = qMax(1, (binCount + 4) / 5);
    for (int index = 0; index < binCount; ++index) {
        *set << counts[index];
        const double left = minimum + width * index / binCount;
        const double right = minimum + width * (index + 1) / binCount;
        const QString fullRange = index == binCount - 1 ? QStringLiteral("[%1, %2]") : QStringLiteral("[%1, %2)");
        ranges.push_back(fullRange.arg(left, 0, 'g', 12).arg(right, 0, 'g', 12));
        if (width == 0.0)
            categories->append(QString::number(minimum, 'g', 6));
        else if (index % labelStep == 0 || index == binCount - 1) {
            const QString format = index == binCount - 1 ? QStringLiteral("[%1, %2]") : QStringLiteral("[%1, %2)");
            categories->append(format.arg(left, 0, 'g', 4).arg(right, 0, 'g', 4));
        } else {
            categories->append(QString(index + 1, QChar(' ')));
        }
    }
    categories->setLabelsAngle(-45);
    connect(set, &QBarSet::hovered, this, [this, ranges, counts](bool status, int index) {
        setToolTip(status && index >= 0 && index < ranges.size()
            ? tr("%1\nCount: %2").arg(ranges[index]).arg(counts[index]) : QString());
    });
    auto *series = new QBarSeries(this);
    series->setBarWidth(1.0);
    series->append(set);
    m_chart->addSeries(series);
    m_chart->addAxis(categories, Qt::AlignBottom);
    series->attachAxis(categories);
    auto *countAxis = new QValueAxis(this);
    countAxis->setTitleText(tr("Count"));
    countAxis->setMin(0.0);
    m_chart->addAxis(countAxis, Qt::AlignLeft);
    series->attachAxis(countAxis);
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
}
