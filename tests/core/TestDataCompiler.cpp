#include <core/Document.h>
#include <core/MissingValue.h>
#include <core/simulation/Simulation.h>

#include <QtTest>

#include <cmath>

using namespace qds::core;

namespace {

EntityId addRaw(Document &document, const QString &name, const QVector<double> &times, const QVector<double> &values,
    DataInterpolationMode mode = DataInterpolationMode::Interpolate)
{
    const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(id, name);
    QVector<Value> samples;
    for (const double value : values)
        samples.push_back(value);
    const auto series = DataSeries::create(times, samples);
    if (!series)
        return 0;
    return document.setRawSeries(id, *series) && document.setDataInterpolationMode(id, mode) ? id : 0;
}

EntityId addDerived(Document &document, const QString &name, const QString &equation)
{
    const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(id, name);
    return document.setEquation(id, equation) ? id : 0;
}

SimulationRun runDocument(const Document &document)
{
    const SimulationCompileResult compiled = compileSimulation(document);
    if (!compiled.plan) {
        for (const ModelIssue &issue : compiled.issues)
            qWarning() << issue.code << issue.message;
    }
    if (!compiled.plan)
        qFatal("Unexpected Data compilation failure");
    return SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
}

struct CurrentDataPreparation {
    SimulationDataPreparationResult prepared;
    std::shared_ptr<const SimulationDataOptions> options;
    std::shared_ptr<const SimulationLookupValues> lookups;
    SimulationLiteralValues literals;
};

CurrentDataPreparation prepareCurrentData(const SimulationCompileResult &compiled, const Document &document,
    SimulationLiteralValues literals)
{
    CurrentDataPreparation current;
    current.options = prepareSimulationDataOptions(*compiled.plan, document);
    current.lookups = prepareSimulationLookupValues(*compiled.plan, document);
    current.literals = std::move(literals);
    const SimulationLiteralValues previousLiterals = compiled.plan->defaultLiteralValues();
    const SimulationDataPreparationBaseline baseline {compiled.dataSnapshot.get(), compiled.dataOptions.get(),
        compiled.lookupValues.get(), &previousLiterals};
    const SimulationDataPreparationContext context {nullptr, current.options.get(), current.lookups.get(),
        &current.literals, &baseline};
    current.prepared = prepareSimulationDataSnapshot(*compiled.plan, document, context);
    return current;
}

class TestDataCompiler : public QObject
{
    Q_OBJECT

private slots:
    void ordinaryAndDependencies();
    void missingAndSpecialFunctions();
    void arrays();
    void snapshotLifetimeAndLayout();
    void lookupValuesAndDerivedData();
    void incrementalPreparationAndDataOptions();
    void incrementalArrayMissingAndEmptyData();
    void diagnostics();
};

void TestDataCompiler::ordinaryAndDependencies()
{
    Document document;
    QVERIFY(addRaw(document, "a", {0.0, 1.0, 2.0}, {1.0, 2.0, 4.0}));
    QVERIFY(addRaw(document, "b", {0.0, 0.5, 2.0}, {10.0, 20.0, 40.0}));
    QVERIFY(addDerived(document, "intermediate", "a + 1"));
    QVERIFY(addDerived(document, "result", "intermediate + b * 2"));
    document.setSimulationSettings({0.0, 2.0, 0.5, 0.5});
    const SimulationRun run = runDocument(document);
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    const QVector<double> expected {22.0, 42.5,
        3.0 + 2.0 * (20.0 + (40.0 - 20.0) * (1.0 - 0.5) / 1.5),
        4.0 + 2.0 * (20.0 + (40.0 - 20.0) * (1.5 - 0.5) / 1.5), 85.0};
    const QVector<double> actual = run.series("result");
    QCOMPARE(actual.size(), expected.size());
    for (int index = 0; index < actual.size(); ++index)
        QVERIFY2(std::abs(actual[index] - expected[index]) < 1e-9,
            qPrintable(QStringLiteral("actual=%1 expected=%2").arg(actual[index]).arg(expected[index])));
}

void TestDataCompiler::missingAndSpecialFunctions()
{
    Document document;
    QVERIFY(addRaw(document, "a", {0.0, 1.0, 2.0, 3.0}, {1.0, missingValue(), 3.0, missingValue()},
        DataInterpolationMode::Raw));
    QVERIFY(addRaw(document, "b", {0.0, 1.0, 2.0, 3.0}, {10.0, 20.0, missingValue(), missingValue()},
        DataInterpolationMode::Raw));
    QVERIFY(addDerived(document, "ordinary_missing", "a + b"));
    QVERIFY(addDerived(document, "filled", "X_IF_MISSING(a + b, 0)"));
    QVERIFY(addDerived(document, "single", "X_IF_MISSING(a, 99)"));
    QVERIFY(addDerived(document, "shifted", "TIME_SHIFT(a, 1)"));
    QVERIFY(addDerived(document, "cumulative", "CUMULATE(b)"));
    QVERIFY(addDerived(document, "final", "CUMULATEF(b)"));
    for (const ModelElement &element : document.model().elements()) {
        if (element.kind() == ElementKind::Data && element.formula().root())
            QVERIFY(document.setDataInterpolationMode(element.id(), DataInterpolationMode::Raw));
    }
    document.setSimulationSettings({0.0, 3.0, 1.0, 1.0});
    const SimulationRun run = runDocument(document);
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    QCOMPARE(run.series("ordinary_missing"), (QVector<double> {11.0, missingValue(), missingValue(), missingValue()}));
    QCOMPARE(run.series("filled"), (QVector<double> {11.0, 20.0, 3.0, missingValue()}));
    QCOMPARE(run.series("single"), (QVector<double> {1.0, missingValue(), 3.0, missingValue()}));
    QCOMPARE(run.series("shifted"), (QVector<double> {missingValue(), 3.0, missingValue(), missingValue()}));
    QCOMPARE(run.series("cumulative"), (QVector<double> {10.0, 30.0, missingValue(), missingValue()}));
    QCOMPARE(run.series("final"), (QVector<double> {missingValue(), 30.0, missingValue(), missingValue()}));
}

void TestDataCompiler::arrays()
{
    Document document;
    QVERIFY(document.defineDimension("N", 2));
    const EntityId input = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(input, "input");
    document.setDimensions(input, {"N"});
    const auto series = DataSeries::create({0.0, 1.0}, {
        Value(ArrayValue {{"n"}, {2}, {1.0, 2.0}}), Value(ArrayValue {{"n"}, {2}, {3.0, 4.0}})});
    QVERIFY(series);
    QVERIFY(document.setRawSeries(input, *series));
    const EntityId output = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(output, "output");
    document.setDimensions(output, {"N"});
    document.setEquation(output, "input * 2");
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    SimulationRun run = runDocument(document);
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    QCOMPARE(run.arraySeries("output")[0].values(), (QVector<double> {2.0, 4.0}));
    QCOMPARE(run.arraySeries("output")[1].values(), (QVector<double> {6.0, 8.0}));

    const EntityId elements = document.createVariable(kDefaultViewId, ElementKind::Data);
    document.rename(elements, "elements");
    document.setDimensions(elements, {"N"});
    QVERIFY(document.setElementEquation(elements, {0}, "input[1] + 10"));
    QVERIFY(document.setElementEquation(elements, {1}, "input[2] + 20"));
    run = runDocument(document);
    QCOMPARE(run.status(), SimulationRunStatus::Completed);
    QCOMPARE(run.arraySeries("elements")[0].values(), (QVector<double> {11.0, 22.0}));
    QCOMPARE(run.arraySeries("elements")[1].values(), (QVector<double> {13.0, 24.0}));
}

void TestDataCompiler::snapshotLifetimeAndLayout()
{
    Document empty;
    SimulationCompileResult emptyCompiled = compileSimulation(empty);
    QVERIFY(emptyCompiled.plan);
    QVERIFY(emptyCompiled.dataSnapshot);
    QCOMPARE(emptyCompiled.dataSnapshot->size(), 0);
    QCOMPARE(emptyCompiled.dataSnapshot->series(0), nullptr);

    Document document;
    const EntityId input = addRaw(document, "input", {0.0, 1.0}, {2.0, 4.0});
    QVERIFY(input != 0);
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan);
    QVERIFY(compiled.dataSnapshot);
    QCOMPARE(compiled.dataSnapshot->size(), 1);
    const DataSeries *published = compiled.dataSnapshot->series(0);
    QVERIFY(published);
    QCOMPARE(published->values(), (QVector<Value> {2.0, 4.0}));
    QCOMPARE(compiled.dataSnapshot->series(1), nullptr);

