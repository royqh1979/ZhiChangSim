#include "ZipContainer.h"

#include <QCoreApplication>
#include <zlib.h>

#include <algorithm>

namespace qds::io::detail {
namespace {

constexpr quint32 localHeaderSignature = 0x04034b50;
constexpr quint32 centralHeaderSignature = 0x02014b50;
constexpr quint32 endSignature = 0x06054b50;
constexpr int maximumEntrySize = 64 * 1024 * 1024;

void setError(QString *errorMessage, const QString &message)
{
    if (errorMessage)
        *errorMessage = message;
}

quint16 read16(const QByteArray &data, int offset)
{
    return static_cast<quint16>(static_cast<quint8>(data.at(offset)))
        | (static_cast<quint16>(static_cast<quint8>(data.at(offset + 1))) << 8);
}

quint32 read32(const QByteArray &data, int offset)
{
    return static_cast<quint32>(read16(data, offset))
        | (static_cast<quint32>(read16(data, offset + 2)) << 16);
}

void append16(QByteArray &data, quint16 value)
{
    data.append(static_cast<char>(value & 0xff));
    data.append(static_cast<char>((value >> 8) & 0xff));
}

void append32(QByteArray &data, quint32 value)
{
    append16(data, static_cast<quint16>(value & 0xffff));
    append16(data, static_cast<quint16>(value >> 16));
}

quint32 checksum(const QByteArray &data)
{
    return static_cast<quint32>(::crc32(0,
        reinterpret_cast<const Bytef *>(data.constData()), static_cast<uInt>(data.size())));
}

bool compressRaw(const QByteArray &input, QByteArray &output, QString *errorMessage)
{
    z_stream stream = {};
    if (::deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "Could not initialize ZIP compression."));
        return false;
    }
    output.resize(static_cast<int>(::deflateBound(&stream, static_cast<uLong>(input.size()))));
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(input.constData()));
    stream.avail_in = static_cast<uInt>(input.size());
    stream.next_out = reinterpret_cast<Bytef *>(output.data());
    stream.avail_out = static_cast<uInt>(output.size());
    const int result = ::deflate(&stream, Z_FINISH);
    const uLong compressedSize = stream.total_out;
    ::deflateEnd(&stream);
    if (result != Z_STREAM_END) {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "Could not compress a ZIP entry."));
        return false;
    }
    output.resize(static_cast<int>(compressedSize));
    return true;
}

bool decompressRaw(const char *input, quint32 inputSize, quint32 outputSize, QByteArray &output, QString *errorMessage)
{
    if (inputSize > maximumEntrySize || outputSize > maximumEntrySize) {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP entry is too large."));
        return false;
    }
    output.resize(static_cast<int>(std::max<quint32>(outputSize, 1)));
    z_stream stream = {};
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(input));
    stream.avail_in = static_cast<uInt>(inputSize);
    stream.next_out = reinterpret_cast<Bytef *>(output.data());
    stream.avail_out = static_cast<uInt>(output.size());
    if (::inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "Could not initialize ZIP decompression."));
        return false;
    }
    const int result = ::inflate(&stream, Z_FINISH);
    const uLong actualSize = stream.total_out;
    ::inflateEnd(&stream);
    if (result != Z_STREAM_END || actualSize != outputSize) {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "The compressed ZIP entry is damaged."));
        return false;
    }
    output.resize(static_cast<int>(actualSize));
    return true;
}

struct WrittenEntry {
    QByteArray name;
    QByteArray contents;
    quint32 crc = 0;
    quint32 size = 0;
    quint32 offset = 0;
    bool compressed = false;
};

struct CentralEntry {
    QByteArray name;
    quint16 flags = 0;
    quint16 method = 0;
    quint32 compressedSize = 0;
    quint32 size = 0;
    quint32 crc = 0;
    quint32 offset = 0;
};

bool extractEntry(const QByteArray &archive, const CentralEntry &entry, QByteArray &output, QString *errorMessage)
{
    if (archive.size() < 30 || (entry.flags & 1) != 0
        || entry.offset > static_cast<quint32>(archive.size() - 30)
        || read32(archive, static_cast<int>(entry.offset)) != localHeaderSignature) {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP entry is invalid or encrypted."));
        return false;
    }
    const int headerOffset = static_cast<int>(entry.offset);
    const int dataOffset = headerOffset + 30 + read16(archive, headerOffset + 26) + read16(archive, headerOffset + 28);
    if (dataOffset < headerOffset || entry.compressedSize > static_cast<quint32>(archive.size() - dataOffset)) {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP entry is truncated."));
        return false;
    }
    if (entry.method == 0) {
        if (entry.compressedSize != entry.size || entry.size > maximumEntrySize) {
            setError(errorMessage, QCoreApplication::translate("ZipContainer", "The stored ZIP entry is invalid."));
            return false;
        }
        output = archive.mid(dataOffset, static_cast<int>(entry.size));
    } else if (entry.method == 8) {
        if (!decompressRaw(archive.constData() + dataOffset, entry.compressedSize, entry.size, output, errorMessage))
            return false;
    } else {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP compression method is not supported."));
        return false;
    }
    if (checksum(output) != entry.crc) {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP entry failed its checksum verification."));
        return false;
    }
    return true;
}

} // namespace

