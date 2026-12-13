#include "SessionSettingsPage.h"

#include "AppSettings.h"

#include <QCheckBox>
#include <QVBoxLayout>

SessionSettingsPage::SessionSettingsPage(QWidget *parent)
    : SettingsPage(tr("Session"), QIcon(QStringLiteral(":/icons/settings.svg")), parent)
    , m_autoSaveEnabled(new QCheckBox(tr("Enable session auto-save"), this))
{
    setObjectName(QStringLiteral("sessionSettingsPage"));
    m_autoSaveEnabled->setObjectName(QStringLiteral("sessionAutoSaveEnabled"));
    m_autoSaveEnabled->setToolTip(tr("Automatically write recovery copies for the editing session. Default: enabled. When disabled, automatic recovery-copy updates stop."));
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_autoSaveEnabled);
    layout->addStretch(1);
    connect(m_autoSaveEnabled, &QCheckBox::toggled, this, &SettingsPage::changed);
}

void SessionSettingsPage::load()
{
    m_autoSaveEnabled->setChecked(loadAppearanceSettings().autoSaveEnabled);
}

bool SessionSettingsPage::apply()
{
    AppearanceSettings settings = loadAppearanceSettings();
    settings.autoSaveEnabled = m_autoSaveEnabled->isChecked();
    saveAppearanceSettings(settings);
    emit autoSaveChanged(settings.autoSaveEnabled);
    return true;
}
