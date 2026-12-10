#include "SimulationResultsPage.h"

#include "SimulationController.h"

#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QRadioButton>
#include <QToolButton>
#include <QVBoxLayout>

SimulationResultsPage::SimulationResultsPage(SimulationController *controller, QWidget *parent)
    : SettingsPage(tr("Results"), QIcon(QStringLiteral(":/icons/save.svg")), parent)
    , m_controller(controller)
    , m_companion(new QRadioButton(tr("Model companion directory (default)"), this))
    , m_custom(new QRadioButton(tr("Custom directory"), this))
    , m_directory(new QLineEdit(this))
    , m_browse(new QToolButton(this))
{
    setObjectName(QStringLiteral("resultsPage"));
    m_companion->setObjectName(QStringLiteral("modelCompanionDirectory"));
    m_custom->setObjectName(QStringLiteral("customResultsDirectory"));
    m_directory->setObjectName(QStringLiteral("resultsDirectoryEdit"));
    m_browse->setObjectName(QStringLiteral("browseResultsDirectory"));
    m_browse->setText(QStringLiteral("..."));
    m_browse->setToolTip(tr("Browse for a Run directory"));
    auto *path = new QHBoxLayout;
    path->addWidget(m_directory, 1);
    path->addWidget(m_browse);
    auto *form = new QFormLayout;
    form->addRow(m_companion);
    form->addRow(m_custom);
    form->addRow(tr("Directory"), path);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addStretch(1);
    connect(m_custom, &QRadioButton::toggled, this, [this](bool checked) {
        m_directory->setEnabled(checked);
        m_browse->setEnabled(checked);
        emit changed();
    });
    connect(m_companion, &QRadioButton::toggled, this, &SettingsPage::changed);
    connect(m_directory, &QLineEdit::textChanged, this, &SettingsPage::changed);
    connect(m_browse, &QToolButton::clicked, this, [this]() {
        const QString directory = QFileDialog::getExistingDirectory(this, tr("Select Run directory"), m_directory->text());
        if (!directory.isEmpty())
            m_directory->setText(directory);
    });
}

void SimulationResultsPage::load()
{
    if (!m_controller)
        return;
    m_custom->setChecked(m_controller->usesCustomResultsDirectory());
    m_companion->setChecked(!m_controller->usesCustomResultsDirectory());
    m_directory->setText(m_controller->configuredResultsDirectory());
    m_directory->setEnabled(m_controller->usesCustomResultsDirectory());
    m_browse->setEnabled(m_controller->usesCustomResultsDirectory());
}

bool SimulationResultsPage::apply()
{
    if (!m_controller)
        return false;
    QString error;
    if (!m_controller->setResultsDirectory(m_custom->isChecked(), m_directory->text(), &error)) {
        QMessageBox::warning(this, tr("Run directory"), error);
        return false;
    }
    return true;
}
