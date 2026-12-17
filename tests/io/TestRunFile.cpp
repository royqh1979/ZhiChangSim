#include <io/RunFile.h>
#include "ZipContainer.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace qds::core;

namespace {

SimulationRun sampleRun(const QString &name = QStringLiteral("Baseline"))
{
    SimulationRunData data;
    data.name = name;
    data.modelDefinitionRevision = 9;
    data.status = SimulationRunStatus::Completed;
    data.settings = {-1.0, 2.0, 0.5, 0.5, IntegrationMethod::RungeKutta4, QStringLiteral("Month"), true};
    data.times = {-1.0, 0.0, 2.0};
    data.endTime = 2.0;
    data.causes = {{QStringLiteral("rate,\"odd\""), {QStringLiteral("input")}}};
    data.literalValues = {{QStringLiteral("rate,\"odd\""), 0.25}};
    data.lookupChoices = {{QStringLiteral("Demand Curve"), QStringLiteral("demand_curve"),
        QStringLiteral("high"), QStringLiteral("High")}};
    data.interactiveEditLog = {
        {1, QStringLiteral("rate,\"odd\""), 0.25, 0.5, false, false},
        {2, QStringLiteral("rate,\"odd\""), 0.5, 0.5, false, true},
        {3, QStringLiteral("rate,\"odd\""), 0.5, 0.5, true, false}
    };
    data.issues = {{QStringLiteral("input"), IssueSeverity::Warning, QStringLiteral("Test warning"),
        QStringLiteral("test-warning"), {1, 3}, QStringLiteral("Input")}};
    SimulationRunVariableData scalar;
    scalar.displayName = QStringLiteral("Rate, \"odd\"");
    scalar.nameKey = QStringLiteral("rate,\"odd\"");
    scalar.unit = QStringLiteral("unit");
    scalar.kind = ElementKind::Flow;
    scalar.inputKind = ScalarLiteralTargetKind::ConstantFlow;
    scalar.scalar = {1.0, missingValue(), 3.0};
    SimulationRunVariableData array;
    array.displayName = QStringLiteral("Array");
    array.nameKey = QStringLiteral("array");
    array.array = true;
    array.arrayValues = {
        ArrayValue({QStringLiteral("N,orth"), QStringLiteral("M\"x")}, {2, 1}, {1.0, 2.0}),
        ArrayValue({QStringLiteral("N,orth"), QStringLiteral("M\"x")}, {2, 1}, {3.0, missingValue()}),
        ArrayValue({QStringLiteral("N,orth"), QStringLiteral("M\"x")}, {2, 1}, {5.0, 6.0})};
    data.variables = {scalar, array};
    const auto run = SimulationRun::fromData(std::move(data));
    return *run;
}

}

class TestRunFile : public QObject
{
    Q_OBJECT

private slots:
    void completeRoundTrip();
    void fileNamesAndScan();
    void invalidFiles();
};

