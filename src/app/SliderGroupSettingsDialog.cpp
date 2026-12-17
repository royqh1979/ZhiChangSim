#include "SliderGroupSettingsDialog.h"

#include "DocumentController.h"

#include <QDialogButtonBox>
#include <QListWidget>
#include <QVBoxLayout>

#include <algorithm>

SliderGroupSettingsDialog::SliderGroupSettingsDialog(DocumentController *controller,
    const qds::core::SliderGroupDefinition::Data &data, QWidget *parent)
    : QDialog(parent)
    , m_parameters(new QListWidget(this))
    , m_data(data)
{
    setObjectName(QStringLiteral("sliderGroupSettingsDialog"));
    setWindowTitle(tr("Parameter Panel Settings"));
    m_parameters->setObjectName(QStringLiteral("sliderGroupParameterList"));
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_parameters);

    QVector<const qds::core::ModelElement *> parameters;
    if (controller) {
        for (const qds::core::ModelElement &element : controller->document().model().elements()) {
            if (controller->document().isModelParameter(element.id()))
                parameters.push_back(&element);
        }
    }
    std::sort(parameters.begin(), parameters.end(), [](const qds::core::ModelElement *left,
        const qds::core::ModelElement *right) {
        return QString::localeAwareCompare(left->displayName(), right->displayName()) < 0;
    });
    for (const qds::core::ModelElement *element : parameters) {
        auto *item = new QListWidgetItem(element->displayName(), m_parameters);
        item->setData(Qt::UserRole, static_cast<qulonglong>(element->id()));
        if (element->kind() == qds::core::ElementKind::Lookup)
            item->setToolTip(tr("Lookup Tables"));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(m_data.parameterIds.contains(element->id()) ? Qt::Checked : Qt::Unchecked);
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
    result.parameterIds.clear();
    for (int row = 0; row < m_parameters->count(); ++row) {
        const QListWidgetItem *item = m_parameters->item(row);
        if (item->checkState() == Qt::Checked)
            result.parameterIds.push_back(item->data(Qt::UserRole).toULongLong());
    }
    return result;
}
