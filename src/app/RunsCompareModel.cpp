#include "RunsCompareModel.h"

#include "LookupChoicePresentation.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>

using namespace qds::core;

namespace {

QString missingValueText()
{
    return QStringLiteral("—");
}

std::optional<ScalarLiteralTargetKind> sourceInputKind(const SimulationRun &run, const QString &nameKey)
{
    for (const RunVariableInfo &variable : run.variables()) {
        if (variable.nameKey() == nameKey)
            return variable.inputKind();
    }
    return std::nullopt;
}

QString revisionTooltip(RunRevisionStatus status)
{
    if (status == RunRevisionStatus::Outdated)
        return QCoreApplication::translate("RunsCompareModel", "Model definition changed; parameters cannot be compared.");
    if (status == RunRevisionStatus::Unknown)
        return QCoreApplication::translate("RunsCompareModel", "External or unknown Runs cannot be compared.");
    return {};
}

}

RunsCompareModel::Row RunsCompareModel::literalRow(const ModelElement &element, const SimulationController &controller,
    const QVector<SimulationRun> &runs) const
{
    RunsCompareModel::Row row;
    row.nameKey = element.nameKey();
    row.displayName = element.displayName();
    row.unit = element.unit();
    row.kind = RunsCompareModel::RowKind::Literal;
    const std::optional<ScalarLiteralTargetKind> inputKind = element.kind() == ElementKind::Stock
        ? std::optional<ScalarLiteralTargetKind>(ScalarLiteralTargetKind::StockInitialValue)
        : element.kind() == ElementKind::Flow
            ? std::optional<ScalarLiteralTargetKind>(ScalarLiteralTargetKind::ConstantFlow)
            : std::optional<ScalarLiteralTargetKind>(ScalarLiteralTargetKind::LiteralVariable);
    for (const SimulationRun &run : runs) {
        if (controller.revisionStatus(run) != RunRevisionStatus::Current) {
            row.values.push_back(missingValueText());
            row.toolTips.push_back(revisionTooltip(controller.revisionStatus(run)));
            continue;
        }
        const std::optional<double> value = run.literalValue(element.nameKey());
        const std::optional<ScalarLiteralTargetKind> sourceKind = sourceInputKind(run, element.nameKey());
        row.values.push_back(value && sourceKind == inputKind && std::isfinite(*value)
            ? QString::number(*value, 'g', 15) : missingValueText());
        row.toolTips.push_back(QString());
    }
    return row;
}

RunsCompareModel::Row RunsCompareModel::lookupRow(const Lookup &lookup, const SimulationController &controller,
    const QVector<SimulationRun> &runs) const
{
    RunsCompareModel::Row row;
    row.nameKey = lookup.nameKey();
    row.displayName = lookup.displayName();
    row.unit = lookup.unit();
    row.kind = RunsCompareModel::RowKind::Lookup;
    for (const SimulationRun &run : runs) {
        if (controller.revisionStatus(run) != RunRevisionStatus::Current) {
            row.values.push_back(missingValueText());
            row.toolTips.push_back(revisionTooltip(controller.revisionStatus(run)));
            continue;
        }
        const std::optional<SimulationRunLookupChoice> choice = run.lookupChoice(lookup.nameKey());
        const LookupAlternative *current = choice ? lookup.alternatives().find(choice->choiceKey) : nullptr;
        row.values.push_back(current
            ? lookupChoiceDisplayText(lookup.alternatives(), *current) : missingValueText());
        row.toolTips.push_back(current ? choice->choiceKey : QString());
    }
    return row;
}

RunsCompareModel::RunsCompareModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void RunsCompareModel::setRuns(const QVector<SimulationRun> &loadedRuns, const Document &document,
    const SimulationController &controller)
{
    beginResetModel();
    m_rows.clear();
    m_runNames.clear();
    m_statusMessage.clear();
    QStringList outdatedNames;
    QStringList unknownNames;
    for (const SimulationRun &run : loadedRuns) {
        m_runNames.push_back(run.name());
        const RunRevisionStatus status = controller.revisionStatus(run);
        if (status == RunRevisionStatus::Outdated)
            outdatedNames.push_back(run.name());
        else if (status == RunRevisionStatus::Unknown)
            unknownNames.push_back(run.name());
    }
    QStringList statusMessages;
    if (!outdatedNames.isEmpty()) {
        statusMessages.push_back(tr("Model definition changed; parameters cannot be compared: %1.")
            .arg(outdatedNames.join(QStringLiteral(", "))));
    }
    if (!unknownNames.isEmpty()) {
        statusMessages.push_back(tr("External / Unknown Runs cannot be compared: %1.")
            .arg(unknownNames.join(QStringLiteral(", "))));
    }
    m_statusMessage = statusMessages.join(QStringLiteral(" "));

    for (const ModelElement &element : document.model().elements()) {
        if (!document.isModelParameter(element.id()))
            continue;
        if (document.scalarLiteralTargetKind(element.id()))
            m_rows.push_back(literalRow(element, controller, loadedRuns));
        else if (const auto *lookup = dynamic_cast<const Lookup *>(&element))
            m_rows.push_back(lookupRow(*lookup, controller, loadedRuns));
    }
    std::sort(m_rows.begin(), m_rows.end(), [](const Row &left, const Row &right) {
        const int order = QString::localeAwareCompare(left.displayName, right.displayName);
        return order != 0 ? order < 0 : left.nameKey < right.nameKey;
    });
    endResetModel();
}

void RunsCompareModel::clear()
{
    beginResetModel();
    m_rows.clear();
    m_runNames.clear();
    m_statusMessage.clear();
    endResetModel();
}

int RunsCompareModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int RunsCompareModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() || m_rows.isEmpty() ? 0 : 2 + m_runNames.size();
}

QVariant RunsCompareModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size() || index.column() >= columnCount())
        return {};
    const Row &row = m_rows[index.row()];
    if (role == Qt::TextAlignmentRole) {
        return QVariant::fromValue(index.column() >= 2 && row.kind == RowKind::Literal
            ? Qt::AlignRight | Qt::AlignVCenter : Qt::AlignLeft | Qt::AlignVCenter);
    }
    if (role == Qt::ToolTipRole && index.column() >= 2)
        return row.toolTips.value(index.column() - 2);
    if (role != Qt::DisplayRole)
        return {};
    if (index.column() == 0)
        return row.displayName;
    if (index.column() == 1)
        return row.unit;
    return row.values.value(index.column() - 2);
}

QVariant RunsCompareModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole)
        return QAbstractTableModel::headerData(section, orientation, role);
    if (orientation == Qt::Vertical)
        return section + 1;
    if (section == 0)
        return tr("Parameter");
    if (section == 1)
        return tr("Unit");
    return m_runNames.value(section - 2);
}
