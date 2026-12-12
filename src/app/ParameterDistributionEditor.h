#pragma once

#include <core/experiment/ParameterDistribution.h>
#include <core/Model.h>

#include <QComboBox>
#include <QPair>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QHBoxLayout;
class QLabel;
class NumericSpinBox;

class ParameterDistributionEditor : public QWidget
{
    Q_OBJECT

public:
    explicit ParameterDistributionEditor(double currentValue,
        const std::optional<qds::core::SimulationRange> &range = std::nullopt, QWidget *parent = nullptr);

    qds::core::DistributionSpec spec() const;
    QComboBox *takeKindCombo();
    void setLookupDefinitions(const QVector<QPair<QString, qds::core::LookupDefinition>> &definitions);

private:
    struct Field {
        QLabel *label = nullptr;
        NumericSpinBox *editor = nullptr;
    };

    void rebuildFields();
    void addField(const QString &name, double value);
    void addLookupField();
    qds::core::DistributionKind kind() const { return static_cast<qds::core::DistributionKind>(m_kind->currentIndex()); }

    double m_currentValue;
    qds::core::SimulationRange m_range;
    QComboBox *m_kind;
    QHBoxLayout *m_fieldsLayout;
    QVector<Field> m_fields;
    QComboBox *m_lookup;
    QVector<QPair<QString, qds::core::LookupDefinition>> m_lookupDefinitions;
    QCheckBox *m_truncate;
    QLabel *m_truncateMinimumLabel;
    QLabel *m_truncateMaximumLabel;
    NumericSpinBox *m_truncateMinimum;
    NumericSpinBox *m_truncateMaximum;
};