void TestRunFile::completeRoundTrip()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const SimulationRun original = sampleRun();
    const QString path = directory.filePath(qds::io::RunFile::encodedFileName(original.name()));
    QString error;
    QVERIFY2(qds::io::RunFile::write(path, original, &error), qPrintable(error));
    const QString nestedPath = directory.filePath(QStringLiteral("nested/Nested.qdsrun"));
    QVERIFY2(qds::io::RunFile::write(nestedPath, original, &error), qPrintable(error));
    QVERIFY(QFileInfo::exists(nestedPath));
    QFile archive(path);
    QVERIFY(archive.open(QIODevice::ReadOnly));
    const QByteArray bytes = archive.readAll();
    QVERIFY(bytes.startsWith("PK"));
    QVERIFY(bytes.contains("metadata.xml"));
    QVERIFY(bytes.contains("series.csv"));
    archive.close();
    QHash<QString, QByteArray> zipEntries;
    QVERIFY(qds::io::detail::readZipEntries(bytes,
        {QStringLiteral("metadata.xml"), QStringLiteral("series.csv")}, true, zipEntries, &error));
    const QString writtenMetadata = QString::fromUtf8(zipEntries.value(QStringLiteral("metadata.xml")));
    QVERIFY(!writtenMetadata.contains(QStringLiteral("sequence=")));
    QVERIFY(writtenMetadata.contains(QStringLiteral("<lookup-choices>")));
    QVERIFY(writtenMetadata.contains(QStringLiteral("lookup=\"demand_curve\"")));
    QVERIFY(writtenMetadata.contains(QStringLiteral("key=\"high\"")));

    const auto loaded = qds::io::RunFile::read(path, &error);
    QVERIFY2(loaded, qPrintable(error));
    QCOMPARE(loaded->id(), RunId(0));
    QCOMPARE(loaded->name(), original.name());
    QCOMPARE(loaded->modelDefinitionRevision(), original.modelDefinitionRevision());
    QCOMPARE(loaded->status(), original.status());
    QCOMPARE(loaded->settings(), original.settings());
    QCOMPARE(loaded->times(), original.times());
    QCOMPARE(loaded->variables().size(), 2);
    QCOMPARE(loaded->variables()[0].displayName(), QStringLiteral("Rate, \"odd\""));
    QCOMPARE(loaded->variables()[0].nameKey(), QStringLiteral("rate,\"odd\""));
    QCOMPARE(loaded->variables()[0].kind(), ElementKind::Flow);
    QVERIFY(loaded->variables()[0].inputKind());
    QCOMPARE(loaded->series(QStringLiteral("rate,\"odd\"")), original.series(QStringLiteral("rate,\"odd\"")));
    QCOMPARE(loaded->arraySeries(QStringLiteral("array")), original.arraySeries(QStringLiteral("array")));
    QVERIFY(loaded->isArraySeries(QStringLiteral("array")));
    QCOMPARE(loaded->causes(QStringLiteral("rate,\"odd\"")), (QVector<QString> {QStringLiteral("input")}));
    QCOMPARE(loaded->literalValue(QStringLiteral("rate,\"odd\"")), std::optional<double>(0.25));
    QCOMPARE(loaded->lookupChoices(), original.lookupChoices());
    const auto choice = loaded->lookupChoice(QStringLiteral("demand_curve"));
    QVERIFY(choice);
    QCOMPARE(choice->lookupDisplayName, QStringLiteral("Demand Curve"));
    QCOMPARE(choice->choiceKey, QStringLiteral("high"));
    QCOMPARE(choice->choiceDisplayName, QStringLiteral("High"));
    QCOMPARE(loaded->interactiveEditLog().size(), 3);
    QCOMPARE(loaded->interactiveEditLog().front().stepIndex, quint64(1));
    QCOMPARE(loaded->interactiveEditLog().front().newValue, 0.5);
    QVERIFY(!loaded->interactiveEditLog().at(0).newHeld);
    QVERIFY(loaded->interactiveEditLog().at(1).newHeld);
    QVERIFY(loaded->interactiveEditLog().at(2).previousHeld);
    QVERIFY(!loaded->interactiveEditLog().at(2).newHeld);
    QCOMPARE(loaded->issues().size(), 1);
    QCOMPARE(loaded->issues().front().message, QStringLiteral("Test warning"));
    QCOMPARE(loaded->issues().front().span.begin, 1);
    QCOMPARE(loaded->issues().front().span.end, 3);
    QCOMPARE(loaded->endTime(), std::optional<double>(2.0));

    SimulationRunData emptyData;
    emptyData.name = QStringLiteral("Empty");
    emptyData.status = SimulationRunStatus::Completed;
    SimulationRunVariableData emptyArray;
    emptyArray.nameKey = QStringLiteral("empty_array");
    emptyArray.array = true;
    emptyData.variables = {emptyArray};
    const auto empty = SimulationRun::fromData(emptyData);
    QVERIFY(empty);
    const QString emptyPath = directory.filePath(qds::io::RunFile::encodedFileName(QStringLiteral("Empty")));
    QVERIFY(qds::io::RunFile::write(emptyPath, *empty, &error));
    const auto emptyLoaded = qds::io::RunFile::read(emptyPath, &error);
    QVERIFY2(emptyLoaded, qPrintable(error));
    QVERIFY(emptyLoaded->isArraySeries(QStringLiteral("empty_array")));
    QVERIFY(emptyLoaded->lookupChoices().isEmpty());

    Document document;
    QVERIFY(document.defineDimension(QStringLiteral("N"), 2));
    const EntityId simulated = document.createVariable(kDefaultViewId, ElementKind::Variable);
    QVERIFY(document.setDimensions(simulated, {QStringLiteral("N")}));
    QVERIFY(document.setEquation(simulated, QStringLiteral("1")));
    QVERIFY(document.setSimulationSettings({0.0, 1.0, 1.0, 1.0}));
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    const SimulationRun simulatedRun = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(simulatedRun.status(), SimulationRunStatus::Completed);
    const QString simulatedPath = directory.filePath(qds::io::RunFile::encodedFileName(QStringLiteral("Simulated")));
    QVERIFY(qds::io::RunFile::write(simulatedPath, simulatedRun, &error));
    const auto simulatedLoaded = qds::io::RunFile::read(simulatedPath, &error);
    QVERIFY2(simulatedLoaded, qPrintable(error));
    const auto *simulatedElement = dynamic_cast<const ModelElement *>(document.find(simulated));
    QVERIFY(simulatedLoaded->isArraySeries(simulatedElement->nameKey()));
    QCOMPARE(simulatedLoaded->arraySeries(simulatedElement->nameKey()),
        simulatedRun.arraySeries(simulatedElement->nameKey()));
}