    const std::shared_ptr<const DataSnapshot> retained = compiled.dataSnapshot;
    const SimulationRun before = SimulationRunner(*compiled.plan, *retained, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(before.series("input"), (QVector<double> {2.0, 4.0}));
    const auto changed = DataSeries::create({0.0, 1.0}, {10.0, 20.0});
    QVERIFY(changed);
    QVERIFY(document.setRawSeries(input, *changed));
    const SimulationRun retainedRun = SimulationRunner(*compiled.plan, *retained, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(retainedRun.series("input"), before.series("input"));

    compiled = compileSimulation(document);
    QVERIFY(compiled.plan && compiled.dataSnapshot);
    QVERIFY(compiled.dataSnapshot != retained);
    const SimulationRun after = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(after.series("input"), (QVector<double> {10.0, 20.0}));
    QCOMPARE(retained->series(0)->values(), (QVector<Value> {2.0, 4.0}));

    const auto scalar = DataSeries::create({0.0}, {1.0});
    const auto missing = DataSeries::create({0.0}, {missingValue()});
    const auto array = DataSeries::create({0.0}, {Value(ArrayValue {{"n"}, {2}, {1.0, 2.0}})});
    QVERIFY(scalar && missing && array);
    QVERIFY(dataSeriesMatchesLayout(*scalar, {}, {}));
    QVERIFY(!dataSeriesMatchesLayout(*scalar, {"n"}, {2}));
    QVERIFY(dataSeriesMatchesLayout(*missing, {"n"}, {2}));
    QVERIFY(dataSeriesMatchesLayout(*array, {"n"}, {2}));
    QVERIFY(!dataSeriesMatchesLayout(*array, {"n"}, {3}));
    QVERIFY(!dataSeriesMatchesLayout(*array, {"m"}, {2}));
}

void TestDataCompiler::lookupValuesAndDerivedData()
{
    Document document;
    QVERIFY(addRaw(document, "input", {0.0, 1.0}, {1.0, 2.0}));
    const EntityId table = document.createLookup(kDefaultViewId);
    document.rename(table, "multiplier");
    const auto initial = LookupDefinition::create({0.0, 2.0}, {2.0, 2.0}, LookupKind::Continuous);
    const auto changed = LookupDefinition::create({0.0, 2.0}, {3.0, 3.0}, LookupKind::Continuous);
    QVERIFY(initial && changed);
    QVERIFY(document.setLookup(table, *initial));
    QVERIFY(addDerived(document, "scaled", "multiplier(input)"));
    document.setSimulationSettings({0.0, 1.0, 1.0, 1.0});

    SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan && compiled.dataSnapshot && compiled.lookupValues);
    const SimulationRun before = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(before.series("scaled"), (QVector<double> {2.0, 2.0}));

    QVERIFY(document.setLookup(table, *changed));
    const std::shared_ptr<const SimulationLookupValues> changedLookups = prepareSimulationLookupValues(
        *compiled.plan, document);
    QVERIFY(changedLookups);
    QVERIFY(*changedLookups != *compiled.lookupValues);
    const SimulationLiteralValues literals;
    const SimulationDataPreparationContext context {nullptr, compiled.dataOptions.get(), changedLookups.get(), &literals};
    const SimulationDataPreparationResult changedData = prepareSimulationDataSnapshot(*compiled.plan, document, context);
    QVERIFY(changedData.dataSnapshot);
    QVERIFY(changedData.issues.isEmpty());
    const SimulationRun after = SimulationRunner(*compiled.plan, *changedData.dataSnapshot, *compiled.dataOptions,
        *changedLookups).run();
    QCOMPARE(after.series("scaled"), (QVector<double> {3.0, 3.0}));

    const SimulationRun retained = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions, *compiled.lookupValues).run();
    QCOMPARE(retained.series("scaled"), before.series("scaled"));
}

