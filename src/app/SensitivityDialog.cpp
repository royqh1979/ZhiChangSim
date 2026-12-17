#include "SensitivityDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using namespace qds::core;

namespace {

QString number(double value)
{
    return QString::number(value, 'g', 12);
}

QStringList metricNames()
{
    return {QObject::tr("Mean absolute differences between base run and +/-10%"),
        QObject::tr("Sum of squares error between base run and +/-10%"),
        QObject::tr("Difference in variance between base run and +/-10%"),
        QObject::tr("Average Value (Payoff percentage integrated)"),
        QObject::tr("Final value (Payoff percentage at FINAL TIME)")};
}

QString targetIssueText(const SensitivityTargetResult &target)
{
    QStringList messages;
    for (const ModelIssue &issue : target.issues)
        messages.push_back(issue.message);
    return messages.join(QStringLiteral("\n"));
}

bool supportedTarget(const ModelElement &element)
{
    return (element.kind() == ElementKind::Stock || element.kind() == ElementKind::Variable
        || element.kind() == ElementKind::Flow) && element.dimensions().isEmpty();
}

QString unsupportedReason(const ModelElement &element)
{
    if (!element.dimensions().isEmpty())
        return QObject::tr("Array targets are not supported");
    return QObject::tr("This element has no supported scalar simulation series");
}

QVector<SensitivityBar> sortedBars(const SensitivityTargetResult &target, SensitivityMetric metric)
{
    QVector<SensitivityBar> bars = target.bars;
    std::sort(bars.begin(), bars.end(), [metric](const SensitivityBar &left, const SensitivityBar &right) {
        const double leftScore = left.scoreFor(metric);
        const double rightScore = right.scoreFor(metric);
        if (leftScore != rightScore)
            return leftScore > rightScore;
        const int folded = QString::compare(left.displayName, right.displayName, Qt::CaseInsensitive);
        if (folded != 0)
            return folded < 0;
        const int exact = QString::compare(left.displayName, right.displayName, Qt::CaseSensitive);
        return exact != 0 ? exact < 0 : left.nameKey < right.nameKey;
    });
    return bars;
}

QVector<SensitivityChoiceBar> sortedChoiceBars(const SensitivityTargetResult &target, SensitivityMetric metric)
{
    QVector<SensitivityChoiceBar> bars = target.choiceBars;
    std::sort(bars.begin(), bars.end(), [metric](const SensitivityChoiceBar &left, const SensitivityChoiceBar &right) {
        const double leftScore = left.scoreFor(metric);
        const double rightScore = right.scoreFor(metric);
        if (leftScore != rightScore)
            return leftScore > rightScore;
        const int folded = QString::compare(left.displayName, right.displayName, Qt::CaseInsensitive);
        if (folded != 0)
            return folded < 0;
        const int exact = QString::compare(left.displayName, right.displayName, Qt::CaseSensitive);
        return exact != 0 ? exact < 0 : left.nameKey < right.nameKey;
    });
    return bars;
}

struct DisplayRow {
    const SensitivityBar *numeric = nullptr;
    const SensitivityChoiceBar *choices = nullptr;
    QString displayName;
    QString nameKey;
    double score = 0.0;
};

QVector<DisplayRow> sortedRows(const SensitivityTargetResult &target, SensitivityMetric metric)
{
    QVector<DisplayRow> rows;
    for (const SensitivityBar &bar : target.bars)
        rows.push_back({&bar, nullptr, bar.displayName, bar.nameKey, bar.scoreFor(metric)});
    for (const SensitivityChoiceBar &bar : target.choiceBars)
        rows.push_back({nullptr, &bar, bar.displayName, bar.nameKey, bar.scoreFor(metric)});
    std::sort(rows.begin(), rows.end(), [](const DisplayRow &left, const DisplayRow &right) {
        if (left.score != right.score)
            return left.score > right.score;
        const int folded = QString::compare(left.displayName, right.displayName, Qt::CaseInsensitive);
        if (folded != 0)
            return folded < 0;
        const int exact = QString::compare(left.displayName, right.displayName, Qt::CaseSensitive);
        return exact != 0 ? exact < 0 : left.nameKey < right.nameKey;
    });
    return rows;
}

QString displayedMetric(double value, SensitivityMetric metric)
{
    QString text = QString::number(value, 'g', 6);
    if (metric == SensitivityMetric::AverageValue || metric == SensitivityMetric::FinalValue)
        text += QStringLiteral(" %");
    return text;
}

class TornadoBarDelegate : public QStyledItemDelegate
{
public:
    explicit TornadoBarDelegate(QObject *parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    void setExtent(double extent) { m_extent = extent; }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);
        if (index.data(Qt::UserRole + 4).toBool()) {
            paintChoices(painter, option, index);
            return;
        }
        const double lower = index.data(Qt::UserRole).toDouble();
        const double upper = index.data(Qt::UserRole + 1).toDouble();
        const bool absolute = index.data(Qt::UserRole + 2).toBool();
        const auto metric = static_cast<SensitivityMetric>(index.data(Qt::UserRole + 3).toInt());
        const QRectF cell = option.rect.adjusted(4.0, 3.0, -4.0, -3.0);
        const double lowerValue = absolute ? std::abs(lower) : lower;
        const double upperValue = absolute ? std::abs(upper) : upper;
        const bool oppositeSigns = (lowerValue < 0.0 && upperValue > 0.0)
            || (lowerValue > 0.0 && upperValue < 0.0);
        const bool negativeOnly = !oppositeSigns && (lowerValue < 0.0 || upperValue < 0.0);
        const double zero = oppositeSigns ? cell.center().x() : negativeOnly ? cell.right() : cell.left();
        const double availableWidth = oppositeSigns ? cell.width() / 2.0 : cell.width();
        painter->save();
        painter->setClipRect(cell);
        painter->setPen(QColor(203, 213, 225));
        painter->drawLine(QPointF(zero, cell.top()), QPointF(zero, cell.bottom()));
        drawBar(painter, option.font, cell, lowerValue, true, zero, availableWidth, displayedMetric(lower, metric));
        drawBar(painter, option.font, cell, upperValue, false, zero, availableWidth, displayedMetric(upper, metric));
        painter->restore();
    }

private:
    void paintChoices(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
    {
        const QVariantList values = index.data(Qt::UserRole).toList();
        const QStringList names = index.data(Qt::UserRole + 1).toStringList();
        const auto metric = static_cast<SensitivityMetric>(index.data(Qt::UserRole + 3).toInt());
        const QRectF cell = option.rect.adjusted(4.0, 3.0, -4.0, -3.0);
        painter->save();
        painter->setClipRect(cell);
        if (values.isEmpty()) {
            painter->setPen(QColor(100, 116, 139));
            painter->drawText(cell, Qt::AlignCenter, QObject::tr("No alternative scenarios"));
            painter->restore();
            return;
        }
        bool positive = false;
        bool negative = false;
        for (const QVariant &value : values) {
            positive = positive || value.toDouble() > 0.0;
            negative = negative || value.toDouble() < 0.0;
        }
        const bool oppositeSigns = positive && negative;
        const double zero = oppositeSigns ? cell.center().x() : negative && !positive ? cell.right() : cell.left();
        const double availableWidth = oppositeSigns ? cell.width() / 2.0 : cell.width();
        const double laneHeight = cell.height() / values.size();
        const QColor colors[] {QColor(13, 148, 136), QColor(124, 58, 237), QColor(234, 88, 12),
            QColor(37, 99, 235), QColor(190, 24, 93), QColor(65, 105, 225)};
        painter->setPen(QColor(203, 213, 225));
        painter->drawLine(QPointF(zero, cell.top()), QPointF(zero, cell.bottom()));
        const QFontMetrics metrics(option.font);
        for (int row = 0; row < values.size(); ++row) {
            const double value = values[row].toDouble();
            const double width = m_extent > 0.0 ? std::abs(value) / m_extent * availableWidth : 0.0;
            const QRectF lane(cell.left(), cell.top() + row * laneHeight, cell.width(), laneHeight);
            const QRectF bar(value < 0.0 ? zero - width : zero, lane.top() + 1.0, width, lane.height() - 2.0);
            if (width > 0.0)
                painter->fillRect(bar, colors[row % 6]);
            const QString text = QStringLiteral("%1: %2").arg(names.value(row), displayedMetric(value, metric));
            const bool inside = width >= metrics.horizontalAdvance(text) + 8.0;
            painter->setPen(inside ? Qt::white : QColor(15, 23, 42));
            QRectF textRect = bar;
            Qt::Alignment alignment = Qt::AlignVCenter | Qt::AlignHCenter;
            if (!inside && value < 0.0) {
                textRect = QRectF(zero - availableWidth, lane.top(), availableWidth - 4.0, lane.height());
                alignment = Qt::AlignVCenter | Qt::AlignRight;
            } else if (!inside) {
                textRect = QRectF(zero + 4.0, lane.top(), availableWidth - 4.0, lane.height());
                alignment = Qt::AlignVCenter | Qt::AlignLeft;
            }
            painter->drawText(textRect, alignment, text);
        }
        painter->restore();
    }

    void drawBar(QPainter *painter, const QFont &font, const QRectF &cell, double value, bool lower,
        double zero, double availableWidth, const QString &text) const
    {
        const double width = m_extent > 0.0 ? std::abs(value) / m_extent * availableWidth : 0.0;
        const double laneHeight = cell.height() / 2.0;
        const QRectF lane(cell.left(), cell.top() + (lower ? 0.0 : laneHeight), cell.width(), laneHeight);
        const QRectF bar(value < 0.0 ? zero - width : zero, lane.top() + 1.0, width, laneHeight - 2.0);
        const QColor color = lower ? QColor(237, 28, 36) : QColor(30, 64, 220);
        if (width > 0.0)
            painter->fillRect(bar, color);
        const QFontMetrics metrics(font);
        const bool inside = width >= metrics.horizontalAdvance(text) + 8.0;
        painter->setPen(inside ? Qt::white : QColor(15, 23, 42));
        QRectF textRect = bar;
        Qt::Alignment alignment = Qt::AlignVCenter | Qt::AlignHCenter;
        if (!inside && value < 0.0) {
            textRect = QRectF(zero - availableWidth, lane.top(), availableWidth - 4.0, lane.height());
            alignment = Qt::AlignVCenter | Qt::AlignRight;
        } else if (!inside) {
            textRect = QRectF(zero + 4.0, lane.top(), availableWidth - 4.0, lane.height());
            alignment = Qt::AlignVCenter | Qt::AlignLeft;
        }
        painter->drawText(textRect, alignment, text);
    }

    double m_extent = 0.0;
};

} // namespace

