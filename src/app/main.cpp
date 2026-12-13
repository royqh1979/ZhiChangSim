#include "AppVersion.h"
#include "MainWindow.h"
#include "Translation.h"

#include <QApplication>
#include <QCoreApplication>
#include <QIcon>

int main(int argc, char *argv[])
{
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    QApplication application(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("ZhiChangSim"));
    QCoreApplication::setApplicationName(QStringLiteral("ZhiChangSim"));
    QCoreApplication::setApplicationVersion(QStringLiteral(QDS_APPLICATION_VERSION));
    Q_INIT_RESOURCE(icons);
    Q_INIT_RESOURCE(i18n);
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/application.svg")));
    installApplicationTranslation(application);

    MainWindow window;
    if (argc > 1 && !window.openFile(QString::fromLocal8Bit(argv[1])))
        return 1;
    if (argc == 1)
        window.offerRecovery();
    window.show();

    return QApplication::exec();
}