void TestRunFile::fileNamesAndScan()
{
    const QStringList names {QStringLiteral("Baseline"), QStringLiteral("a/b"), QStringLiteral("a\\b"),
        QStringLiteral("\u4E2D\u6587 Run"), QStringLiteral("CON"), QStringLiteral("trailing. ")};
    QSet<QString> encoded;
    for (const QString &name : names) {
        const QString fileName = qds::io::RunFile::encodedFileName(name);
        QVERIFY(!fileName.isEmpty());
        QVERIFY(!encoded.contains(fileName));
        encoded.insert(fileName);
        QCOMPARE(qds::io::RunFile::decodedRunName(fileName), std::optional<QString>(name.trimmed()));
    }
    QVERIFY(qds::io::RunFile::encodedFileName(QStringLiteral("a/b"))
        != qds::io::RunFile::encodedFileName(QStringLiteral("a\\b")));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString first = directory.filePath(qds::io::RunFile::encodedFileName(QStringLiteral("First")));
    const QString second = directory.filePath(qds::io::RunFile::encodedFileName(QStringLiteral("Second")));
    QString error;
    QVERIFY(qds::io::RunFile::write(first, sampleRun(QStringLiteral("First")), &error));
    QVERIFY(qds::io::RunFile::write(second, sampleRun(QStringLiteral("Second")), &error));
    QFile unrelated(directory.filePath(QStringLiteral("ignored.csv")));
    QVERIFY(unrelated.open(QIODevice::WriteOnly));
    unrelated.write("Time,value\n");
    unrelated.close();
    const QByteArray firstHash = qds::io::RunFile::scan(directory.path(), &error)[0].contentHash;
    const auto entries = qds::io::RunFile::scan(directory.path(), &error);
    QVERIFY(error.isEmpty());
    QCOMPARE(entries.size(), 2);
    QCOMPARE(entries[0].suggestedName, QStringLiteral("First"));
    QCOMPARE(entries[1].suggestedName, QStringLiteral("Second"));
    QVERIFY(!entries[0].contentHash.isEmpty());
    QVERIFY(qds::io::RunFile::write(first, sampleRun(QStringLiteral("First")), &error));
    QFile changedFile(first);
    QVERIFY(changedFile.open(QIODevice::Append));
    changedFile.write("external-change");
    changedFile.close();
    const auto changed = qds::io::RunFile::scan(directory.path(), &error);
    QVERIFY(changed[0].contentHash != firstHash);

    const QString notDirectory = directory.filePath(QStringLiteral("plain.txt"));
    QVERIFY(unrelated.copy(notDirectory));
    QVERIFY(qds::io::RunFile::scan(notDirectory, &error).isEmpty());
    QVERIFY(!error.isEmpty());

    const QString invalidNamePath = directory.filePath(QStringLiteral("bad%name.qdsrun"));
    QVERIFY(unrelated.copy(invalidNamePath));
    const auto invalidNameEntries = qds::io::RunFile::scan(directory.path(), &error);
    bool foundInvalidName = false;
    for (const qds::io::RunFileDiscovery &entry : invalidNameEntries) {
        if (entry.filePath != invalidNamePath)
            continue;
        foundInvalidName = true;
        QCOMPARE(entry.suggestedName, QStringLiteral("bad%name"));
        QVERIFY(!entry.diagnostic.isEmpty());
    }
    QVERIFY(foundInvalidName);
}

