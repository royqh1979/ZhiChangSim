#pragma once

#include <QString>
#include <QVector>

namespace qds::core {

struct FormulaSymbol {
    QString displayName;
    QString nameKey;
};

enum class FormulaConversionTarget {
    UserSource,
    MdlSource,
    ParsedSource
};

struct FormulaReferenceRename {
    QString oldNameKey;
    QString newNameKey;
    QString newDisplayName;
};

struct FormulaConversionResult {
    QString text;
    QVector<int> sourceOffsets;
    QString error;
    int errorPosition = -1;
};

QVector<FormulaSymbol> sortedFormulaSymbols(QVector<FormulaSymbol> symbols);
FormulaConversionResult convertFormulaSource(const QString &source, const QVector<FormulaSymbol> &symbols,
    FormulaConversionTarget target = FormulaConversionTarget::ParsedSource,
    const FormulaReferenceRename *rename = nullptr);

} // namespace qds::core
