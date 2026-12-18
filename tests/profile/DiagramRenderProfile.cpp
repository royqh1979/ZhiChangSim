#include <DiagramRenderer.h>

#include <io/DocumentFile.h>

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QTextStream>

int main(int argc, char **argv)
{
    QGuiApplication application(argc, argv);
    const int repetitions = application.arguments().value(1, QStringLiteral("20")).toInt();
    if (repetitions <= 0)
        return 2;
    qds::core::Document document;
    qds::io::Workspace workspace;
    QString error;
    if (!qds::io::DocumentFile::open(QStringLiteral(QDS_RENDER_EXAMPLE_PATH), document, workspace, &error)) {
        QTextStream(stderr) << error << '\n';
        return 3;
    }
    qds::render::DiagramRenderOptions options;
    options.scale = 1.0;
    QElapsedTimer timer;
    timer.start();
    qds::render::DiagramRenderResult rendered;
    for (int index = 0; index < repetitions; ++index)
        rendered = qds::render::renderDocument(document, options);
    const qint64 renderNs = timer.nsecsElapsed();
    if (rendered.image.isNull())
        return 4;
    QTemporaryDir temporary;
    const QString output = application.arguments().value(2);
    QString directory;
    if (!output.isEmpty()) {
        directory = output;
        if (!QDir().mkpath(directory))
            return 5;
    } else {
        if (!temporary.isValid())
            return 6;
        directory = temporary.path();
    }
    const QString png = QDir(directory).filePath(QStringLiteral("model-profile.png"));
    timer.restart();
    if (!qds::render::writeImage(rendered.image, png, QStringLiteral("png"), 90, &error))
        return 7;
    const qint64 pngNs = timer.nsecsElapsed();
    const QString jpeg = QDir(directory).filePath(QStringLiteral("model-profile.jpg"));
    timer.restart();
    if (!qds::render::writeImage(rendered.image, jpeg, QStringLiteral("jpeg"), 90, &error))
        return 8;
    const qint64 jpegNs = timer.nsecsElapsed();
    QTextStream out(stdout);
    out << "phase,count,total_ms,per_call_us,elements,routes,pixels,bytes\n";
    out << "render_model," << repetitions << ',' << renderNs / 1.0e6 << ',' << renderNs / 1000.0 / repetitions
        << ',' << rendered.elementCount << ',' << rendered.routeCount << ','
        << rendered.image.width() * rendered.image.height() << ",0\n";
    out << "encode_write_png,1," << pngNs / 1.0e6 << ',' << pngNs / 1000.0 << ','
        << rendered.elementCount << ',' << rendered.routeCount << ',' << rendered.image.width() * rendered.image.height()
        << ',' << QFileInfo(png).size() << '\n';
    out << "encode_write_jpeg,1," << jpegNs / 1.0e6 << ',' << jpegNs / 1000.0 << ','
        << rendered.elementCount << ',' << rendered.routeCount << ',' << rendered.image.width() * rendered.image.height()
        << ',' << QFileInfo(jpeg).size() << '\n';
    return 0;
}
