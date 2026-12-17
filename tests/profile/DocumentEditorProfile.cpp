#include <DocumentEditor.h>

#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QTextStream>

using namespace qds::core;

namespace {

QByteArray checksum(DocumentEditor &editor)
{
    QString error;
    return QCryptographicHash::hash(qds::io::DocumentFile::toXml(editor.document(), editor.workspace(), &error),
        QCryptographicHash::Sha256);
}

void edit(DocumentEditor &editor, int index)
{
    const EntityId id = editor.createVariable(ElementKind::Variable,
        {static_cast<double>(index % 20) * 180.0, static_cast<double>(index / 20) * 100.0});
    editor.renameElement(id, QStringLiteral("Rate %1").arg(index));
    editor.setEquation(id, QString::number(index + 1));
    editor.setModelParameter(id, true);
    editor.setModelParameterValue(id, index + 2.0);
}

} // namespace

int main(int argc, char **argv)
{
    const int repetitions = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 100;
    if (repetitions <= 0)
        return 2;
    QTextStream out(stdout);
    out << "operation,undo_enabled,count,total_ms,per_operation_us,commands,revision_delta,checksum\n";
    for (const bool undoEnabled : {true, false}) {
        DocumentEditor editor(DocumentEditorOptions {undoEnabled});
        const quint64 initialDefinition = editor.definitionRevision();
        QElapsedTimer timer;
        timer.start();
        for (int index = 0; index < repetitions; ++index)
            edit(editor, index);
        const qint64 editNs = timer.nsecsElapsed();
        const QByteArray hash = checksum(editor);
        out << "edit_five_operations," << undoEnabled << ',' << repetitions << ',' << editNs / 1.0e6 << ','
            << editNs / 1000.0 / repetitions << ',' << editor.undoStack().count() << ','
            << editor.definitionRevision() - initialDefinition << ',' << hash.toHex() << '\n';
        if (undoEnabled) {
            timer.restart();
            for (int index = 0; index < repetitions; ++index) {
                editor.undoStack().undo();
                editor.undoStack().redo();
            }
            const qint64 historyNs = timer.nsecsElapsed();
            out << "undo_redo_last," << undoEnabled << ',' << repetitions << ',' << historyNs / 1.0e6 << ','
                << historyNs / 1000.0 / repetitions << ',' << editor.undoStack().count() << ','
                << editor.definitionRevision() - initialDefinition << ',' << checksum(editor).toHex() << '\n';
            if (checksum(editor) != hash)
                return 3;
        } else if (editor.undoStack().count() != 0 || editor.canUndo()) {
            return 4;
        }
    }

    QTemporaryDir directory;
    if (!directory.isValid())
        return 5;
    const QString path = directory.filePath(QStringLiteral("profile.qds"));
    DocumentEditor editor(DocumentEditorOptions {false});
    edit(editor, 1);
    QElapsedTimer timer;
    timer.start();
    for (int index = 0; index < repetitions; ++index) {
        QString error;
        if (!editor.save(path, &error, true)) {
            QTextStream(stderr) << error << '\n';
            return 6;
        }
    }
    const qint64 saveNs = timer.nsecsElapsed();
    out << "native_save,0," << repetitions << ',' << saveNs / 1.0e6 << ','
        << saveNs / 1000.0 / repetitions << ",0,0," << checksum(editor).toHex() << '\n';
    timer.restart();
    for (int index = 0; index < repetitions; ++index) {
        DocumentEditor loaded(DocumentEditorOptions {false});
        QString error;
        if (!loaded.load(path, &error)) {
            QTextStream(stderr) << error << '\n';
            return 7;
        }
        if (loaded.isDirty() || loaded.undoStack().count() != 0)
            return 8;
    }
    const qint64 loadNs = timer.nsecsElapsed();
    out << "native_load,0," << repetitions << ',' << loadNs / 1.0e6 << ','
        << loadNs / 1000.0 / repetitions << ",0,0," << checksum(editor).toHex() << '\n';
    return 0;
}
