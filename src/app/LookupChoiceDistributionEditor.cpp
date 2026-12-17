#include "LookupChoiceDistributionEditor.h"

#include "LookupChoicePresentation.h"
#include "NumericSpinBox.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

using namespace qds::core;

namespace {

class LookupChoiceDistributionDialog : public QDialog
{
public:
    LookupChoiceDistributionDialog(const LookupAlternatives &alternatives, const LookupChoiceDistributionSpec &spec,
        QWidget *parent = nullptr)
        : QDialog(parent)
        , m_spec(spec)
    {
        setWindowTitle(LookupChoiceDistributionEditor::tr("Lookup choice parameters"));
        setModal(true);
        auto *layout = new QVBoxLayout(this);
        if (const auto *fixed = std::get_if<FixedLookupChoice>(&spec.source)) {
            auto *form = new QFormLayout;
            m_fixed = new QComboBox(this);
            m_fixed->setObjectName(QStringLiteral("lookupFixedChoice"));
            for (const LookupAlternative &choice : alternatives.choices())
                m_fixed->addItem(lookupChoiceDisplayText(alternatives, choice), choice.choiceKey());
            const int selected = m_fixed->findData(fixed->choiceKey);
            m_fixed->setCurrentIndex(selected >= 0 ? selected : 0);
            form->addRow(LookupChoiceDistributionEditor::tr("Alternative:"), m_fixed);
            layout->addLayout(form);
        } else {
            const auto &configured = std::get<WeightedLookupChoices>(spec.source);
            m_table = new QTableWidget(this);
            m_table->setObjectName(QStringLiteral("lookupWeightsTable"));
            m_table->setColumnCount(3);
            m_table->setHorizontalHeaderLabels({LookupChoiceDistributionEditor::tr("Alternative"),
                LookupChoiceDistributionEditor::tr("Weight"), LookupChoiceDistributionEditor::tr("Probability")});
            m_table->verticalHeader()->hide();
            m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
            m_table->setRowCount(alternatives.choices().size());
            int row = 0;
            for (const LookupAlternative &choice : alternatives.choices()) {
                auto *name = new QTableWidgetItem(lookupChoiceDisplayText(alternatives, choice));
                name->setFlags(name->flags() & ~Qt::ItemIsEditable);
                name->setData(Qt::UserRole, choice.choiceKey());
                m_table->setItem(row, 0, name);
                auto *weight = new NumericSpinBox(this);
                weight->setObjectName(QStringLiteral("lookupChoiceWeight%1").arg(row));
                weight->setRange(0.0, 1e100);
                weight->setDecimals(6);
                weight->setValue(1.0);
                for (const LookupChoiceWeight &candidate : configured) {
                    if (candidate.choiceKey == choice.choiceKey())
                        weight->setValue(candidate.weight);
                }
                m_table->setCellWidget(row, 1, weight);
                auto *probability = new QLabel(this);
                m_table->setCellWidget(row, 2, probability);
                m_weights.push_back(weight);
                m_probabilities.push_back(probability);
                connect(weight, QOverload<double>::of(&NumericSpinBox::valueChanged),
                    this, &LookupChoiceDistributionDialog::updateProbabilities);
                ++row;
            }
            updateProbabilities();
            layout->addWidget(m_table);
        }
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);
    }

    LookupChoiceDistributionSpec spec() const
    {
        if (m_fixed)
            return {FixedLookupChoice {m_fixed->currentData().toString()}};
        WeightedLookupChoices choices;
        for (int row = 0; row < m_table->rowCount(); ++row) {
            choices.push_back({m_table->item(row, 0)->data(Qt::UserRole).toString(), m_weights[row]->value()});
        }
        return {choices};
    }

private:
    void updateProbabilities()
    {
        double total = 0.0;
        for (const NumericSpinBox *weight : m_weights)
            total += weight->value();
        for (int index = 0; index < m_weights.size(); ++index) {
            m_probabilities[index]->setText(total > 0.0
                ? QStringLiteral("%1%").arg(100.0 * m_weights[index]->value() / total, 0, 'g', 4)
                : QStringLiteral("—"));
        }
    }

    LookupChoiceDistributionSpec m_spec;
    QComboBox *m_fixed = nullptr;
    QTableWidget *m_table = nullptr;
    QVector<NumericSpinBox *> m_weights;
    QVector<QLabel *> m_probabilities;
};

} // namespace

LookupChoiceDistributionEditor::LookupChoiceDistributionEditor(const LookupAlternatives &alternatives, QWidget *parent)
    : QWidget(parent)
    , m_alternatives(alternatives)
    , m_kind(new QComboBox(this))
    , m_summary(new QLabel(this))
{
    setObjectName(QStringLiteral("lookupChoiceEditor"));
    m_kind->setObjectName(QStringLiteral("lookupChoiceKindCombo"));
    m_kind->addItem(tr("Fixed"));
    m_kind->addItem(tr("Weighted Choices"));
    if (m_alternatives.choices().size() < 2)
        m_kind->setItemData(1, false, Qt::UserRole - 1);
    m_summary->setObjectName(QStringLiteral("lookupChoiceSummary"));
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(m_summary, 1);
    auto *edit = new QToolButton(this);
    edit->setObjectName(QStringLiteral("editLookupChoiceParameters"));
    edit->setText(QStringLiteral("..."));
    edit->setToolTip(tr("Edit Lookup choice parameters"));
    layout->addWidget(edit);
    connect(m_kind, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        &LookupChoiceDistributionEditor::resetSpec);
    connect(edit, &QToolButton::clicked, this, &LookupChoiceDistributionEditor::editParameters);
    resetSpec();
}

void LookupChoiceDistributionEditor::setSpec(const LookupChoiceDistributionSpec &spec)
{
    const QSignalBlocker blocker(m_kind);
    m_kind->setCurrentIndex(std::holds_alternative<WeightedLookupChoices>(spec.source) ? 1 : 0);
    m_spec = spec;
    updateSummary();
}

QComboBox *LookupChoiceDistributionEditor::takeKindCombo()
{
    QComboBox *result = m_kind;
    result->setParent(parentWidget());
    layout()->removeWidget(result);
    return result;
}

void LookupChoiceDistributionEditor::resetSpec()
{
    if (m_kind->currentIndex() == 1) {
        WeightedLookupChoices choices;
        for (const LookupAlternative &choice : m_alternatives.choices())
            choices.push_back({choice.choiceKey(), 1.0});
        m_spec.source = std::move(choices);
    } else {
        m_spec.source = FixedLookupChoice {m_alternatives.defaultChoiceKey()};
    }
    updateSummary();
    emit specChanged();
}

void LookupChoiceDistributionEditor::editParameters()
{
    LookupChoiceDistributionDialog dialog(m_alternatives, m_spec, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_spec = dialog.spec();
    updateSummary();
    emit specChanged();
}

void LookupChoiceDistributionEditor::updateSummary()
{
    if (const auto *fixed = std::get_if<FixedLookupChoice>(&m_spec.source)) {
        const LookupAlternative *choice = m_alternatives.find(fixed->choiceKey);
        m_summary->setText(choice ? lookupChoiceDisplayText(m_alternatives, *choice) : fixed->choiceKey);
    } else {
        const auto &choices = std::get<WeightedLookupChoices>(m_spec.source);
        double total = 0.0;
        for (const LookupChoiceWeight &choice : choices)
            total += choice.weight;
        m_summary->setText(tr("%1 choices; total weight %2").arg(choices.size()).arg(total, 0, 'g', 12));
    }
    m_summary->setToolTip(m_summary->text());
}
