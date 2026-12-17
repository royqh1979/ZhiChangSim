#pragma once

#include <core/experiment/ParameterDistribution.h>

#include <QWidget>

class QComboBox;
class QLabel;

class LookupChoiceDistributionEditor : public QWidget
{
    Q_OBJECT

public:
    explicit LookupChoiceDistributionEditor(const qds::core::LookupAlternatives &alternatives, QWidget *parent = nullptr);

    qds::core::LookupChoiceDistributionSpec spec() const { return m_spec; }
    void setSpec(const qds::core::LookupChoiceDistributionSpec &spec);
    QComboBox *takeKindCombo();

signals:
    void specChanged();

private:
    void resetSpec();
    void editParameters();
    void updateSummary();

    qds::core::LookupAlternatives m_alternatives;
    qds::core::LookupChoiceDistributionSpec m_spec;
    QComboBox *m_kind = nullptr;
    QLabel *m_summary = nullptr;
};
