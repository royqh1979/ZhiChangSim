#include "SliderGroupSettingsDialog.h"

#include "DocumentController.h"

#include <QDialogButtonBox>
#include <QListWidget>
#include <QVBoxLayout>

#include <algorithm>

SliderGroupSettingsDialog::SliderGroupSettingsDialog(DocumentController *controller,
    const qds::core::SliderGroupDefinition::Data &data, QWidget *parent)
    : QDialog(parent)
    , m_variables(new QListWidget(this))
    , m_data(data)
{
    setObjectName(QStringLiteral("sliderGroupSettingsDialog"));
    setWindowTitle(tr("Slider Group Settings"));
    m_variables->setObjectName(QStringLiteral("sliderGroupVariableList"));
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_variables);

    QVector<const qds::core::ModelElement *> literals;
    if (controller) {
        for (const qds::core::ModelElement &element : controller->document().model().elements()) {
            if (controller->document().isScalarLiteralVariable(element.id()))
                literals.push_back(&element);
        }
    }
    std::sort(literals.begin(), literals.end(), [](const qds::core::ModelElement *left,
        const qds::core::ModelElement *right) {
        return QString::localeAwareCompare(left->displayName(), right->displayName()) < 0;
    });
    for (const qds::core::ModelElement *element : literals) {
        auto *item = new QListWidgetItem(element->displayName(), m_variables);
        item->setData(Qt::UserRole, static_cast<qulonglong>(element->id()));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(m_data.literalIds.contains(element->id()) ? Qt::Checked : Qt::Unchecked);
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    resize(360, 320);
}

qds::core::SliderGroupDefinition::Data SliderGroupSettingsDialog::data() const
{
    qds::core::SliderGroupDefinition::Data result = m_data;
    result.literalIds.clear();
    for (int row = 0; row < m_variables->count(); ++row) {
        const QListWidgetItem *item = m_variables->item(row);
        if (item->checkState() == Qt::Checked)
            result.literalIds.push_back(item->data(Qt::UserRole).toULongLong());
    }
    return result;
}