void TestDataCompiler::incrementalPreparationAndDataOptions()
{
    Document document;
    const EntityId a = addRaw(document, "a", {0.0, 1.0, 2.0}, {1.0, 2.0, 3.0});
    const EntityId b = addRaw(document, "b", {0.0, 0.5, 1.0, 1.5, 2.0}, {10.0, 15.0, 20.0, 25.0, 30.0});
    QVERIFY(a && b);
    const EntityId a2 = addDerived(document, "a2", "a * 2");
    QVERIFY(a2);
    QVERIFY(addDerived(document, "b2", "b * 2"));
    QVERIFY(addDerived(document, "total", "a2 + b2"));
    QVERIFY(addDerived(document, "cumulative", "CUMULATE(b2)"));
    QVERIFY(addDerived(document, "scaled", "multiplier(a)"));
    const EntityId multiplier = document.createLookup(kDefaultViewId);
    document.rename(multiplier, "multiplier");
    const auto initialLookup = LookupDefinition::create({0.0, 10.0}, {0.0, 20.0}, LookupKind::Continuous);
    const auto changedLookup = LookupDefinition::create({0.0, 10.0}, {0.0, 30.0}, LookupKind::Continuous);
    QVERIFY(initialLookup && changedLookup);
    QVERIFY(document.setLookup(multiplier, *initialLookup));
    const EntityId factor = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(factor, "factor");
    QVERIFY(document.setEquation(factor, "2"));
    QVERIFY(addDerived(document, "literal_scaled", "a * factor"));
    document.setSimulationSettings({0.0, 2.0, 0.5, 0.5});
    const SimulationCompileResult compiled = compileSimulation(document);
    QVERIFY(compiled.plan && compiled.dataSnapshot && compiled.dataOptions && compiled.lookupValues);
    SimulationLiteralValues literals = compiled.plan->defaultLiteralValues();

    CurrentDataPreparation current = prepareCurrentData(compiled, document, literals);
    QVERIFY(current.options && current.lookups && current.prepared.dataSnapshot);
    QCOMPARE(current.prepared.preparedDerivedCount, 0);
    QCOMPARE(current.prepared.reusedDerivedCount, 6);

    const auto changedA = DataSeries::create({0.0, 1.0, 2.0}, {2.0, 4.0, 6.0});
    const auto originalA = DataSeries::create({0.0, 1.0, 2.0}, {1.0, 2.0, 3.0});
    QVERIFY(changedA && originalA);
    QVERIFY(document.setRawSeries(a, *changedA));
    current = prepareCurrentData(compiled, document, literals);
    QVERIFY(current.prepared.dataSnapshot);
    QCOMPARE(current.prepared.preparedDerivedCount, 4);
    QCOMPARE(current.prepared.reusedDerivedCount, 2);
    SimulationRun run = SimulationRunner(*compiled.plan, *current.prepared.dataSnapshot, *current.options,
        *current.lookups, current.literals).run();
    QCOMPARE(run.series("a2"), (QVector<double> {4.0, 6.0, 8.0, 10.0, 12.0}));
    QCOMPARE(run.series("total"), (QVector<double> {24.0, 36.0, 48.0, 60.0, 72.0}));
    QCOMPARE(run.series("cumulative"), (QVector<double> {20.0, 50.0, 90.0, 140.0, 200.0}));
    QCOMPARE(run.series("scaled"), (QVector<double> {4.0, 6.0, 8.0, 10.0, 12.0}));
    QCOMPARE(run.series("literal_scaled"), (QVector<double> {4.0, 6.0, 8.0, 10.0, 12.0}));

    QVERIFY(document.setRawSeries(a, *originalA));
    QVERIFY(document.setDataInterpolationMode(a, DataInterpolationMode::HoldBackward));
    current = prepareCurrentData(compiled, document, literals);
    QVERIFY(current.prepared.dataSnapshot);
    QCOMPARE(current.prepared.preparedDerivedCount, 3);
    QCOMPARE(current.prepared.reusedDerivedCount, 3);
    run = SimulationRunner(*compiled.plan, *current.prepared.dataSnapshot, *current.options,
        *current.lookups, current.literals).run();
    QCOMPARE(run.series("a"), (QVector<double> {1.0, 1.0, 2.0, 2.0, 3.0}));
    QCOMPARE(run.series("a2"), (QVector<double> {2.0, 3.0, 4.0, 5.0, 6.0}));

    QVERIFY(document.setDataInterpolationMode(a, DataInterpolationMode::Interpolate));
    QVERIFY(document.setDataInterpolationMode(a2, DataInterpolationMode::HoldBackward));
    current = prepareCurrentData(compiled, document, literals);
    QVERIFY(current.prepared.dataSnapshot);
    QCOMPARE(current.prepared.preparedDerivedCount, 1);
    QCOMPARE(current.prepared.reusedDerivedCount, 5);
    run = SimulationRunner(*compiled.plan, *current.prepared.dataSnapshot, *current.options,
        *current.lookups, current.literals).run();
    QCOMPARE(run.series("total"), (QVector<double> {22.0, 32.0, 44.0, 54.0, 66.0}));
    QCOMPARE(run.series("scaled"), (QVector<double> {2.0, 3.0, 4.0, 5.0, 6.0}));

    QVERIFY(document.setDataInterpolationMode(a2, DataInterpolationMode::Interpolate));
    QVERIFY(document.setLookup(multiplier, *changedLookup));
    current = prepareCurrentData(compiled, document, literals);
    QVERIFY(current.prepared.dataSnapshot);
    QCOMPARE(current.prepared.preparedDerivedCount, 6);
    QCOMPARE(current.prepared.reusedDerivedCount, 0);
    run = SimulationRunner(*compiled.plan, *current.prepared.dataSnapshot, *current.options,
        *current.lookups, current.literals).run();
    QCOMPARE(run.series("scaled"), (QVector<double> {3.0, 4.5, 6.0, 7.5, 9.0}));

    QVERIFY(document.setLookup(multiplier, *initialLookup));
    QVERIFY(document.setEquation(factor, "3"));
    literals.insert(QStringLiteral("factor"), 3.0);
    current = prepareCurrentData(compiled, document, literals);
    QVERIFY(current.prepared.dataSnapshot);
    QCOMPARE(current.prepared.preparedDerivedCount, 6);
    QCOMPARE(current.prepared.reusedDerivedCount, 0);
    run = SimulationRunner(*compiled.plan, *current.prepared.dataSnapshot, *current.options,
        *current.lookups, current.literals).run();
    QCOMPARE(run.series("literal_scaled"), (QVector<double> {3.0, 4.5, 6.0, 7.5, 9.0}));

    const SimulationRun retained = SimulationRunner(*compiled.plan, *compiled.dataSnapshot, *compiled.dataOptions,
        *compiled.lookupValues, compiled.plan->defaultLiteralValues()).run();
    QCOMPARE(retained.series("a2"), (QVector<double> {2.0, 3.0, 4.0, 5.0, 6.0}));
    QCOMPARE(retained.series("literal_scaled"), (QVector<double> {2.0, 3.0, 4.0, 5.0, 6.0}));
}

