#include "CanvasChartWidget.h"

#include "CausesStripWidget.h"
#include "DocumentController.h"
#include "RunFlowLayout.h"
#include "TimeSeriesChartWidget.h"

#include <QCheckBox>
#include <QContextMenuEvent>
#include <QLabel>
#include <QPixmap>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QVBoxLayout>

using qds::core::ModelElement;
using qds::core::RunId;
using qds::core::SimulationRun;

CanvasChartWidget::CanvasChartWidget(QWidget *parent)
    : QWidget(parent)
    , m_chartStack(new QStackedWidget(this))
    , m_chart(new TimeSeriesChartWidget)
    , m_causesStrip(new CausesStripWidget)
    , m_legendScroll(new QScrollArea(this))
    , m_legendContents(new QWidget)
    , m_legendLayout(new RunFlowLayout(m_legendContents))
    , m_legendStatus(new QLabel(m_legendContents))
{
    setObjectName(QStringLiteral("canvasChartWidget"));
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
    m_legendScroll->setBackgroundRole(QPalette::Base);
    m_legendScroll->viewport()->setAutoFillBackground(true);
    m_legendContents->setBackgroundRole(QPalette::Base);
    m_legendContents->setAutoFillBackground(true);
    m_chart->setVariableTitleVisible(false);
    m_chart->setEmptyAxesVisible(true);
    m_chartStack->setObjectName(QStringLiteral("canvasChartStack"));
    m_chartStack->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_chartStack->addWidget(m_chart);
    m_chartStack->addWidget(m_causesStrip);
    m_legendScroll->setObjectName(QStringLiteral("chartRunLegendScroll"));
    m_legendContents->setObjectName(QStringLiteral("chartRunLegendContents"));
    m_legendStatus->setObjectName(QStringLiteral("chartRunLegendStatus"));
    m_legendScroll->setWidgetResizable(true);
    m_legendScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_legendScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_legendScroll->setFrameShape(QFrame::NoFrame);
    m_legendScroll->setWidget(m_legendContents);
    m_legendScroll->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->setSpacing(2);
    layout->addWidget(m_chartStack, 1);
    layout->addWidget(m_legendScroll);
    updateLegendHeight();
    connect(m_causesStrip, &CausesStripWidget::chartAdded, this, &CanvasChartWidget::installContextMenuFilter);
    installContextMenuFilter(this);
}

void CanvasChartWidget::installContextMenuFilter(QWidget *widget)
{
    widget->installEventFilter(this);
    const QList<QWidget *> children = widget->findChildren<QWidget *>();
    for (QWidget *child : children)
        child->installEventFilter(this);
}

