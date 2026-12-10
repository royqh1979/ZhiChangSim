#pragma once

#include <QSize>
#include <QString>

struct AppearanceSettings {
    QString fontFamily;
    int fontPixelSize = 12;
    double iconSizeScale = 2.0;
    QString language;
    bool autoSaveEnabled = true;

    QSize iconSize() const;
};

enum class CanvasDeleteAction {
    Ask,
    RemoveFromView,
    DeleteFromModel
};

CanvasDeleteAction loadCanvasDeleteAction();
void saveCanvasDeleteAction(CanvasDeleteAction action);


AppearanceSettings defaultAppearanceSettings();
AppearanceSettings loadAppearanceSettings();
void saveAppearanceSettings(const AppearanceSettings &settings);