void TestDataCompiler::incrementalArrayMissingAndEmptyData()
{
    Document arrays;
    QVERIFY(arrays.defineDimension("N", 2));
    const EntityId input = arrays.createVariable(kDefaultViewId, ElementKind::Data);
    arrays.rename(input, "input");
    arrays.setDimensions(input, {"N"});
    const auto initialArrays = DataSeries::create({0.0, 1.0}, {
        Value(ArrayValue {{"n"}, {2}, {1.0, 2.0}}), Value(ArrayValue {{"n"}, {2}, {3.0, 4.0}})});
    const auto changedArrays = DataSeries::create({0.0, 1.0}, {
        Value(ArrayValue {{"n"}, {2}, {5.0, 6.0}}), Value(ArrayValue {{"n"}, {2}, {7.0, 8.0}})});
    QVERIFY(initialArrays && changedArrays);
    QVERIFY(arrays.setRawSeries(input, *initialArrays));
    const EntityId output = addDerived(arrays, "output", "input * 2");
    QVERIFY(output);
    arrays.setDimensions(output, {"N"});
    arrays.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    const SimulationCompileResult arrayCompiled = compileSimulation(arrays);
    QVERIFY(arrayCompiled.plan);
    CurrentDataPreparation current = prepareCurrentData(arrayCompiled, arrays, {});
    QVERIFY(current.prepared.dataSnapshot);
    QCOMPARE(current.prepared.preparedDerivedCount, 0);
    QCOMPARE(current.prepared.reusedDerivedCount, 1);
    QVERIFY(arrays.setRawSeries(input, *changedArrays));
    current = prepareCurrentData(arrayCompiled, arrays, {});
    QVERIFY(current.prepared.dataSnapshot);
    QCOMPARE(current.prepared.preparedDerivedCount, 1);
    QCOMPARE(current.prepared.reusedDerivedCount, 0);
    const SimulationRun arrayRun = SimulationRunner(*arrayCompiled.plan, *current.prepared.dataSnapshot,
        *current.options, *current.lookups).run();
    QCOMPARE(arrayRun.arraySeries("output").at(0).values(), (QVector<double> {10.0, 12.0}));
    QCOMPARE(arrayRun.arraySeries("output").at(1).values(), (QVector<double> {14.0, 16.0}));
    const SimulationRun retainedArrays = SimulationRunner(*arrayCompiled.plan, *arrayCompiled.dataSnapshot,
        *arrayCompiled.dataOptions, *arrayCompiled.lookupValues).run();
    QCOMPARE(retainedArrays.arraySeries("output").at(0).values(), (QVector<double> {2.0, 4.0}));

    Document missing;
    const EntityId missingInput = addRaw(missing, "input", {0.0, 1.0}, {1.0, missingValue()});
    QVERIFY(missingInput);
    QVERIFY(addDerived(missing, "output", "input + 1"));
    missing.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    const SimulationCompileResult missingCompiled = compileSimulation(missing);
    QVERIFY(missingCompiled.plan);
    const auto available = DataSeries::create({0.0, 1.0}, {1.0, 3.0});
    QVERIFY(available);
    QVERIFY(missing.setRawSeries(missingInput, *available));
    current = prepareCurrentData(missingCompiled, missing, {});
    QVERIFY(current.prepared.dataSnapshot);
    QCOMPARE(current.prepared.preparedDerivedCount, 1);
    QCOMPARE(current.prepared.reusedDerivedCount, 0);
    const SimulationRun missingRun = SimulationRunner(*missingCompiled.plan, *current.prepared.dataSnapshot,
        *current.options, *current.lookups).run();
    QCOMPARE(missingRun.series("output"), (QVector<double> {2.0, 4.0}));

    Document empty;
    const EntityId emptyInput = addRaw(empty, "input", {}, {});
    QVERIFY(emptyInput);
    QVERIFY(addDerived(empty, "output", "input + 1"));
    empty.setSimulationSettings({0.0, 1.0, 1.0, 1.0});
    const SimulationCompileResult emptyCompiled = compileSimulation(empty);
    QVERIFY(emptyCompiled.plan);
    const auto populated = DataSeries::create({0.0, 1.0}, {4.0, 6.0});
    QVERIFY(populated);
    QVERIFY(empty.setRawSeries(emptyInput, *populated));
    current = prepareCurrentData(emptyCompiled, empty, {});
    QVERIFY(current.prepared.dataSnapshot);
    QCOMPARE(current.prepared.preparedDerivedCount, 1);
    QCOMPARE(current.prepared.reusedDerivedCount, 0);
    const SimulationRun populatedRun = SimulationRunner(*emptyCompiled.plan, *current.prepared.dataSnapshot,
        *current.options, *current.lookups).run();
    QCOMPARE(populatedRun.series("output"), (QVector<double> {5.0, 7.0}));
}

