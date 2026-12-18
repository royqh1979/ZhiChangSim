#pragma once

#include <QString>

class QUrl;

enum class DocumentationKind {
    UserGuide,
    ModelingReference
};

QString documentationFilePath(DocumentationKind kind, const QString &language);
QString documentationFilePath(DocumentationKind kind);
QUrl documentationUrl(DocumentationKind kind);
bool openDocumentation(DocumentationKind kind, QString *errorMessage = nullptr);
