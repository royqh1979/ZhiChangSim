#pragma once

#include <QString>

namespace qds::core {

QString normalizeIdentifier(const QString &name);
QString normalizeParsedIdentifier(const QString &name);
QString trimDisplayName(const QString &name);
bool isConfigurationIdentifier(const QString &nameKey);
bool isReservedIdentifier(const QString &nameKey);
QString quoteIdentifierIfNeeded(const QString &name);
QString quoteUserIdentifierIfNeeded(const QString &name);

} // namespace qds::core
