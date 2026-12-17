#include <DocumentEditor.h>

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace qds::core;

namespace {

QString xml(const DocumentEditor &editor)
{
    QString error;
    const QByteArray data = qds::io::DocumentFile::toXml(editor.document(), editor.workspace(), &error);
    if (data.isEmpty())
        qWarning() << error;
    return QString::fromUtf8(data);
}

void buildModel(DocumentEditor &editor)
{
    const EntityId stock = editor.createVariable(ElementKind::Stock, {20.0, 40.0});
    QVERIFY(stock != 0);
    QVERIFY(editor.renameElement(stock, QStringLiteral("Inventory")));
    editor.setInitialEquation(stock, QStringLiteral("10"));
    const EntityId rate = editor.createVariable(ElementKind::Variable, {260.0, 40.0});
    QVERIFY(rate != 0);
    QVERIFY(editor.renameElement(rate, QStringLiteral("Rate")));
    editor.setEquation(rate, QStringLiteral("2"));
    QVERIFY(editor.setModelParameter(rate, true));
    editor.setUnit(stock, QStringLiteral("Widget"));
}

class TestDocumentEditor : public QObject
{
    Q_OBJECT

private slots:
    void historyOptionPreservesEditing();
    void documentRecordsAndRevision();
    void dirtyFilesAndSignals();
    void fullObjectPut();
};

void TestDocumentEditor::historyOptionPreservesEditing()
{
    DocumentEditor enabled(DocumentEditorOptions {true});
    DocumentEditor disabled(DocumentEditorOptions {false});
    buildModel(enabled);
    buildModel(disabled);
    QCOMPARE(xml(disabled), xml(enabled));
    QCOMPARE(disabled.definitionRevision(), enabled.definitionRevision());
    QCOMPARE(disabled.planRevision(), enabled.planRevision());
    QVERIFY(enabled.undoStack().count() > 0);
    QCOMPARE(disabled.undoStack().count(), 0);
    QVERIFY(!disabled.canUndo());
    QVERIFY(disabled.isDirty());
    const QString before = xml(disabled);
    disabled.undoStack().undo();
    QCOMPARE(xml(disabled), before);
    const quint64 definition = enabled.definitionRevision();
    const quint64 plan = enabled.planRevision();
    enabled.undoStack().undo();
    QVERIFY(enabled.definitionRevision() > definition);
    QVERIFY(enabled.planRevision() > plan);
    enabled.undoStack().redo();
    QCOMPARE(xml(enabled), before);
}

void TestDocumentEditor::documentRecordsAndRevision()
{
    DocumentEditor editor;
    buildModel(editor);
    MacroDefinitionData macro;
    macro.displayName = QStringLiteral("Double");
    macro.parameters.push_back({QStringLiteral("value"), QString()});
    macro.equations.push_back({QStringLiteral("Double"), QStringLiteral("value * 2")});
    QVERIFY(editor.defineMacro(macro));
    ConditionalAssertionData assertion;
    assertion.displayName = QStringLiteral("Nonnegative inventory");
    assertion.consequences = {QStringLiteral("Inventory >= 0")};
    QVERIFY(editor.defineAssertion(assertion));
    const SimulationSettings settings(0.0, 5.0, 0.25, 0.25);
    QVERIFY(editor.setSimulationSettings(settings));
    const InteractiveSimulationSettings interactive(16);
    QVERIFY(editor.setInteractiveSimulationSettings(interactive));
    MonteCarloSettings monteCarlo = editor.document().monteCarloSettings();
    monteCarlo.sampleCount = 20;
    QVERIFY(editor.setMonteCarloSettings(monteCarlo));
    const QString complete = xml(editor);
    const int commands = editor.undoStack().count();
    for (int index = 0; index < commands; ++index)
        editor.undoStack().undo();
    QVERIFY(editor.document().macros().empty());
    QVERIFY(editor.document().assertions().empty());
    for (int index = 0; index < commands; ++index)
        editor.undoStack().redo();
    QCOMPARE(xml(editor), complete);
}

void TestDocumentEditor::dirtyFilesAndSignals()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    DocumentEditor editor;
    QSignalSpy dirtySpy(&editor, &DocumentEditor::dirtyChanged);
    QSignalSpy historySpy(&editor, &DocumentEditor::canUndoChanged);
    buildModel(editor);
    QVERIFY(editor.isDirty());
    QVERIFY(dirtySpy.count() > 0);
    QVERIFY(historySpy.count() > 0);
    const QString path = directory.filePath(QStringLiteral("model.qds"));
    QString error;
    QVERIFY2(editor.save(path, &error), qPrintable(error));
    QVERIFY(!editor.isDirty());
    QCOMPARE(editor.nativePath(), QFileInfo(path).absoluteFilePath());
    QVERIFY(!editor.sourceToken().isEmpty());
    const EntityId stock = editor.document().findByName(QStringLiteral("Inventory"))->id();
    QVERIFY(editor.renameElement(stock, QStringLiteral("Stock renamed")));
    QVERIFY(editor.isDirty());
    editor.undoStack().undo();
    QVERIFY(!editor.isDirty());
    editor.undoStack().redo();
    QVERIFY(editor.isDirty());
    QVERIFY(editor.save(path, &error));
    QVERIFY(editor.renameElement(stock, QStringLiteral("External conflict")));
    QVERIFY(editor.isDirty());

