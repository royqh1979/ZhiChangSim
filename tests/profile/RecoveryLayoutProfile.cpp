#include "DiagramView.h"
#include "MainWindow.h"
#include <io/DocumentFile.h>

#include <QApplication>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QLineF>
#include <QTemporaryDir>
#include <QTextStream>

using namespace qds::core;

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling);
    QApplication application(argc, argv);
    const int iterations = argc > 1 ? qMax(1, QString::fromLocal8Bit(argv[1]).toInt()) : 100;
    QTemporaryDir directory;
    if (!directory.isValid())
        return 2;
    Document document;
    document.createVariable(ElementKind::Stock, {123.5, 456.25});
    qds::io::Workspace workspace;
    workspace.hasViewport = true;
    workspace.zoom = 0.66;
    workspace.center = {123.5, 456.25};
    workspace.hasScrollValues = true;
    workspace.scrollX = 10000;
    workspace.scrollY = 10000;
    const QString path = directory.filePath(QStringLiteral("workspace.qds"));
    QString error;
    if (!qds::io::DocumentFile::save(path, document, workspace, &error))
        return 3;

    MainWindow window;
    window.show();
    auto *view = window.findChild<DiagramView *>();
    auto *results = window.findChild<QDockWidget *>(QStringLiteral("resultsDock"));
    if (!view || !results)
        return 4;
    results->show();
    double worstCenterError = 0.0;
    bool resultsStayedVisible = true;
    QElapsedTimer timer;
    timer.start();
    for (int index = 0; index < iterations; ++index) {
        if (!window.openFile(path))
            return 5;
        const QPointF center = view->mapToScene(view->viewport()->rect().center());
        worstCenterError = qMax(worstCenterError, QLineF(center, QPointF(123.5, 456.25)).length());
        resultsStayedVisible = resultsStayedVisible && results->isVisible();
    }
    const qint64 elapsed = timer.nsecsElapsed();
    QTextStream output(stdout);
    output << "operation,count,total_ms,per_operation_us,worst_center_error,results_visible\n";
    output << "open_and_restore_layout," << iterations << ',' << QString::number(elapsed / 1e6, 'f', 3) << ','
           << QString::number(elapsed / 1000.0 / iterations, 'f', 3) << ','
           << QString::number(worstCenterError, 'f', 3) << ',' << resultsStayedVisible << '\n';
    return worstCenterError < 4.0 && resultsStayedVisible ? 0 : 6;
}
