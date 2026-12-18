#pragma once

#include <QString>

class QCoreApplication;

QString activeApplicationLanguage();
void installApplicationTranslation(QCoreApplication &application);
