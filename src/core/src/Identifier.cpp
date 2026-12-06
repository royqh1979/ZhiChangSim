#include <core/Identifier.h>
#include <core/formula/Function.h>

#include <QString>
#include <QSet>

namespace qds::core {
namespace {

bool trimCharacter(QChar c)
{
    return c == QChar(' ') || c == QChar('\t') || c == QChar('\r') || c == QChar('\n');
}

bool identifierStart(QChar c)
{
    return (c >= QChar('A') && c <= QChar('Z')) || (c >= QChar('a') && c <= QChar('z'))
        || c == QChar('_') || c.unicode() >= 128;
}

bool identifierPart(QChar c)
{
    return identifierStart(c) || (c >= QChar('0') && c <= QChar('9')) || c == QChar('$');
}

QString foldIdentifier(const QString &name)
{
    QString normalized;
    normalized.reserve(name.size());
    bool separator = false;
    const QString folded = name.toCaseFolded();
    for (const QChar c : folded) {
        if (c == QChar(0x00A0) || c == QChar('_') || trimCharacter(c)) {
            separator = true;
            continue;
        }
        if (separator && !normalized.isEmpty())
            normalized.push_back(QChar('_'));
        separator = false;
        normalized.push_back(c);
    }
    return normalized;
}

QString quoteIdentifier(const QString &name)
{
    QString quoted = QStringLiteral("\"");
    for (const QChar c : name) {
        if (c == QChar('\\') || c == QChar('"'))
            quoted.push_back(QChar('\\'));
        if (c == QChar('\n'))
            quoted += QStringLiteral("\\n");
        else
            quoted.push_back(c);
    }
    quoted.push_back(QChar('"'));
    return quoted;
}

} // namespace

QString trimDisplayName(const QString &name)
{
    int first = 0;
    while (first < name.size() && trimCharacter(name.at(first)))
        ++first;
    int last = name.size() - 1;
    while (last >= first && trimCharacter(name.at(last)))
        --last;
    return first > last ? QString {} : name.mid(first, last - first + 1);
}

QString normalizeIdentifier(const QString &name)
{
    const QString folded = foldIdentifier(name);
    QString encoded;
    encoded.reserve(folded.size());
    for (int index = 0; index < folded.size(); ++index) {
        const QChar c = folded[index];
        if (c == QChar('$')) {
            encoded += QStringLiteral("$$");
            continue;
        }
        const bool safe = c == QChar('_') || c.isLetter() || (index > 0 && c.isLetterOrNumber());
        if (safe) {
            encoded.push_back(c);
        } else {
            encoded.push_back(QChar('$'));
            encoded += QString::number(c.unicode(), 16).rightJustified(4, QChar('0'));
        }
    }
    if (!folded.isEmpty() && folded.front().isLetterOrNumber() && !folded.front().isLetter())
        encoded.prepend(QChar('v'));
    return encoded;
}

QString normalizeParsedIdentifier(const QString &name)
{
    return foldIdentifier(name);
}

bool isConfigurationIdentifier(const QString &nameKey)
{
    static const QSet<QString> names {
        QStringLiteral("time_step"), QStringLiteral("initial_time"), QStringLiteral("final_time"),
        QStringLiteral("saveper"), QStringLiteral("noise_seed"), QStringLiteral("noise_rng")
    };
    return names.contains(normalizeParsedIdentifier(nameKey));
}

bool isReservedIdentifier(const QString &nameKey)
{
    const QString normalized = normalizeParsedIdentifier(nameKey);
    return isConfigurationIdentifier(normalized) || findFunctionSignature(normalized) != nullptr;
}

QString quoteIdentifierIfNeeded(const QString &name)
{
    bool plain = !name.isEmpty() && identifierStart(name.front());
    for (const QChar c : name)
        plain = plain && identifierPart(c);
    return plain ? name : quoteIdentifier(name);
}

QString quoteUserIdentifierIfNeeded(const QString &name)
{
    bool plain = !name.isEmpty() && name.front().isLetter();
    for (const QChar c : name) {
        plain = plain && (c.isLetterOrNumber() || c == QChar(' ') || c == QChar('_')
            || c == QChar('\'') || c == QChar('$'));
    }
    return plain ? name : quoteIdentifier(name);
}

} // namespace qds::core
