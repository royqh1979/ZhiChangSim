#include <core/formula/FormulaConversion.h>

#include <core/Identifier.h>
#include <core/formula/Function.h>

#include <QHash>
#include <QSet>

#include <algorithm>

namespace qds::core {
namespace {

bool identifierStart(QChar c)
{
    return (c >= QChar('A') && c <= QChar('Z')) || (c >= QChar('a') && c <= QChar('z'))
        || c == QChar('_') || c.unicode() >= 128;
}

bool identifierPart(QChar c)
{
    return identifierStart(c) || (c >= QChar('0') && c <= QChar('9')) || c == QChar('$');
}

bool nameSeparator(QChar c)
{
    return c == QChar('_') || c.isSpace();
}

QString decodeIdentifier(const QString &name)
{
    QString result;
    for (int index = 0; index < name.size(); ++index) {
        if (name[index] == QChar('\\') && index + 1 < name.size()) {
            const QChar escaped = name[++index];
            result.push_back(escaped == QChar('n') ? QChar('\n') : escaped);
        } else {
            result.push_back(name[index]);
        }
    }
    return result;
}

bool matchSymbolAt(const QString &text, int position, const QString &name, int &end, bool functionCall = false)
{
    int source = position;
    for (int index = 0; index < name.size();) {
        if (nameSeparator(name[index])) {
            while (index < name.size() && nameSeparator(name[index]))
                ++index;
            if (source >= text.size() || !nameSeparator(text[source]))
                return false;
            while (source < text.size() && nameSeparator(text[source]))
                ++source;
            continue;
        }
        if (source >= text.size() || text[source].toCaseFolded() != name[index].toCaseFolded())
            return false;
        ++source;
        ++index;
    }
    if (source < text.size() && identifierPart(text[source]))
        return false;
    if (functionCall) {
        int next = source;
        while (next < text.size() && text[next].isSpace())
            ++next;
        if (next >= text.size() || text[next] != QChar('('))
            return false;
    }
    end = source;
    return source > position;
}

QVector<FormulaSymbol> makeFunctionAliases()
{
    QVector<FormulaSymbol> result;
    QSet<QString> displayNames;
    for (const QString &displayName : builtinFunctionNames()) {
        const QString nameKey = builtinFunctionNameKey(displayName);
        if (nameKey != QStringLiteral("pulse") && !displayName.contains(QChar(' ')))
            continue;
        if (findFunctionSignature(nameKey) && !displayNames.contains(normalizeIdentifier(displayName))) {
            result.push_back({displayName, nameKey});
            displayNames.insert(normalizeIdentifier(displayName));
        }
    }
    const QVector<FormulaSymbol> additional {
        {QStringLiteral("TIME STEP"), QStringLiteral("time_step")},
        {QStringLiteral("INITIAL TIME"), QStringLiteral("initial_time")},
        {QStringLiteral("FINAL TIME"), QStringLiteral("final_time")},
        {QStringLiteral("DELAY N"), QStringLiteral("delayn")},
        {QStringLiteral("SMOOTH N"), QStringLiteral("smthn")}
    };
    for (const FormulaSymbol &symbol : additional) {
        if (!displayNames.contains(normalizeIdentifier(symbol.displayName)))
            result.push_back(symbol);
    }
    std::sort(result.begin(), result.end(), [](const FormulaSymbol &left, const FormulaSymbol &right) {
        return left.displayName.size() != right.displayName.size()
            ? left.displayName.size() > right.displayName.size() : left.nameKey < right.nameKey;
    });
    return result;
}

QString aliasFirstWord(const QString &name)
{
    int end = 0;
    while (end < name.size() && !nameSeparator(name[end]))
        ++end;
    return name.left(end).toCaseFolded();
}

QHash<QString, QVector<FormulaSymbol>> makeAliasIndex()
{
    QHash<QString, QVector<FormulaSymbol>> result;
    const QVector<FormulaSymbol> aliases = makeFunctionAliases();
    for (const FormulaSymbol &alias : aliases)
        result[aliasFirstWord(alias.displayName)].push_back(alias);
    return result;
}

const QHash<QString, QVector<FormulaSymbol>> &functionAliasIndex()
{
    static const QHash<QString, QVector<FormulaSymbol>> index = makeAliasIndex();
    return index;
}

void appendConverted(FormulaConversionResult &result, const QString &text, int sourceBegin, int sourceEnd)
{
    if (result.sourceOffsets.isEmpty())
        result.sourceOffsets.push_back(sourceBegin);
    result.text += text;
    for (int index = 1; index <= text.size(); ++index) {
        const int offset = text.isEmpty() ? sourceBegin
            : sourceBegin + (sourceEnd - sourceBegin) * index / text.size();
        result.sourceOffsets.push_back(offset);
    }
}

bool isUserTarget(FormulaConversionTarget target)
{
    return target != FormulaConversionTarget::ParsedSource;
}

QString replacementFor(const FormulaSymbol &symbol, FormulaConversionTarget target)
{
    if (target == FormulaConversionTarget::ParsedSource)
        return symbol.nameKey;
    if (target == FormulaConversionTarget::MdlSource && symbol.nameKey == QStringLiteral("pulse"))
        return QStringLiteral("VENSIM PULSE");
    return symbol.displayName;
}

} // namespace

QVector<FormulaSymbol> sortedFormulaSymbols(QVector<FormulaSymbol> symbols)
{
    std::sort(symbols.begin(), symbols.end(), [](const FormulaSymbol &left, const FormulaSymbol &right) {
        return left.displayName.size() != right.displayName.size()
            ? left.displayName.size() > right.displayName.size() : left.nameKey < right.nameKey;
    });
    return symbols;
}

FormulaConversionResult convertFormulaSource(const QString &source, const QVector<FormulaSymbol> &symbols,
    FormulaConversionTarget target, const FormulaReferenceRename *rename)
{
    FormulaConversionResult result;
    result.sourceOffsets.push_back(0);
    const QVector<FormulaSymbol> orderedSymbols = sortedFormulaSymbols(symbols);
    for (int index = 0; index < source.size();) {
        const QChar c = source[index];
        if (c == QChar('"')) {
            const int begin = index++;
            QString decoded;
            bool closed = false;
            while (index < source.size()) {
                if (source[index] == QChar('\\') && index + 1 < source.size()) {
                    decoded += source[index++];
                    decoded += source[index++];
                } else if (source[index++] == QChar('"')) {
                    closed = true;
                    break;
                } else {
                    decoded += source[index - 1];
                }
            }
            if (!closed) {
                result.error = QStringLiteral("Unterminated quoted identifier in equation");
                result.errorPosition = begin;
                return result;
            }
            const QString decodedName = decodeIdentifier(decoded);
            const FormulaSymbol *matched = nullptr;
            const QString normalized = normalizeIdentifier(decodedName);
            for (const FormulaSymbol &symbol : symbols) {
                if (symbol.nameKey == decodedName || symbol.nameKey == normalized
                    || normalizeIdentifier(symbol.displayName) == normalized) {
                    matched = &symbol;
                    break;
                }
            }
            const bool renamed = rename && ((matched && matched->nameKey == rename->oldNameKey)
                || normalized == rename->oldNameKey);
            const QString replacement = renamed && isUserTarget(target)
                ? quoteUserIdentifierIfNeeded(rename->newDisplayName) : renamed
                    ? quoteIdentifierIfNeeded(rename->newNameKey) : isUserTarget(target)
                        ? quoteUserIdentifierIfNeeded(matched ? matched->displayName : decodedName)
                        : quoteIdentifierIfNeeded(matched ? matched->nameKey : normalized);
            appendConverted(result, replacement, begin, index);
            continue;
        }
        if (c == QChar('\'')) {
            int previous = index - 1;
            while (previous >= 0 && source[previous].isSpace())
                --previous;
            const bool transpose = previous >= 0 && (identifierPart(source[previous])
                || source[previous] == QChar(')') || source[previous] == QChar(']')
                || source[previous] == QChar('\'') || source[previous] == QChar('"'));
            if (transpose) {
                appendConverted(result, QString(c), index, index + 1);
                ++index;
                continue;
            }
            const int begin = index++;
            while (index < source.size()) {
                if (source[index] == QChar('\\') && index + 1 < source.size())
                    index += 2;
                else if (source[index++] == QChar('\''))
                    break;
            }
            appendConverted(result, source.mid(begin, index - begin), begin, index);
            continue;
        }
        if (c == QChar(':')) {
            static const QHash<QString, QString> operators {
                {QStringLiteral(":and:"), QStringLiteral("AND")},
                {QStringLiteral(":or:"), QStringLiteral("OR")},
                {QStringLiteral(":not:"), QStringLiteral("NOT")}
            };
            bool replaced = false;
            for (auto it = operators.constBegin(); it != operators.constEnd(); ++it) {
                if (source.mid(index, it.key().size()).compare(it.key(), Qt::CaseInsensitive) == 0) {
                    appendConverted(result, it.value(), index, index + it.key().size());
                    index += it.key().size();
                    replaced = true;
                    break;
                }
            }
            if (replaced)
                continue;
        }
        if (identifierStart(c) && (index == 0 || !identifierPart(source[index - 1]))) {
            const FormulaSymbol *matchedSymbol = nullptr;
            const FormulaSymbol *matchedFunction = nullptr;
            int matchedEnd = index;
            for (const FormulaSymbol &symbol : orderedSymbols) {
                int end = index;
                if (matchSymbolAt(source, index, symbol.displayName, end) && end > matchedEnd) {
                    matchedSymbol = &symbol;
                    matchedEnd = end;
                }
            }
            int wordEnd = index;
            while (wordEnd < source.size() && !nameSeparator(source[wordEnd]) && identifierPart(source[wordEnd]))
                ++wordEnd;
            const auto &aliasIndex = functionAliasIndex();
            const auto foundAliases = aliasIndex.constFind(source.mid(index, wordEnd - index).toCaseFolded());
            static const QVector<FormulaSymbol> noAliases;
            const QVector<FormulaSymbol> &candidates = foundAliases == aliasIndex.constEnd() ? noAliases : foundAliases.value();
            for (const FormulaSymbol &function : candidates) {
                const FunctionSignature *signature = findFunctionSignature(function.nameKey);
                const bool needsCall = signature && (signature->minArguments != 0 || signature->maxArguments != 0);
                int end = index;
                if (matchSymbolAt(source, index, function.displayName, end, needsCall) && end > matchedEnd) {
                    matchedFunction = &function;
                    matchedSymbol = nullptr;
                    matchedEnd = end;
                }
            }
            if (matchedSymbol) {
                const FormulaSymbol &symbol = *matchedSymbol;
                const bool renamed = rename && symbol.nameKey == rename->oldNameKey;
                const QString replacement = renamed && isUserTarget(target)
                    ? quoteUserIdentifierIfNeeded(rename->newDisplayName) : renamed
                        ? quoteIdentifierIfNeeded(rename->newNameKey) : target == FormulaConversionTarget::ParsedSource
                            ? quoteIdentifierIfNeeded(symbol.nameKey) : quoteUserIdentifierIfNeeded(symbol.displayName);
                appendConverted(result, replacement, index, matchedEnd);
                index = matchedEnd;
                continue;
            }
            if (matchedFunction) {
                appendConverted(result, replacementFor(*matchedFunction, target), index, matchedEnd);
                index = matchedEnd;
                continue;
            }
        }
        appendConverted(result, QString(c), index, index + 1);
        ++index;
    }
    return result;
}

} // namespace qds::core
