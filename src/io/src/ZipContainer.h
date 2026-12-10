#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QVector>

namespace qds::io::detail {

struct ZipArchiveEntry {
    QString name;
    QByteArray data;
    bool useCompression = false;
};

QByteArray writeZipEntries(const QVector<ZipArchiveEntry> &entries, QString *errorMessage);
bool readZipEntries(const QByteArray &archive, const QVector<QString> &requestedNames,
    bool caseSensitiveNames, QHash<QString, QByteArray> &entries, QString *errorMessage);

} // namespace qds::io::detail