void TestRunFile::invalidFiles()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QString error;
    QVERIFY(!qds::io::RunFile::read(directory.filePath(QStringLiteral("missing.qdsrun")), &error));
    QVERIFY(!error.isEmpty());
    const QString path = directory.filePath(QStringLiteral("broken.qdsrun"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("not a zip");
    file.close();
    QVERIFY(!qds::io::RunFile::read(path, &error));
    QVERIFY(!error.isEmpty());

    const QString validPath = directory.filePath(qds::io::RunFile::encodedFileName(QStringLiteral("Valid")));
    QVERIFY(qds::io::RunFile::write(validPath, sampleRun(), &error));
    file.setFileName(validPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QByteArray bytes = file.readAll();
    file.close();
    bytes = bytes.left(40);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(bytes);
    file.close();
    QVERIFY(!qds::io::RunFile::read(validPath, &error));
    QVERIFY(!error.isEmpty());

    QVERIFY(qds::io::RunFile::write(validPath, sampleRun(), &error));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray validArchive = file.readAll();
    file.close();
    QHash<QString, QByteArray> entries;
    QVERIFY(qds::io::detail::readZipEntries(validArchive,
        {QStringLiteral("metadata.xml"), QStringLiteral("series.csv")}, true, entries, &error));
    QString metadata = QString::fromUtf8(entries.value(QStringLiteral("metadata.xml")));
    QVERIFY(metadata.contains(QStringLiteral("indices=\"0,0\"")));
    metadata.replace(QStringLiteral("indices=\"0,0\""), QStringLiteral("indices=\"2,0\""));
    entries[QStringLiteral("metadata.xml")] = metadata.toUtf8();
    const QByteArray invalidArchive = qds::io::detail::writeZipEntries({
        {QStringLiteral("metadata.xml"), entries.value(QStringLiteral("metadata.xml")), false},
        {QStringLiteral("series.csv"), entries.value(QStringLiteral("series.csv")), false}}, &error);
    QVERIFY(!invalidArchive.isEmpty());
    const QString invalidMappingPath = directory.filePath(qds::io::RunFile::encodedFileName(QStringLiteral("Invalid Mapping")));
    file.setFileName(invalidMappingPath);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(invalidArchive), invalidArchive.size());
    file.close();
    error.clear();
    QVERIFY(!qds::io::RunFile::read(invalidMappingPath, &error));
    QVERIFY(!error.isEmpty());

    metadata = QString::fromUtf8(entries.value(QStringLiteral("metadata.xml")));
    metadata.replace(QStringLiteral("indices=\"2,0\""), QStringLiteral("indices=\"0,0\""));
    entries[QStringLiteral("metadata.xml")] = metadata.toUtf8();
    const QByteArray extraEntryArchive = qds::io::detail::writeZipEntries({
        {QStringLiteral("metadata.xml"), entries.value(QStringLiteral("metadata.xml")), false},
        {QStringLiteral("series.csv"), entries.value(QStringLiteral("series.csv")), false},
        {QStringLiteral("extra.txt"), QByteArray("unexpected"), false}}, &error);
    QVERIFY(!extraEntryArchive.isEmpty());
    const QString extraEntryPath = directory.filePath(qds::io::RunFile::encodedFileName(QStringLiteral("Extra Entry")));
    file.setFileName(extraEntryPath);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(extraEntryArchive), extraEntryArchive.size());
    file.close();
    error.clear();
    QVERIFY(!qds::io::RunFile::read(extraEntryPath, &error));
    QVERIFY(!error.isEmpty());

    const QString validMetadata = QString::fromUtf8(entries.value(QStringLiteral("metadata.xml")));
    const auto writeMetadataVariant = [&](const QString &name, const QString &variant) {
        const QByteArray archive = qds::io::detail::writeZipEntries({
            {QStringLiteral("metadata.xml"), variant.toUtf8(), false},
            {QStringLiteral("series.csv"), entries.value(QStringLiteral("series.csv")), false}}, &error);
        if (archive.isEmpty())
            return QString();
        const QString variantPath = directory.filePath(qds::io::RunFile::encodedFileName(name));
        file.setFileName(variantPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return QString();
        const bool written = file.write(archive) == archive.size();
        file.close();
        return written ? variantPath : QString();
    };
    QString withoutChoices = validMetadata;
    const int choicesBegin = withoutChoices.indexOf(QStringLiteral("<lookup-choices>"));
    const int choicesEnd = withoutChoices.indexOf(QStringLiteral("</lookup-choices>"));
    QVERIFY(choicesBegin >= 0 && choicesEnd > choicesBegin);
    withoutChoices.remove(choicesBegin, choicesEnd + QStringLiteral("</lookup-choices>").size() - choicesBegin);
    const QString legacyPath = writeMetadataVariant(QStringLiteral("Legacy Choices"), withoutChoices);
    QVERIFY(!legacyPath.isEmpty());
    const auto legacy = qds::io::RunFile::read(legacyPath, &error);
    QVERIFY2(legacy, qPrintable(error));
    QVERIFY(legacy->lookupChoices().isEmpty());

    QString duplicateChoices = validMetadata;
    duplicateChoices.replace(QStringLiteral("</lookup-choices>"),
        QStringLiteral("<choice lookup=\"demand_curve\" lookup-name=\"Duplicate\" key=\"base\" name=\"Base\"/></lookup-choices>"));
    const QString duplicatePath = writeMetadataVariant(QStringLiteral("Duplicate Choices"), duplicateChoices);
    QVERIFY(!duplicatePath.isEmpty());
    QVERIFY(!qds::io::RunFile::read(duplicatePath, &error));

    QString emptyChoice = validMetadata;
    emptyChoice.replace(QStringLiteral("key=\"high\""), QStringLiteral("key=\"\""));
    const QString emptyChoicePath = writeMetadataVariant(QStringLiteral("Empty Choice"), emptyChoice);
    QVERIFY(!emptyChoicePath.isEmpty());
    QVERIFY(!qds::io::RunFile::read(emptyChoicePath, &error));
}

QObject *createTestRunFile()
{
    return new TestRunFile;
}

#include "TestRunFile.moc"