bool CanvasChartWidget::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ContextMenu) {
        const auto *context = static_cast<QContextMenuEvent *>(event);
        emit contextMenuRequested(context->globalPos());
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void CanvasChartWidget::setControllers(SimulationController *simulation, DocumentController *document)
{
    m_simulation = simulation;
    m_document = document;
}

void CanvasChartWidget::setDefinition(const qds::core::ChartDefinition::Data &data)
{
    m_definition = data;
    m_chart->setSeriesStyle(data.seriesStyle);
    m_causesStrip->setSeriesStyle(data.seriesStyle);
    m_chartStack->setCurrentWidget(data.type == qds::core::ChartDefinition::Type::CausesStrip
            ? static_cast<QWidget *>(m_causesStrip) : static_cast<QWidget *>(m_chart));
    refreshRuns();
}

void CanvasChartWidget::setRunSelection(const QSet<RunId> &visibleRunIds)
{
    m_visibleRunIds = visibleRunIds;
    refreshRuns();
}

void CanvasChartWidget::setLiveRun(const std::shared_ptr<const SimulationRun> &run, bool visible)
{
    if (m_liveRun == run && m_liveVisible == visible)
        return;
    m_liveRun = run;
    m_liveVisible = visible;
    refreshRuns(true);
}

void CanvasChartWidget::clearLegend()
{
    while (QLayoutItem *item = m_legendLayout->takeAt(0)) {
        if (item->widget() != m_legendStatus) {
            if (QWidget *widget = item->widget()) {
                widget->hide();
                widget->deleteLater();
            }
        }
        delete item;
    }
    m_items.clear();
    m_legendStatus->hide();
}

bool CanvasChartWidget::supportsRun(const SimulationRun &run) const
{
    return !m_definition.variableNameKey.isEmpty() && !run.series(m_definition.variableNameKey).isEmpty();
}

QString CanvasChartWidget::runToolTip(const SimulationRun &run) const
{
    QStringList lines;
    int fixedInputCount = 0;
    for (const qds::core::RunVariableInfo &variable : run.variables()) {
        if (!variable.inputKind())
            continue;
        const auto value = run.literalValue(variable.nameKey());
        if (!value)
            continue;
        ++fixedInputCount;
        if (lines.size() >= 30)
            continue;
        QString line = variable.displayName().toHtmlEscaped() + QStringLiteral(" = ")
            + QString::number(*value, 'g', 15);
        const auto *element = m_document
            ? dynamic_cast<const ModelElement *>(m_document->document().findByNameKey(variable.nameKey())) : nullptr;
        const std::optional<double> current = element
            && m_document->document().scalarLiteralTargetKind(element->id()) == variable.inputKind()
            ? m_document->document().scalarLiteralTargetValue(element->id()) : std::nullopt;
        if (current && *current != *value) {
            line = QStringLiteral("<span style=\"color:%1\">%2 (current: %3)</span>")
                .arg(palette().color(QPalette::Highlight).name(), line, QString::number(*current, 'g', 15));
        } else if (!element || !current) {
            line += tr(" (unavailable)");
        }
        lines.push_back(line);
    }
    if (lines.isEmpty() && fixedInputCount == 0)
        return tr("No fixed inputs");
    QString result = QStringLiteral("<b>%1</b><br>%2").arg(run.name().toHtmlEscaped(), lines.join(QStringLiteral("<br>")));
    if (fixedInputCount > lines.size())
        result += QStringLiteral("<br>") + tr("... and %1 more inputs").arg(fixedInputCount - lines.size());
    return result;
}

QCheckBox *CanvasChartWidget::createLegendItem(const SimulationRun &run, bool live)
{
    auto *item = new QCheckBox(m_legendContents);
    installContextMenuFilter(item);
    item->setObjectName(live ? QStringLiteral("chartLiveLegendItem") : QStringLiteral("chartRunLegendItem"));
    item->setProperty("runId", QVariant::fromValue<qulonglong>(run.id()));
    item->setText(item->fontMetrics().elidedText(run.name(), Qt::ElideRight, 140));
    item->setToolTip(runToolTip(run));
    item->setChecked(live ? m_liveVisible : m_visibleRunIds.contains(run.id()));
    const QColor color = m_simulation ? m_simulation->runPresentation(run.id()).color : QColor();
    if (color.isValid()) {
        QPixmap swatch(12, 12);
        swatch.fill(color);
        item->setIcon(QIcon(swatch));
    }
    item->setMinimumHeight(item->fontMetrics().height() + 8);
    item->setMaximumWidth(190);
    m_legendLayout->addWidget(item);
    m_items.insert(run.id(), item);
    connect(item, &QCheckBox::toggled, this, [this, id = run.id(), live](bool checked) {
        if (live) {
            emit liveVisibilityChanged(checked);
            return;
        }
        if (checked)
            m_visibleRunIds.insert(id);
        else
            m_visibleRunIds.remove(id);
        emit runVisibilityChanged(id, checked);
    });
    return item;
}

void CanvasChartWidget::refreshRuns(bool preserveView)
{
    if (!m_simulation)
        return;
    if (m_document) {
        const qds::core::SimulationSettings &settings = m_document->document().simulationSettings();
        m_chart->setDefaultTimeRange(settings.initialTime(), settings.finalTime());
    }
    clearLegend();
    const QVector<SimulationRun> loadedRuns = m_simulation->runs();
    QVector<SimulationRun> selectedRuns;
    int eligibleCount = 0;
    QCheckBox *liveItem = nullptr;
    if (m_liveRun && supportsRun(*m_liveRun)) {
        ++eligibleCount;
        liveItem = createLegendItem(*m_liveRun, true);
    }
    for (const SimulationRun &run : loadedRuns) {
        if (!supportsRun(run))
            continue;
        ++eligibleCount;
        QCheckBox *item = createLegendItem(run, false);
        if (item->isChecked())
            selectedRuns.push_back(run);
    }
    if (liveItem && liveItem->isChecked())
        selectedRuns.push_back(*m_liveRun);
    if (eligibleCount == 0) {
        m_legendStatus->setText(m_definition.variableNameKey.isEmpty() ? tr("Select a variable to plot")
                                                                      : tr("No loaded runs for this chart"));
        m_legendLayout->addWidget(m_legendStatus);
        m_legendStatus->show();
    }
    const QString emptyMessage = m_definition.variableNameKey.isEmpty() ? tr("Select a variable to plot")
        : eligibleCount == 0 ? tr("No loaded runs for this chart")
        : selectedRuns.isEmpty() ? tr("All runs are hidden") : tr("No drawable samples for the selected runs");
    if (m_definition.type == qds::core::ChartDefinition::Type::CausesStrip) {
        m_causesStrip->setEmptyMessage(emptyMessage);
        if (preserveView)
            m_causesStrip->updateRuns(selectedRuns, m_definition.variableNameKey);
        else
            m_causesStrip->setRuns(selectedRuns, m_definition.variableNameKey);
    } else {
        m_chart->setEmptyMessage(emptyMessage);
        if (preserveView)
            m_chart->updateRuns(selectedRuns, m_definition.variableNameKey);
        else
            m_chart->setRuns(selectedRuns, m_definition.variableNameKey);
    }
    applyRunPresentations();
    ++m_seriesRebuildCount;
    updateLegendHeight();
}

void CanvasChartWidget::applyRunPresentations()
{
    if (m_definition.type == qds::core::ChartDefinition::Type::CausesStrip)
        m_causesStrip->applyRunPresentation(m_simulation);
    else
        m_chart->applyRunPresentation(m_simulation);
}

void CanvasChartWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateLegendHeight();
}

void CanvasChartWidget::updateLegendHeight()
{
    const int rowHeight = fontMetrics().height() + 12;
    const int availableWidth = qMax(80, m_legendScroll->viewport()->width());
    const int contentHeight = m_legendLayout->heightForWidth(availableWidth);
    const int height = qBound(rowHeight, contentHeight, rowHeight * 3);
    m_legendScroll->setFixedHeight(height);
}