SensitivityTargetDialog::SensitivityTargetDialog(const Document &document, const QVector<EntityId> &targets,
    QWidget *parent)
    : QDialog(parent)
    , m_table(new QTableWidget(this))
    , m_run(new QPushButton(tr("Run"), this))
{
    setObjectName(QStringLiteral("sensitivityTargetDialog"));
    setWindowTitle(tr("Sensitivity to all"));
    m_table->setObjectName(QStringLiteral("sensitivityTargetTable"));
    m_run->setObjectName(QStringLiteral("runSensitivity"));
    m_table->setColumnCount(2);
    m_table->setHorizontalHeaderLabels({tr("Target"), tr("Status")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    QVector<EntityId> listedTargets;
    for (const EntityId id : targets) {
        if (dynamic_cast<const ModelElement *>(document.find(id)))
            listedTargets.push_back(id);
    }
    m_table->setRowCount(listedTargets.size());
    for (int row = 0; row < listedTargets.size(); ++row) {
        const auto *element = static_cast<const ModelElement *>(document.find(listedTargets[row]));
        if (!element)
            continue;
        auto *name = new QTableWidgetItem(element->displayName());
        name->setData(Qt::UserRole, static_cast<qulonglong>(element->id()));
        const bool enabled = supportedTarget(*element);
        name->setFlags(enabled ? Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable : Qt::NoItemFlags);
        name->setCheckState(enabled ? Qt::Checked : Qt::Unchecked);
        m_table->setItem(row, 0, name);
        m_table->setItem(row, 1, new QTableWidgetItem(enabled ? tr("Ready") : unsupportedReason(*element)));
    }
    m_run->setDefault(true);
    auto *cancel = new QPushButton(tr("Cancel"), this);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel(tr("Select model elements for sensitivity analysis:"), this));
    layout->addWidget(m_table, 1);
    auto *buttonLayout = new QHBoxLayout;
    buttonLayout->addStretch(1);
    buttonLayout->addWidget(m_run);
    buttonLayout->addWidget(cancel);
    layout->addLayout(buttonLayout);
    connect(m_run, &QPushButton::clicked, this, &SensitivityTargetDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &SensitivityTargetDialog::reject);
    connect(m_table, &QTableWidget::itemChanged, this, &SensitivityTargetDialog::updateRunState);
    updateRunState();
    resize(600, 400);
}

QVector<EntityId> SensitivityTargetDialog::selectedTargets() const
{
    QVector<EntityId> result;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem *item = m_table->item(row, 0);
        if (item && (item->flags() & Qt::ItemIsUserCheckable) && item->checkState() == Qt::Checked)
            result.push_back(item->data(Qt::UserRole).toULongLong());
    }
    return result;
}

