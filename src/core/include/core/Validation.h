#pragma once

#include <core/Document.h>
#include <core/formula/Formula.h>

#include <QString>
#include <QVector>

namespace qds::core {

enum class IssueSeverity {
    Note,
    Warning,
    Error
};

struct ModelIssue {
    QString elementNameKey;
    IssueSeverity severity = IssueSeverity::Error;
    QString message;
    QString code;
    SourceSpan span;
    QString symbolName;
};

QVector<ModelIssue> validateDocument(const Document &document);

} // namespace qds::core