QByteArray writeZipEntries(const QVector<ZipArchiveEntry> &sources, QString *errorMessage)
{
    QByteArray output;
    QVector<WrittenEntry> entries;
    for (const ZipArchiveEntry &source : sources) {
        const QByteArray encodedName = source.name.toUtf8();
        if (source.name.isEmpty() || encodedName.size() > 65535) {
            setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP entry name is invalid."));
            return {};
        }
        WrittenEntry entry;
        entry.name = encodedName;
        entry.size = static_cast<quint32>(source.data.size());
        entry.crc = checksum(source.data);
        entry.offset = static_cast<quint32>(output.size());
        entry.compressed = source.useCompression;
        if (source.useCompression) {
            if (!compressRaw(source.data, entry.contents, errorMessage))
                return {};
        } else {
            entry.contents = source.data;
        }
        append32(output, localHeaderSignature);
        append16(output, 20);
        append16(output, 0x0800);
        append16(output, source.useCompression ? 8 : 0);
        append16(output, 0);
        append16(output, 0);
        append32(output, entry.crc);
        append32(output, static_cast<quint32>(entry.contents.size()));
        append32(output, entry.size);
        append16(output, static_cast<quint16>(entry.name.size()));
        append16(output, 0);
        output.append(entry.name);
        output.append(entry.contents);
        entries.push_back(std::move(entry));
    }
    const quint32 centralOffset = static_cast<quint32>(output.size());
    for (const WrittenEntry &entry : entries) {
        append32(output, centralHeaderSignature);
        append16(output, 20);
        append16(output, 20);
        append16(output, 0x0800);
        append16(output, entry.compressed ? 8 : 0);
        append16(output, 0);
        append16(output, 0);
        append32(output, entry.crc);
        append32(output, static_cast<quint32>(entry.contents.size()));
        append32(output, entry.size);
        append16(output, static_cast<quint16>(entry.name.size()));
        append16(output, 0);
        append16(output, 0);
        append16(output, 0);
        append16(output, 0);
        append32(output, 0);
        append32(output, entry.offset);
        output.append(entry.name);
    }
    const quint32 centralSize = static_cast<quint32>(output.size()) - centralOffset;
    append32(output, endSignature);
    append16(output, 0);
    append16(output, 0);
    append16(output, static_cast<quint16>(entries.size()));
    append16(output, static_cast<quint16>(entries.size()));
    append32(output, centralSize);
    append32(output, centralOffset);
    append16(output, 0);
    return output;
}

bool readZipEntries(const QByteArray &archive, const QVector<QString> &requestedNames,
    bool caseSensitiveNames, QHash<QString, QByteArray> &entries, QString *errorMessage)
{
    if (archive.size() < 22) {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP container is too small."));
        return false;
    }
    const int firstCandidate = std::max(0, archive.size() - 22 - 65535);
    int endOffset = -1;
    for (int offset = archive.size() - 22; offset >= firstCandidate; --offset) {
        if (read32(archive, offset) == endSignature) {
            endOffset = offset;
            break;
        }
    }
    if (endOffset < 0) {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP container has no directory."));
        return false;
    }
    const quint16 entryCount = read16(archive, endOffset + 10);
    if (entryCount != requestedNames.size()) {
        setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP container has an unexpected entry count."));
        return false;
    }
    const quint32 centralOffset = read32(archive, endOffset + 16);
    int offset = static_cast<int>(centralOffset);
    QHash<QString, CentralEntry> selected;
    QHash<QString, QString> requestedKeys;
    for (const QString &name : requestedNames)
        requestedKeys.insert(caseSensitiveNames ? name : name.toCaseFolded(), name);
    for (quint16 index = 0; index < entryCount; ++index) {
        if (offset < 0 || offset > archive.size() - 46 || read32(archive, offset) != centralHeaderSignature) {
            setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP directory is damaged."));
            return false;
        }
        CentralEntry entry;
        entry.flags = read16(archive, offset + 8);
        entry.method = read16(archive, offset + 10);
        entry.crc = read32(archive, offset + 16);
        entry.compressedSize = read32(archive, offset + 20);
        entry.size = read32(archive, offset + 24);
        const quint16 nameLength = read16(archive, offset + 28);
        const quint16 extraLength = read16(archive, offset + 30);
        const quint16 commentLength = read16(archive, offset + 32);
        entry.offset = read32(archive, offset + 42);
        if (offset > archive.size() - 46 - nameLength - extraLength - commentLength) {
            setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP directory is truncated."));
            return false;
        }
        entry.name = archive.mid(offset + 46, nameLength);
        const QString decodedName = QString::fromUtf8(entry.name);
        const QString key = caseSensitiveNames ? decodedName : decodedName.toCaseFolded();
        const auto requested = requestedKeys.constFind(key);
        if (requested != requestedKeys.constEnd()) {
            if (selected.contains(requested.value())) {
                setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP container contains a duplicate entry."));
                return false;
            }
            selected.insert(requested.value(), entry);
        }
        offset += 46 + nameLength + extraLength + commentLength;
    }
    for (const QString &name : requestedNames) {
        const auto found = selected.constFind(name);
        if (found == selected.constEnd()) {
            setError(errorMessage, QCoreApplication::translate("ZipContainer", "The ZIP container is missing a required entry."));
            return false;
        }
        QByteArray contents;
        if (!extractEntry(archive, found.value(), contents, errorMessage))
            return false;
        entries.insert(name, contents);
    }
    return true;
}

} // namespace qds::io::detail
