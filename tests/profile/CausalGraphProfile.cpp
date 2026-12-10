#include "CausalAnalysisDialog.h"
#include "DocumentController.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QSpinBox>
#include <QTextStream>

using namespace qds::core;

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling);
    QApplication application(argc, argv);
    const int iterations = argc > 1 ? qMax(1, QString::fromLocal8Bit(argv[1]).toInt()) : 20;
    Document document;
    for (int index = 0; index < 500; ++index) {
        const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.setEquation(id, index == 0 ? QStringLiteral("1") : QStringLiteral("Variable%1").arg(index));
    }
    DocumentController controller;
    controller.replaceDocument(std::move(document));
    CausalAnalysisDialog dialog(&controller, CausalAnalysisDialog::Mode::Causes, 301);
    auto *depth = dialog.findChild<QSpinBox *>(QStringLiteral("causesDepth"));
    if (!depth)
        return 2;

    QElapsedTimer timer;
    timer.start();
    for (int index = 0; index < iterations; ++index)
        depth->setValue(index % 2 == 0 ? 5 : 4);
    const qint64 layoutTime = timer.nsecsElapsed();
    const QImage image = dialog.graphImage();
    timer.start();
    for (int index = 0; index < iterations; ++index)
        dialog.copyGraph();
    const qint64 renderTime = timer.nsecsElapsed();

    QTextStream output(stdout);
    output << "operation,count,total_ms,per_operation_us,image_width,image_height\n";
    output << "graph_relayout," << iterations << ',' << QString::number(layoutTime / 1e6, 'f', 3) << ','
           << QString::number(layoutTime / 1000.0 / iterations, 'f', 3) << ",0,0\n";
    output << "graph_png_render," << iterations << ',' << QString::number(renderTime / 1e6, 'f', 3) << ','
           << QString::number(renderTime / 1000.0 / iterations, 'f', 3) << ','
           << image.width() << ',' << image.height() << '\n';
    return image.width() > 0 && image.height() > 0 ? 0 : 3;
}