void SensitivityTargetDialog::updateRunState()
{
    m_run->setEnabled(!selectedTargets().isEmpty());
}

void SensitivityTargetDialog::accept()
{
    if (!selectedTargets().isEmpty())
        QDialog::accept();
}

SensitivityDialog::SensitivityDialog(QWidget *parent)
    : QDialog(parent)
    , m_target(new QComboBox(this))
    , m_metric(new QComboBox(this))
    , m_table(new QTableWidget(this))
    , m_status(new QLabel(this))
    , m_cancel(new QPushButton(tr("Cancel"), this))
{
    setObjectName(QStringLiteral("sensitivityDialog"));
    setWindowTitle(tr("Sensitivity to all"));
    m_target->setObjectName(QStringLiteral("sensitivityTarget"));
    m_metric->setObjectName(QStringLiteral("sensitivityMetric"));
    m_table->setObjectName(QStringLiteral("sensitivityTable"));
    m_status->setObjectName(QStringLiteral("sensitivityStatus"));
    m_cancel->setObjectName(QStringLiteral("cancelSensitivity"));
    m_status->setWordWrap(true);
    m_metric->addItems(metricNames());
    m_table->setColumnCount(3);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(2 * fontMetrics().height() + 12);
    m_table->horizontalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->setItemDelegateForColumn(2, new TornadoBarDelegate(this));
    auto *form = new QFormLayout;
    form->addRow(tr("Target"), m_target);
    form->addRow(tr("Display"), m_metric);
    auto *buttonsLayout = new QHBoxLayout;
    auto *copy = new QPushButton(tr("Copy report"), this);
    copy->setObjectName(QStringLiteral("copySensitivityReport"));
    buttonsLayout->addWidget(copy);
    buttonsLayout->addStretch(1);
    buttonsLayout->addWidget(m_cancel);
    auto *close = new QPushButton(tr("Close"), this);
    buttonsLayout->addWidget(close);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_status);
    layout->addWidget(m_table, 1);
    layout->addLayout(buttonsLayout);
    connect(m_target, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { rebuildTable(); });
    connect(m_metric, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { rebuildTable(); });
    connect(m_cancel, &QPushButton::clicked, this, &SensitivityDialog::cancelRequested);
    connect(close, &QPushButton::clicked, this, &SensitivityDialog::reject);
    connect(copy, &QPushButton::clicked, this, [this]() {
        auto *data = new QMimeData;
        data->setHtml(reportHtml());
        data->setText(reportText());
        QApplication::clipboard()->setMimeData(data);
    });
    resize(1000, 500);
}

