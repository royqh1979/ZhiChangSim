#include "Translation.h"

#include "AppSettings.h"

#include <QCoreApplication>
#include <QLocale>
#include <QTranslator>

namespace {

QString detectApplicationLanguage()
{
    const AppearanceSettings settings = loadAppearanceSettings();
    return settings.language == QStringLiteral("zh_CN")
            || (settings.language == QStringLiteral("system") && QLocale::system().language() == QLocale::Chinese)
        ? QStringLiteral("zh_CN") : QStringLiteral("en");
}

} // namespace

QString activeApplicationLanguage()
{
    static const QString language = detectApplicationLanguage();
    return language;
}

void installApplicationTranslation(QCoreApplication &application)
{
    if (activeApplicationLanguage() != QStringLiteral("zh_CN"))
        return;
    auto *translator = new QTranslator(&application);
    if (translator->load(QStringLiteral(":/i18n/ZhiChangSim_zh_CN.qm")))
        application.installTranslator(translator);
    else
        delete translator;
}
