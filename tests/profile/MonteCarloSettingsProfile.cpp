#include <io/DocumentFile.h>

#include <QElapsedTimer>
#include <QTextStream>

using namespace qds::core;

int main(int argc, char **argv)
{
    const int iterations = argc > 1 ? QString::fromLocal8Bit(argv[1]).toInt() : 100;
    const int parameterCount = argc > 2 ? QString::fromLocal8Bit(argv[2]).toInt() : 1000;
    if (iterations <= 0 || parameterCount <= 0)
        return 2;
    Document document;
    MonteCarloSettings settings;
    settings.sampleCount = 50000;
    for (int index = 0; index < parameterCount; ++index) {
        const QString name = QStringLiteral("rate%1").arg(index);
        const EntityId id = document.createVariable(kDefaultViewId, ElementKind::Variable);
        document.rename(id, name);
        document.setEquation(id, "1");
        if (!document.setModelParameter(id, true))
            return 3;
        settings.parameters.insert(name, DistributionSpec {DistributionKind::Normal,
            {1.0 + index * 0.001, 0.25}, std::nullopt, 0.0, 2.0});
    }
    const EntityId pdf = document.createVariable(kDefaultViewId, ElementKind::Variable);
    document.rename(pdf, "pdf");
    const auto definition = LookupDefinition::create({0.0, 1.0, 2.0}, {0.0, 1.0, 0.0}, LookupKind::Continuous);
    if (!definition || !document.setLookup(pdf, definition))
        return 3;
    const EntityId scenario = document.createLookup(kDefaultViewId);
    document.rename(scenario, "scenario");
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *definition),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *definition)}, QStringLiteral("base"));
    if (!alternatives || !document.setLookupAlternatives(scenario, *alternatives)
        || !document.setModelParameter(scenario, true))
        return 3;
    DistributionSpec reference;
    reference.kind = DistributionKind::PiecewisePdf;
    reference.parameters = {1.0, 0.0};
    reference.table = DistributionLookupReference {QStringLiteral("pdf")};
    settings.parameters.insert(QStringLiteral("rate0"), reference);
    DistributionSpec inlineTable;
    inlineTable.kind = DistributionKind::Ecdf;
    inlineTable.parameters = {1.0, 0.0};
    inlineTable.table = DistributionTable {{0.8, 1.0, 1.2}, {0.25, 0.75, 1.0}};
    settings.parameters.insert(QStringLiteral("rate1"), inlineTable);
    settings.lookupParameters.insert(QStringLiteral("scenario"), LookupChoiceDistributionSpec {
        WeightedLookupChoices {{QStringLiteral("base"), 1.0}, {QStringLiteral("high"), 3.0}}});
    if (!document.setMonteCarloSettings(settings))
        return 4;

    QByteArray xml;
    QString error;
    QElapsedTimer timer;
    timer.start();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        xml = qds::io::DocumentFile::toXml(document, {}, &error);
        if (xml.isEmpty())
            return 5;
    }
    const qint64 writeNs = timer.nsecsElapsed();
    double checksum = 0.0;
    timer.restart();
    for (int iteration = 0; iteration < iterations; ++iteration) {
        Document loaded;
        qds::io::Workspace workspace;
        if (!qds::io::DocumentFile::fromXml(xml, loaded, workspace, &error))
            return 6;
        if (loaded.monteCarloSettings() != settings)
            return 7;
        checksum += loaded.monteCarloSettings().sampleCount;
        for (const DistributionSpec &spec : loaded.monteCarloSettings().parameters)
            checksum += spec.parameters.value(0) + spec.parameters.value(1);
    }
    const qint64 readNs = timer.nsecsElapsed();
    QTextStream out(stdout);
    out << "iterations,parameters,xml_bytes,write_ms_per_iteration,read_ms_per_iteration,checksum\n";
    out << iterations << ',' << parameterCount << ',' << xml.size() << ','
        << writeNs / 1.0e6 / iterations << ',' << readNs / 1.0e6 / iterations << ','
        << QString::number(checksum, 'g', 17) << '\n';
    return 0;
}