void SensitivityDialog::start(const Document &document, const QVector<EntityId> &targets)
{
    QStringList names;
    for (const EntityId id : targets) {
        if (const auto *element = dynamic_cast<const ModelElement *>(document.find(id)))
            names.push_back(element->displayName());
    }
    m_result.reset();
    m_target->clear();
    m_table->setRowCount(0);
    m_status->setText(tr("Running sensitivity analysis for %1...").arg(names.join(QStringLiteral(", "))));
    m_busy = true;
    m_cancel->setEnabled(true);
}

const SensitivityTargetResult *SensitivityDialog::currentTarget() const
{
    if (!m_result)
        return nullptr;
    const QString nameKey = m_target->currentData().toString();
    const auto found = std::find_if(m_result->targets.begin(), m_result->targets.end(),
        [&nameKey](const SensitivityTargetResult &target) { return target.targetNameKey == nameKey; });
    return found == m_result->targets.end() ? nullptr : &*found;
}

void SensitivityDialog::showResult(std::shared_ptr<const SensitivityResult> result)
{
    if (!result)
        return;
    m_result = std::move(result);
    m_busy = false;
    m_cancel->setEnabled(false);
    m_target->blockSignals(true);
    m_target->clear();
    int firstCompleted = -1;
    for (int index = 0; index < m_result->targets.size(); ++index) {
        const SensitivityTargetResult &target = m_result->targets[index];
        m_target->addItem(target.targetName, target.targetNameKey);
        if (firstCompleted < 0 && target.status == SimulationRunStatus::Completed)
            firstCompleted = index;
    }
    m_target->setCurrentIndex(qMax(0, firstCompleted));
    m_target->blockSignals(false);
    rebuildTable();
}