    QFile external(path);
    QVERIFY(external.open(QIODevice::WriteOnly | QIODevice::Truncate));
    external.write("external change");
    external.close();
    QVERIFY(!editor.save(path, &error));
    QVERIFY(editor.isDirty());
    QVERIFY(editor.save(path, &error, true));

    QVERIFY(editor.load(path, &error));
    QVERIFY(!editor.isDirty());
    QCOMPARE(editor.undoStack().count(), 0);
    const bool dirty = editor.isDirty();
    const QString exported = directory.filePath(QStringLiteral("model.xmile"));
    editor.exportXmile(exported, editor.activeViewId(), &error);
    QCOMPARE(editor.isDirty(), dirty);

    const QString mdl = directory.filePath(QStringLiteral("imported.mdl"));
    QFile input(mdl);
    QVERIFY(input.open(QIODevice::WriteOnly));
    input.write("x = 1 ~~|\nFINAL TIME = 1 ~~|\nINITIAL TIME = 0 ~~|\nTIME STEP = 1 ~~|\nSAVEPER = 1 ~~|\n");
    input.close();
    QVERIFY2(editor.importDocument(mdl, &error), qPrintable(error));
    QVERIFY(editor.isDirty());
    QVERIFY(editor.nativePath().isEmpty());
    editor.createBlank();
    QVERIFY(!editor.isDirty());
    QCOMPARE(editor.undoStack().count(), 0);
}

void TestDocumentEditor::fullObjectPut()
{
    DocumentEditor editor(DocumentEditorOptions {false});
    ElementSnapshot data;
    data.kind = ElementKind::Variable;
    data.displayName = QStringLiteral("Demand");
    data.equation = QStringLiteral("100");
    data.modelParameter = true;
    data.parameterRange = SimulationRange {0.0, 1000.0, 1.0};
    ElementViewSnapshot projection;
    projection.viewId = kDefaultViewId;
    projection.projection.layerId = kDefaultLayerId;
    projection.projection.position = {80.0, 60.0};
    const EntityId id = editor.putElement(data, {projection});
    QVERIFY(id != 0);
    ElementSnapshot updated = *editor.document().capture(id);
    updated.equation = QStringLiteral("200");
    QVERIFY(editor.putElement(updated));
    QCOMPARE(editor.document().find(id)->kind(), ElementKind::Variable);
    QCOMPARE(static_cast<const ModelElement *>(editor.document().find(id))->equation(), QStringLiteral("200"));
}

} // namespace

QTEST_GUILESS_MAIN(TestDocumentEditor)
#include "TestDocumentEditor.moc"
