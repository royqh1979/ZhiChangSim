#include "AppSettings.h"

#include <QApplication>
#include <QFont>
#include <QFontInfo>
#include <QLocale>
#include <QSettings>

#include <algorithm>
#include <cmath>

QSize AppearanceSettings::iconSize() const
{
    const int size = qMax(1, qRound(fontPixelSize * iconSizeScale));
    return QSize(size, size);
}

CanvasDeleteAction loadCanvasDeleteAction()
{
    const QString value = QSettings().value(QStringLiteral("editing/canvasDeleteAction"),
        QStringLiteral("ask")).toString();
    if (value == QStringLiteral("remove-from-view"))
        return CanvasDeleteAction::RemoveFromView;
    if (value == QStringLiteral("delete-from-model"))
        return CanvasDeleteAction::DeleteFromModel;
    return CanvasDeleteAction::Ask;
}

void saveCanvasDeleteAction(CanvasDeleteAction action)
{
    QString value = QStringLiteral("ask");
    if (action == CanvasDeleteAction::RemoveFromView)
        value = QStringLiteral("remove-from-view");
    else if (action == CanvasDeleteAction::DeleteFromModel)
        value = QStringLiteral("delete-from-model");
    QSettings().setValue(QStringLiteral("editing/canvasDeleteAction"), value);
}

AppearanceSettings defaultAppearanceSettings()
{
    const QFont font = QApplication::font();
    AppearanceSettings settings;
    settings.fontFamily = font.family();
    const int fontPixels = QFontInfo(font).pixelSize();
    settings.fontPixelSize = fontPixels > 0 ? std::clamp(fontPixels, 6, 96) : 12;
    settings.iconSizeScale = 1.2;
    settings.language = QStringLiteral("system");
#ifdef Q_OS_WIN
    if (QLocale::system().language() == QLocale::Chinese)
        settings.fontFamily = QStringLiteral("Microsoft YaHei");
#endif
    return settings;
}

AppearanceSettings loadAppearanceSettings()
{
    const AppearanceSettings defaults = defaultAppearanceSettings();
    QSettings store;
    AppearanceSettings settings;
    settings.fontFamily = store.value(QStringLiteral("appearance/fontFamily"), defaults.fontFamily).toString();
    settings.fontPixelSize = store.value(QStringLiteral("appearance/fontPixelSize"), defaults.fontPixelSize).toInt();
    settings.iconSizeScale = store.value(QStringLiteral("appearance/iconSizeScale"), defaults.iconSizeScale).toDouble();
    settings.language = store.value(QStringLiteral("appearance/language"), defaults.language).toString();
    settings.autoSaveEnabled = store.value(QStringLiteral("session/autoSaveEnabled"), true).toBool();
    if (settings.fontFamily.isEmpty())
        settings.fontFamily = defaults.fontFamily;
    if (settings.fontPixelSize < 6 || settings.fontPixelSize > 96)
        settings.fontPixelSize = defaults.fontPixelSize;
    if (!std::isfinite(settings.iconSizeScale) || settings.iconSizeScale < 1.0 || settings.iconSizeScale > 4.0)
        settings.iconSizeScale = defaults.iconSizeScale;
    if (settings.language != QStringLiteral("system") && settings.language != QStringLiteral("en")
        && settings.language != QStringLiteral("zh_CN"))
        settings.language = QStringLiteral("system");
    return settings;
}

void saveAppearanceSettings(const AppearanceSettings &settings)
{
    QSettings store;
    store.setValue(QStringLiteral("appearance/fontFamily"), settings.fontFamily);
    store.setValue(QStringLiteral("appearance/fontPixelSize"), settings.fontPixelSize);
    store.setValue(QStringLiteral("appearance/iconSizeScale"), settings.iconSizeScale);
    store.setValue(QStringLiteral("appearance/language"), settings.language);
    store.setValue(QStringLiteral("session/autoSaveEnabled"), settings.autoSaveEnabled);
}