void SensitivityDialog::rebuildTable()
{
    const SensitivityTargetResult *target = currentTarget();
    m_table->setRowCount(0);
    if (!target) {
        m_status->setText(m_result && m_result->status == SimulationRunStatus::Cancelled
            ? tr("Sensitivity analysis cancelled.") : tr("No sensitivity results are available."));
        return;
    }
    if (target->status != SimulationRunStatus::Completed) {
        m_status->setText(tr("Sensitivity analysis failed: %1").arg(targetIssueText(*target)));
        return;
    }
    const SensitivityMetric metric = static_cast<SensitivityMetric>(m_metric->currentIndex());
    const QVector<DisplayRow> rows = sortedRows(*target, metric);
    m_status->setText(tr("%1: %2, %3 runs").arg(target->targetName, metricNames()[m_metric->currentIndex()])
        .arg(m_result->runCount));
    m_table->setRowCount(rows.size());
    auto *delegate = static_cast<TornadoBarDelegate *>(m_table->itemDelegateForColumn(2));
    double extent = 0.0;
    for (const DisplayRow &row : rows) {
        if (row.numeric) {
            extent = std::max({extent, std::abs(row.numeric->lowerValue(metric)),
                std::abs(row.numeric->upperValue(metric))});
        } else {
            for (const SensitivityChoiceScenario &scenario : row.choices->scenarios)
                extent = std::max(extent, std::abs(scenario.value(metric)));
        }
    }
    delegate->setExtent(extent);
    for (int rowIndex = 0; rowIndex < rows.size(); ++rowIndex) {
        const DisplayRow &display = rows[rowIndex];
        if (display.numeric) {
            const SensitivityBar &bar = *display.numeric;
            const double lower = bar.lowerValue(metric);
            const double upper = bar.upperValue(metric);
            QString literal = QStringLiteral("%1 = %2").arg(bar.displayName, number(bar.baseInput));
            if (!bar.unit.isEmpty())
                literal += QStringLiteral(" (%1)").arg(bar.unit);
            auto *literalItem = new QTableWidgetItem(literal);
            literalItem->setToolTip(literal);
            m_table->setItem(rowIndex, 0, literalItem);
            auto *inputs = new QTableWidgetItem(QStringLiteral("-(%1)\n+(%2)")
                .arg(number(bar.lowerInput), number(bar.upperInput)));
            inputs->setTextAlignment(Qt::AlignVCenter | Qt::AlignRight);
            m_table->setItem(rowIndex, 1, inputs);
            auto *tornado = new QTableWidgetItem;
            tornado->setData(Qt::UserRole, lower);
            tornado->setData(Qt::UserRole + 1, upper);
            tornado->setData(Qt::UserRole + 2,
                metric == SensitivityMetric::MeanAbsoluteDifference || metric == SensitivityMetric::SumSquaresError);
            tornado->setData(Qt::UserRole + 3, static_cast<int>(metric));
            tornado->setToolTip(QStringLiteral("%1\n%2").arg(displayedMetric(lower, metric), displayedMetric(upper, metric)));
            m_table->setItem(rowIndex, 2, tornado);
            m_table->setRowHeight(rowIndex, 2 * fontMetrics().height() + 12);
            continue;
        }
        const SensitivityChoiceBar &bar = *display.choices;
        auto *literal = new QTableWidgetItem(QStringLiteral("%1\nBase: %2").arg(bar.displayName, bar.baseChoiceDisplayName));
        literal->setToolTip(QStringLiteral("%1\nBase choice: %2").arg(bar.displayName, bar.baseChoiceKey));
        m_table->setItem(rowIndex, 0, literal);
        QVariantList values;
        QStringList names;
        QStringList tooltip;
        for (const SensitivityChoiceScenario &scenario : bar.scenarios) {
            values.push_back(scenario.value(metric));
            names.push_back(scenario.displayName);
            tooltip.push_back(QStringLiteral("%1 (%2): %3").arg(scenario.displayName, scenario.choiceKey,
                displayedMetric(scenario.value(metric), metric)));
        }
        auto *inputs = new QTableWidgetItem(names.isEmpty() ? tr("No alternatives") : names.join(QChar('\n')));
        inputs->setTextAlignment(Qt::AlignVCenter | Qt::AlignRight);
        m_table->setItem(rowIndex, 1, inputs);
        auto *tornado = new QTableWidgetItem;
        tornado->setData(Qt::UserRole, values);
        tornado->setData(Qt::UserRole + 1, names);
        tornado->setData(Qt::UserRole + 3, static_cast<int>(metric));
        tornado->setData(Qt::UserRole + 4, true);
        tornado->setToolTip(tooltip.join(QChar('\n')));
        m_table->setItem(rowIndex, 2, tornado);
        m_table->setRowHeight(rowIndex, qMax(2, bar.scenarios.size()) * fontMetrics().height() + 12);
    }
}

