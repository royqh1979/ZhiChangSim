#include "Documentation.h"

#include "Translation.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QObject>
#include <QUrl>

namespace {

QString documentationRoot()
{
    const QString override = qEnvironmentVariable("QDS_DOCUMENTATION_ROOT");
    return override.isEmpty() ? QCoreApplication::applicationDirPath() + QStringLiteral("/docs") : override;
}

QString documentationLanguageDirectory(const QString &language)
{
    return language == QStringLiteral("zh_CN") ? QStringLiteral("zh-CN") : QStringLiteral("en");
}

QString documentationFileName(DocumentationKind kind)
{
    return kind == DocumentationKind::UserGuide ? QStringLiteral("user-guide.html")
        : QStringLiteral("modeling-reference.html");
}

} // namespace

QString documentationFilePath(DocumentationKind kind, const QString &language)
{
    return QDir(documentationRoot()).filePath(documentationLanguageDirectory(language)
        + QLatin1Char('/') + documentationFileName(kind));
}

QString documentationFilePath(DocumentationKind kind)
{
    return documentationFilePath(kind, activeApplicationLanguage());
}

QUrl documentationUrl(DocumentationKind kind)
{
    return QUrl::fromLocalFile(documentationFilePath(kind));
}

bool openDocumentation(DocumentationKind kind, QString *errorMessage)
{
    const QString path = documentationFilePath(kind);
    if (!QFileInfo(path).isFile()) {
        if (errorMessage) {
            *errorMessage = QObject::tr("The documentation file could not be found:\n%1").arg(path);
        }
        return false;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
        if (errorMessage) {
            *errorMessage = QObject::tr("The documentation could not be opened in the default browser.");
        }
        return false;
    }
    return true;
}
