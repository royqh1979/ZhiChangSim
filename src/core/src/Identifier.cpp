#include <core/Identifier.h>
#include <core/formula/Function.h>

#include <QString>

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
    QString normalized;
    normalized.reserve(name.size());
    bool separator = false;
    for (int index = 0; index < name.size(); ++index) {
        const QChar c = name.at(index);
        if (c == QChar(0x00A0) || c == QChar('_') || trimCharacter(c)) {
            separator = true;
            continue;
        }
        if (separator && !normalized.isEmpty())
            normalized.push_back(QChar('_'));
        separator = false;
        if (c >= QChar('A') && c <= QChar('Z'))
            normalized.push_back(QChar(c.unicode() - QChar('A').unicode() + QChar('a').unicode()));
        else
            normalized.push_back(c);
    }
    return normalized;
}

bool isReservedIdentifier(const QString &nameKey)
{
    return findFunctionSignature(normalizeIdentifier(nameKey)) != nullptr;
}

QString quoteIdentifierIfNeeded(const QString &name)
{
    bool plain = !name.isEmpty() && identifierStart(name.front());
    for (const QChar c : name)
        plain = plain && identifierPart(c);
    if (plain)
        return name;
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

} // namespace qds::core
