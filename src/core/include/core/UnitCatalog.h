#pragma once

#include <QMap>
#include <QObject>
#include <QString>

namespace qds::core {

class UnitCatalog : public QObject
{
    Q_OBJECT

public:
    static QMap<QString, int> definition(const QString &name);
    static QString displayName(const QString &canonicalName);
};

} // namespace qds::core