void TestDataCompiler::diagnostics()
{
    Document cycle;
    QVERIFY(addDerived(cycle, "a", "b + 1"));
    QVERIFY(addDerived(cycle, "b", "a + 1"));
    SimulationCompileResult result = compileSimulation(cycle);
    QVERIFY(!result.plan);
    QVERIFY(std::any_of(result.issues.begin(), result.issues.end(), [](const ModelIssue &issue) {
        return issue.code == "cyclic-data-dependency";
    }));

    Document invalid;
    const EntityId dynamic = invalid.createVariable(kDefaultViewId, ElementKind::Variable);
    invalid.rename(dynamic, "dynamic");
    invalid.setEquation(dynamic, "TIME");
    QVERIFY(addDerived(invalid, "result", "dynamic"));
    result = compileSimulation(invalid);
    QVERIFY(!result.plan);
    QVERIFY(std::any_of(result.issues.begin(), result.issues.end(), [](const ModelIssue &issue) {
        return issue.code == "invalid-data-reference";
    }));

    Document time;
    QVERIFY(addDerived(time, "result", "TIME"));
    result = compileSimulation(time);
    QVERIFY(!result.plan);
    QVERIFY(std::any_of(result.issues.begin(), result.issues.end(), [](const ModelIssue &issue) {
        return issue.code == "invalid-data-reference";
    }));

    Document placement;
    QVERIFY(addDerived(placement, "result", "X_IF_MISSING(1, 0) + 1"));
    result = compileSimulation(placement);
    QVERIFY(!result.plan);
    QVERIFY(std::any_of(result.issues.begin(), result.issues.end(), [](const ModelIssue &issue) {
        return issue.code == "invalid-data-placement";
    }));

    Document external;
    QVERIFY(external.defineDimension("N", 2));
    const EntityId externalInput = external.createVariable(kDefaultViewId, ElementKind::Data);
    external.rename(externalInput, "input");
    external.setDimensions(externalInput, {"N"});
    external.setEquation(externalInput, "GET_DIRECT_DATA('input.csv', '', '1', 'B2')");
    external.setSimulationSettings({0.0, 0.0, 1.0, 1.0});
    QHash<QString, DataSeries> externalSeries;
    const auto wrongLayout = DataSeries::create({0.0}, {Value(ArrayValue {{"m"}, {2}, {1.0, 2.0}})});
    QVERIFY(wrongLayout);
    externalSeries.insert(QStringLiteral("input"), *wrongLayout);
    result = compileSimulation(external, 0, &externalSeries);
    QVERIFY(!result.plan);
    QVERIFY(std::any_of(result.issues.begin(), result.issues.end(), [](const ModelIssue &issue) {
        return issue.code == "invalid-external-data-layout";
    }));
    const auto scalarLayout = DataSeries::create({0.0}, {1.0});
    QVERIFY(scalarLayout);
    externalSeries.insert(QStringLiteral("input"), *scalarLayout);
    result = compileSimulation(external, 0, &externalSeries);
    QVERIFY(!result.plan);
    QVERIFY(std::any_of(result.issues.begin(), result.issues.end(), [](const ModelIssue &issue) {
        return issue.code == "invalid-external-data-layout";
    }));
    const auto validLayout = DataSeries::create({0.0}, {Value(ArrayValue {{"n"}, {2}, {1.0, 2.0}})});
    QVERIFY(validLayout);
    externalSeries.insert(QStringLiteral("input"), *validLayout);
    result = compileSimulation(external, 0, &externalSeries);
    QVERIFY(result.plan);
    const SimulationRun externalRun = SimulationRunner(*result.plan, *result.dataSnapshot, *result.dataOptions, *result.lookupValues).run();
    QCOMPARE(externalRun.status(), SimulationRunStatus::Completed);
    QCOMPARE(externalRun.arraySeries("input").at(0).values(), (QVector<double> {1.0, 2.0}));
}

} // namespace

QObject *createTestDataCompiler()
{
    return new TestDataCompiler;
}
#include "TestDataCompiler.moc"
