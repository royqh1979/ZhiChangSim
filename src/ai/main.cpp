#include "McpServer.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QTextStream>
#include <QThread>

class StdinReader final : public QThread
{
    Q_OBJECT

public:
    void run() override
    {
        QTextStream input(stdin);
        while (!isInterruptionRequested() && !input.atEnd()) {
            const QString line = input.readLine();
            if (!line.isNull() && !line.trimmed().isEmpty())
                emit lineRead(line.toUtf8());
        }
    }

signals:
    void lineRead(const QByteArray &line);
};

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({QStringLiteral("workspace-root"), QStringLiteral("Authorized workspace root."), QStringLiteral("path")});
    parser.process(application);
    const QString root = QFileInfo(parser.value(QStringLiteral("workspace-root"))).canonicalFilePath();
    if (root.isEmpty() || !QDir(root).exists()) {
        QTextStream(stderr) << "An existing --workspace-root is required.\n";
        return 2;
    }
    qds::ai::McpServer server(root);
    StdinReader reader;
    QObject::connect(&reader, &StdinReader::lineRead, &server, &qds::ai::McpServer::handleLine);
    QObject::connect(&reader, &QThread::finished, &application, &QCoreApplication::quit);
    reader.start();
    return application.exec();
}

#include "main.moc"
