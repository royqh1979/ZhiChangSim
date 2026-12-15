#include "DefinitionEditorDialogs.h"
#include "DocumentController.h"
#include "EquationEditor.h"
#include "MainWindow.h"
#include "ModelPanel.h"
#include "SimulationController.h"

#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QListWidget>
#include <QTabWidget>
#include <QTextStream>
#include <QTreeWidget>

using namespace qds::core;

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling, true);
    QApplication application(argc, argv);
    Q_INIT_RESOURCE(icons);
    const int count = argc > 1 ? QString(argv[1]).toInt() : 100;
    if (count <= 0)
        return 2;
    QTextStream output(stdout);
    output << "operation,count,total_ms,per_operation_us,checksum\n";
    QElapsedTimer timer;

    DocumentController controller;
    const EntityId stock = controller.createVariable(ElementKind::Stock, QPointF());
    controller.renameElement(stock, "Stock");
    controller.setInitialEquation(stock, "10");
    quint64 checksum = 0;
    timer.start();
    for (int index = 0; index < count; ++index) {
        ModelElementEditorDialog dialog(&controller, stock);
        auto *tabs = dialog.findChild<QTabWidget *>(QStringLiteral("formulaTabs"));
        if (!tabs || tabs->count() != 3 || !tabs->isTabEnabled(1))
            return 3;
        checksum += tabs->count();
    }
    qint64 elapsed = timer.nsecsElapsed();
    output << "boundary_editor_construct," << count << ',' << elapsed / 1e6 << ','
           << elapsed / 1000.0 / count << ',' << checksum << '\n';

    ConditionalAssertionData assertion;
    assertion.displayName = "Profile assertion";
    assertion.precondition = "TIME >= 0";
    assertion.consequences = {QStringLiteral("Stock >= 0"), QStringLiteral("Stock < 100")};
    if (!controller.defineAssertion(assertion))
        return 4;
    checksum = 0;
    timer.restart();
    for (int index = 0; index < count; ++index) {
        AssertionEditorDialog dialog(&controller, QStringLiteral("profile_assertion"));
        auto *consequences = dialog.findChild<QListWidget *>(QStringLiteral("assertionConsequences"));
        if (!consequences || consequences->count() != 2)
            return 5;
        checksum += consequences->count();
    }
    elapsed = timer.nsecsElapsed();
    output << "assertion_editor_construct," << count << ',' << elapsed / 1e6 << ','
           << elapsed / 1000.0 / count << ',' << checksum << '\n';

    for (int index = 1; index < count; ++index) {
        ConditionalAssertionData entry = assertion;
        entry.displayName = QStringLiteral("Profile assertion %1").arg(index);
        if (!controller.defineAssertion(entry))
            return 6;
    }
    ModelPanel panel(&controller);
    checksum = 0;
    timer.restart();
    for (int index = 0; index < count; ++index) {
        panel.refresh();
        auto *tree = panel.findChild<QTreeWidget *>(QStringLiteral("modelTree"));
        if (!tree || tree->topLevelItemCount() != 7 || tree->topLevelItem(6)->childCount() != count)
            return 7;
        checksum += tree->topLevelItem(6)->childCount();
    }
    elapsed = timer.nsecsElapsed();
    output << "assertion_model_panel_refresh," << count << ',' << elapsed / 1e6 << ','
           << elapsed / 1000.0 / count << ',' << checksum << '\n';

    MainWindow window;
    auto *action = window.findChild<QAction *>(QStringLiteral("assertionCheckingAction"));
    auto *windowController = window.findChild<DocumentController *>();
    if (!action || !windowController)
        return 8;
    const quint64 simulationRevision = windowController->simulationRevision();
    const quint64 compilationRevision = windowController->compilationRevision();
    checksum = 0;
    timer.restart();
    for (int index = 0; index < count; ++index) {
        action->setChecked(index % 2 == 0);
        checksum += action->isChecked() ? 1 : 0;
    }
    elapsed = timer.nsecsElapsed();
    if (windowController->simulationRevision() != simulationRevision
        || windowController->compilationRevision() != compilationRevision) {
        return 9;
    }
    output << "assertion_action_toggle," << count << ',' << elapsed / 1e6 << ','
           << elapsed / 1000.0 / count << ',' << checksum << '\n';
    return 0;
}