QString SensitivityDialog::reportText() const
{
    const SensitivityTargetResult *target = currentTarget();
    if (!target)
        return {};
    const SensitivityMetric metric = static_cast<SensitivityMetric>(m_metric->currentIndex());
    const QVector<SensitivityBar> bars = sortedBars(*target, metric);
    QStringList lines {tr("Target\t%1").arg(target->targetName), tr("Display\t%1").arg(metricNames()[m_metric->currentIndex()]),
        QStringLiteral("Literal\tLower input\tUpper input\tLower value\tUpper value\tScore")};
    for (const SensitivityBar &bar : bars)
        lines.push_back(QStringLiteral("%1\t%2\t%3\t%4\t%5\t%6")
            .arg(bar.displayName, number(bar.lowerInput), number(bar.upperInput), number(bar.lowerValue(metric)),
                number(bar.upperValue(metric)), number(bar.scoreFor(metric))));
    const QVector<SensitivityChoiceBar> choiceBars = sortedChoiceBars(*target, metric);
    if (!choiceBars.isEmpty())
        lines.push_back(QStringLiteral("Parameter\tBase choice\tAlternative\tMetric value\tScore"));
    for (const SensitivityChoiceBar &bar : choiceBars) {
        for (const SensitivityChoiceScenario &scenario : bar.scenarios)
            lines.push_back(QStringLiteral("%1\t%2\t%3\t%4\t%5").arg(bar.displayName, bar.baseChoiceDisplayName,
                scenario.displayName, number(scenario.value(metric)), number(bar.scoreFor(metric))));
    }
    return lines.join(QChar('\n'));
}

QString SensitivityDialog::reportHtml() const
{
    const SensitivityTargetResult *target = currentTarget();
    if (!target)
        return {};
    const SensitivityMetric metric = static_cast<SensitivityMetric>(m_metric->currentIndex());
    const QVector<SensitivityBar> bars = sortedBars(*target, metric);
    QString html = QStringLiteral("<p><b>Target: %1</b><br>Display: %2</p>")
        .arg(target->targetName.toHtmlEscaped(), metricNames()[m_metric->currentIndex()].toHtmlEscaped());
    html += QStringLiteral("<table border=\"1\" cellspacing=\"0\" cellpadding=\"4\"><tr><th>Literal</th>"
        "<th>Lower input</th><th>Upper input</th><th>Lower value</th><th>Upper value</th><th>Score</th></tr>");
    for (const SensitivityBar &bar : bars) {
        html += QStringLiteral("<tr><td>%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td><td>%6</td></tr>")
            .arg(bar.displayName.toHtmlEscaped(), number(bar.lowerInput), number(bar.upperInput),
                number(bar.lowerValue(metric)), number(bar.upperValue(metric)), number(bar.scoreFor(metric)));
    }
    html += QStringLiteral("</table>");
    const QVector<SensitivityChoiceBar> choiceBars = sortedChoiceBars(*target, metric);
    if (!choiceBars.isEmpty()) {
        html += QStringLiteral("<table border=\"1\" cellspacing=\"0\" cellpadding=\"4\"><tr><th>Parameter</th>"
            "<th>Base choice</th><th>Alternative</th><th>Metric value</th><th>Score</th></tr>");
        for (const SensitivityChoiceBar &bar : choiceBars) {
            for (const SensitivityChoiceScenario &scenario : bar.scenarios) {
                html += QStringLiteral("<tr><td>%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td></tr>")
                    .arg(bar.displayName.toHtmlEscaped(), bar.baseChoiceDisplayName.toHtmlEscaped(),
                        scenario.displayName.toHtmlEscaped(), number(scenario.value(metric)), number(bar.scoreFor(metric)));
            }
        }
        html += QStringLiteral("</table>");
    }
    return html;
}

void SensitivityDialog::reject()
{
    if (m_busy)
        emit cancelRequested();
    QDialog::reject();
}
