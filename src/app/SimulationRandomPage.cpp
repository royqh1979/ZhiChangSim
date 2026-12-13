#include "SimulationRandomPage.h"

#include "DocumentController.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QVBoxLayout>

SimulationRandomPage::SimulationRandomPage(DocumentController *controller, QWidget *parent)
    : SettingsPage(tr("Random"), QIcon(QStringLiteral(":/icons/simulation-settings.svg")), parent)
    , m_controller(controller)
    , m_fixedSeed(new QCheckBox(tr("Use fixed random seed"), this))
    , m_noiseSeed(new QSpinBox(this))
{
    setObjectName(QStringLiteral("randomPage"));
    m_fixedSeed->setObjectName(QStringLiteral("fixedNoiseSeed"));
    m_noiseSeed->setObjectName(QStringLiteral("noiseSeed"));
    m_fixedSeed->setToolTip(tr("Use the specified seed for random functions so runs are reproducible. Default: disabled; each run uses a time-based seed."));
    m_noiseSeed->setToolTip(tr("Seed used by random functions when a fixed seed is enabled. Default: 0. Allowed range: 0 to 2147483647."));
    m_noiseSeed->setRange(0, 2147483647);
    auto *form = new QFormLayout;
    form->addRow(m_fixedSeed);
    form->addRow(tr("RANDOM SEED"), m_noiseSeed);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addStretch(1);
    connect(m_fixedSeed, &QCheckBox::toggled, this, [this](bool checked) {
        m_noiseSeed->setEnabled(checked);
        emit changed();
    });
    connect(m_noiseSeed, QOverload<int>::of(&QSpinBox::valueChanged), this, &SettingsPage::changed);
}

void SimulationRandomPage::load()
{
    if (!m_controller)
        return;
    const auto seed = m_controller->document().noiseSeed();
    m_fixedSeed->setChecked(seed.has_value());
    m_noiseSeed->setValue(seed.value_or(0));
    m_noiseSeed->setEnabled(seed.has_value());
}

bool SimulationRandomPage::apply()
{
    if (!m_controller)
        return false;
    const std::optional<quint32> seed = m_fixedSeed->isChecked()
        ? std::optional<quint32>(static_cast<quint32>(m_noiseSeed->value())) : std::nullopt;
    return m_controller->setNoiseSeed(seed);
}
