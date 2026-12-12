#pragma once

#include <core/experiment/ParameterDistribution.h>
#include <core/Model.h>

#include <QComboBox>
#include <QPair>
#include <QWidget>

class QComboBox;
class QLabel;

class ParameterDistributionEditor : public QWidget
{
    Q_OBJECT

public:
    explicit ParameterDistributionEditor(double currentValue,
        const std::optional<qds::core::SimulationRange> &range = std::nullopt, QWidget *parent = nullptr);

    qds::core::DistributionSpec spec() const { return m_spec; }
    void setSpec(const qds::core::DistributionSpec &spec, const QString &lookupName = {});
    QComboBox *takeKindCombo();
    void setLookupDefinitions(const QVector<QPair<QString, qds::core::LookupDefinition>> &definitions);

signals:
    void specChanged();

private:
    qds::core::DistributionKind kind() const { return static_cast<qds::core::DistributionKind>(m_kind->currentIndex()); }
    void resetSpec();
    void editParameters();
    void updateSummary();

    double m_currentValue;
    qds::core::SimulationRange m_range;
    QComboBox *m_kind;
    QLabel *m_summary;
    qds::core::DistributionSpec m_spec;
    QString m_lookupName;
    QVector<QPair<QString, qds::core::LookupDefinition>> m_lookupDefinitions;
};
