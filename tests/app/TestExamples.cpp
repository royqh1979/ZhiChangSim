#include "ChartItem.h"
#include "DiagramScene.h"
#include "DocumentController.h"
#include "MainWindow.h"
#include "ModelParameterChoice.h"
#include "ModelParameterSlider.h"
#include "MonteCarloDialog.h"
#include "SliderGroupItem.h"
#include "SliderGroupWidget.h"

#include <QAction>
#include <QDir>
#include <QSpinBox>
#include <QtTest>

using namespace qds::core;

namespace {

QString examplePath(const QString &fileName)
{
    return QDir(QStringLiteral(QDS_EXAMPLES_DIR)).filePath(fileName);
}

void verifyCanvasDefinitions(MainWindow &window, bool secondView)
{
    auto *controller = window.findChild<DocumentController *>();
    auto *scene = window.findChild<DiagramScene *>();
    QVERIFY(controller && scene);
    int charts = 0;
    int sliders = 0;
    const auto projected = controller->document().view(controller->activeViewId()).projectedElements();
    for (const DocumentElement *element : projected) {
        QGraphicsItem *item = scene->item(element->id());
        if (element->kind() == ElementKind::Chart) {
            QVERIFY(dynamic_cast<ChartItem *>(item));
            ++charts;
        }
        if (element->kind() == ElementKind::SliderGroup) {
            QVERIFY(dynamic_cast<SliderGroupItem *>(item));
            ++sliders;
        }
    }
    QCOMPARE(charts, 1);
    QCOMPARE(sliders, 1);
    QCOMPARE(controller->document().views().size(), secondView ? 2 : 1);
}

class TestExamples : public QObject
{
    Q_OBJECT

private slots:
    void comprehensiveExamplesOpenInMainWindow();
};

void TestExamples::comprehensiveExamplesOpenInMainWindow()
{
    MainWindow teacup;
    QVERIFY(teacup.openFile(examplePath(QStringLiteral("teacup.qds"))));
    teacup.show();
    QApplication::processEvents();
    verifyCanvasDefinitions(teacup, false);

    MainWindow workforce;
    QVERIFY(workforce.openFile(examplePath(QStringLiteral("workforce-inventory.qds"))));
    workforce.show();
    QApplication::processEvents();
    verifyCanvasDefinitions(workforce, true);
    auto *controller = workforce.findChild<DocumentController *>();
    QVERIFY(controller);
    const ViewDefinition &view = controller->document().view(kDefaultViewId);
    QStringList layerNames;
    for (const LayerData &layer : view.layers())
        layerNames.push_back(layer.name);
    QVERIFY(layerNames.contains(QStringLiteral("Controls")));

    auto *monteCarloAction = workforce.findChild<QAction *>(QStringLiteral("monteCarloAction"));
    QVERIFY(monteCarloAction);
    monteCarloAction->trigger();
    auto *monteCarlo = workforce.findChild<MonteCarloDialog *>(QStringLiteral("monteCarloDialog"));
    QVERIFY(monteCarlo);
    auto *sampleCount = monteCarlo->findChild<QSpinBox *>(QStringLiteral("sampleCount"));
    QVERIFY(sampleCount);
    QCOMPARE(sampleCount->value(), 200);

    MainWindow lookup;
    QVERIFY(lookup.openFile(examplePath(QStringLiteral("lookup-demand.qds"))));
    lookup.show();
    QApplication::processEvents();
    verifyCanvasDefinitions(lookup, false);
    int choiceControls = 0;
    int numericControls = 0;
    for (QGraphicsItem *graphics : lookup.findChild<DiagramScene *>()->items()) {
        auto *panel = qobject_cast<SliderGroupItem *>(graphics->toGraphicsObject());
        if (!panel)
            continue;
        choiceControls += panel->widget()->findChildren<ModelParameterChoice *>().size();
        numericControls += panel->widget()->findChildren<ModelParameterSlider *>().size();
    }
    QCOMPARE(choiceControls, 1);
    QCOMPARE(numericControls, 1);
}

} // namespace

QObject *createTestExamples()
{
    return new TestExamples;
}

#include "TestExamples.moc"
