#include <core/Document.h>
#include <core/Lookup.h>
#include <core/experiment/ParameterDistribution.h>
#include <io/DocumentFile.h>
#include <io/MdlFile.h>

#include <QDir>
#include <QTextStream>

using namespace qds::core;

namespace {

QString examplePath(const QString &fileName)
{
    return QDir(QStringLiteral(QDS_EXAMPLES_DIR)).filePath(fileName);
}

bool importFile(const QString &path, Document &document)
{
    QString error;
    QVector<ModelIssue> warnings;
    if (!qds::io::MdlFile::importFile(path, document, &error, &warnings)) {
        QTextStream(stderr) << path << ": " << error << '\n';
        return false;
    }
    return true;
}

bool importText(const QString &text, Document &document)
{
    QString error;
    QVector<ModelIssue> warnings;
    if (!qds::io::MdlFile::importText(text, document, &error, &warnings)) {
        QTextStream(stderr) << error << '\n';
        for (const ModelIssue &issue : warnings)
            QTextStream(stderr) << issue.code << ": " << issue.message << '\n';
        return false;
    }
    return true;
}

bool save(const Document &document, const QString &fileName)
{
    QString error;
    if (!qds::io::DocumentFile::save(examplePath(fileName), document, {}, &error)) {
        QTextStream(stderr) << fileName << ": " << error << '\n';
        return false;
    }
    QTextStream(stdout) << fileName << '\n';
    return true;
}

bool setParameter(Document &document, const QString &name, double minimum, double maximum, double step)
{
    const ModelElement *element = document.findByName(name);
    if (element && document.setModelParameter(element->id(), true)
        && document.setParameterRange(element->id(), SimulationRange {minimum, maximum, step}))
        return true;
    QTextStream(stderr) << "Invalid parameter configuration: " << name << '\n';
    return false;
}

bool addChart(Document &document, const QString &variableName, const QString &title, Vec2 position)
{
    const ModelElement *variable = document.findByName(variableName);
    if (!variable)
        return false;
    ChartDefinition::Data data;
    data.variableNameKey = variable->nameKey();
    data.title = title;
    data.width = 420.0;
    data.height = 260.0;
    return document.createChart(kDefaultViewId, data, position) != 0;
}

bool addSliderGroup(Document &document, const QStringList &parameterNames, Vec2 position, double height)
{
    SliderGroupDefinition::Data data;
    for (const QString &name : parameterNames) {
        const ModelElement *parameter = document.findByName(name);
        if (!parameter || !document.isModelParameter(parameter->id()))
            return false;
        data.parameterIds.push_back(parameter->id());
    }
    data.width = 320.0;
    data.height = height;
    return document.createSliderGroup(kDefaultViewId, data, position) != 0;
}

void layoutModel(Document &document)
{
    int index = 0;
    for (const ModelElement &element : document.model().elements()) {
        if (element.kind() == ElementKind::Flow)
            continue;
        document.setPosition(kDefaultViewId, element.id(),
            {80.0 + (index % 4) * 230.0, 60.0 + (index / 4) * 150.0});
        ++index;
    }
}

bool generateTeacup()
{
    Document document;
    if (!importFile(QStringLiteral(QDS_TEACUP_MDL_PATH), document))
        return false;
    const ModelElement *stock = document.findByName(QStringLiteral("Teacup Temperature"));
    if (!stock)
        return false;
    const EntityId cloud = document.createCloud(kDefaultViewId, {90.0, 235.0});
    const EntityId heating = document.createFlow(kDefaultViewId, cloud, stock->id());
    if (!heating)
        return false;
    document.rename(heating, "Heating Rate");
    document.setEquation(heating, "2");
    document.setUnit(heating, "Degrees Fahrenheit/Minute");
    document.setPosition(kDefaultViewId, heating, {190.0, 235.0});
    if (!setParameter(document, QStringLiteral("Teacup Temperature"), 100.0, 220.0, 5.0)
        || !setParameter(document, QStringLiteral("Characteristic Time"), 1.0, 30.0, 1.0)
        || !setParameter(document, QStringLiteral("Room Temperature"), 40.0, 100.0, 1.0)
        || !setParameter(document, QStringLiteral("Heating Rate"), 0.0, 10.0, 0.5)
        || !addChart(document, QStringLiteral("Teacup Temperature"), QStringLiteral("Teacup Temperature"), {570.0, 60.0})
        || !addSliderGroup(document,
            {QStringLiteral("Characteristic Time"), QStringLiteral("Room Temperature"),
                QStringLiteral("Teacup Temperature"), QStringLiteral("Heating Rate")},
            {570.0, 360.0}, 230.0)) {
        return false;
    }
    return save(document, QStringLiteral("teacup.qds"));
}

bool generateWorkforceInventory()
{
    Document document;
    if (!importFile(QStringLiteral(QDS_WFINV_MDL_PATH), document))
        return false;
    if (!setParameter(document, QStringLiteral("productivity"), 0.5, 1.5, 0.05)
        || !setParameter(document, QStringLiteral("inventory coverage"), 1.0, 5.0, 0.25)
        || !setParameter(document, QStringLiteral("time to correct inventory"), 0.5, 6.0, 0.25)
        || !setParameter(document, QStringLiteral("time to adjust workforce"), 1.0, 8.0, 0.5)
        || !addChart(document, QStringLiteral("Inventory"), QStringLiteral("Inventory after the sales step"), {80.0, 400.0})
        || !addSliderGroup(document,
            {QStringLiteral("productivity"), QStringLiteral("inventory coverage"),
                QStringLiteral("time to correct inventory"), QStringLiteral("time to adjust workforce")},
            {650.0, 390.0}, 230.0)) {
        QTextStream(stderr) << "Cannot create Workforce Chart or Slider panel\n";
        return false;
    }

    MonteCarloSettings monteCarlo;
    monteCarlo.sampleCount = 200;
    monteCarlo.parameters.insert(QStringLiteral("productivity"),
        {DistributionKind::Uniform, {0.8, 1.2}});
    monteCarlo.parameters.insert(QStringLiteral("inventory_coverage"),
        {DistributionKind::Normal, {3.0, 0.3}, std::nullopt, 1.0, 5.0});
    if (!document.setMonteCarloSettings(monteCarlo)) {
        QTextStream(stderr) << "Cannot configure Workforce Monte Carlo\n";
        return false;
    }

    const ViewId analysis = document.duplicateView(kDefaultViewId);
    if (!analysis || !document.renameView(analysis, QStringLiteral("Analysis"))) {
        QTextStream(stderr) << "Cannot create Workforce Analysis View\n";
        return false;
    }
    const LayerId controls = document.createLayer(kDefaultViewId, QStringLiteral("Controls"));
    if (!controls) {
        QTextStream(stderr) << "Cannot create Workforce Controls Layer\n";
        return false;
    }
    for (const ViewElement *element : document.view(kDefaultViewId).elements()) {
        if (element->kind() == ElementKind::SliderGroup
            && !document.setElementLayer(kDefaultViewId, element->id(), controls)) {
            QTextStream(stderr) << "Cannot move Workforce Slider panel to Controls Layer\n";
            return false;
        }
    }
    return save(document, QStringLiteral("workforce-inventory.qds"));
}

bool generateLookupDemand()
{
    Document document;
    if (!importText(QStringLiteral(
            "Curve Demand = TIME ~~|\n"
            "Policy Step = STEP(20,5) ~~|\n"
            "Random Shock = RANDOM UNIFORM(0,20,0) ~~|\n"
            "Demand Scale = 1 ~~|\n"
            "Total Demand = (Curve Demand + Policy Step + Random Shock) * Demand Scale ~~|\n"
            "FINAL TIME = 10 ~~|\nINITIAL TIME = 0 ~~|\nTIME STEP = 0.5 ~~|\nSAVEPER = 0.5 ~~|\n"),
            document))
        return false;
    const EntityId lookup = document.createLookup(kDefaultViewId, {80.0, 60.0});
    document.rename(lookup, "Demand Curve");
    const auto base = LookupDefinition::create(
        {0.0, 5.0, 10.0}, {0.0, 60.0, 100.0}, LookupKind::Continuous);
    const auto high = LookupDefinition::create(
        {0.0, 4.0, 10.0}, {0.0, 80.0, 120.0}, LookupKind::Extrapolate);
    if (!base || !high)
        return false;
    const auto alternatives = LookupAlternatives::create({
        LookupAlternative(QStringLiteral("base"), QStringLiteral("Base"), *base),
        LookupAlternative(QStringLiteral("high"), QStringLiteral("High"), *high)}, QStringLiteral("base"));
    if (!alternatives || !document.setLookupAlternatives(lookup, *alternatives)
        || !document.setModelParameter(lookup, true)) {
        return false;
    }
    if (!document.setEquation(document.findByName(QStringLiteral("Curve Demand"))->id(), "\"Demand Curve\"(TIME)"))
        return false;
    if (!document.setNoiseSeed(12345)
        || !setParameter(document, QStringLiteral("Demand Scale"), 0.5, 1.5, 0.1))
        return false;
    layoutModel(document);
    if (!addChart(document, QStringLiteral("Total Demand"), QStringLiteral("Demand scenario"), {760.0, 60.0})
        || !addSliderGroup(document, {QStringLiteral("Demand Scale"), QStringLiteral("Demand Curve")},
            {760.0, 360.0}, 110.0))
        return false;
    return save(document, QStringLiteral("lookup-demand.qds"));
}

bool generateExternalSales()
{
    Document document;
    if (!importText(QStringLiteral(
            "Historical Sales := GET DIRECT DATA('external-sales.csv',',','A','B2') ~~|\n"
            "Observed Sales = Historical Sales ~~|\n"
            "FINAL TIME = 4 ~~|\nINITIAL TIME = 0 ~~|\nTIME STEP = 1 ~~|\nSAVEPER = 1 ~~|\n"),
            document))
        return false;
    const ModelElement *data = document.findByName(QStringLiteral("Historical Sales"));
    if (!data || !document.setDataInterpolationMode(data->id(), DataInterpolationMode::Raw))
        return false;
    layoutModel(document);
    return save(document, QStringLiteral("external-sales.qds"));
}

bool generateSupplyChain()
{
    Document document;
    if (!importText(QStringLiteral(
            "Inventory = INTEG(Production-Shipments,200) ~~|\n"
            "Production = DELAY1(Production Plan,3) ~~|\n"
            "Production Plan = Order Rate ~~|\n"
            "Shipments = SMOOTH(Order Rate,2) ~~|\n"
            "Order Rate = 100 + STEP(50,5) ~~|\n"
            "FINAL TIME = 20 ~~|\nINITIAL TIME = 0 ~~|\nTIME STEP = 0.5 ~~|\nSAVEPER = 0.5 ~~|\n"),
            document))
        return false;
    layoutModel(document);
    if (!addChart(document, QStringLiteral("Inventory"), QStringLiteral("Inventory with delayed production"), {760.0, 60.0}))
        return false;
    return save(document, QStringLiteral("supply-chain.qds"));
}

bool generateMarketAllocation()
{
    Document document;
    if (!importFile(QStringLiteral(QDS_ALLOC_P_MARKETP_MDL_PATH), document))
        return false;
    layoutModel(document);
    return save(document, QStringLiteral("market-allocation.qds"));
}

bool generateFinancialInvestment()
{
    Document document;
    if (!importText(QStringLiteral(
            "Cash Flow = STEP(100,1) + STEP(-40,3) ~~|\n"
            "Discount Rate = 0.1 ~~|\n"
            "Net Present Value = NPV(Cash Flow,Discount Rate,-100,TIME + 1) ~~|\n"
            "Equivalent NPV = NPVE(Cash Flow,Discount Rate,-100,TIME + 1) ~~|\n"
            "Annual Return = 120 ~~|\n"
            "Investment Return = INTERNAL RATE OF RETURN(Annual Return,1,-100,0) ~~|\n"
            "FINAL TIME = 4 ~~|\nINITIAL TIME = 0 ~~|\nTIME STEP = 1 ~~|\nSAVEPER = 1 ~~|\n"),
            document))
        return false;
    layoutModel(document);
    return save(document, QStringLiteral("financial-investment.qds"));
}

bool generateAssetDepreciation()
{
    Document document;
    if (!importText(QStringLiteral(
            "Syear: y1,y2,y3,y4,y5 ~~|\n"
            "Capital Investment = 1 ~~|\n"
            "schedule[Syear] = 0.4,0.15,0.15,0.15,0.15 ~~|\n"
            "assets[Syear] = 0,0,0,0,0 ~~|\n"
            "Depreciation = DEPRECIATE BY SCHEDULE(Capital Investment,schedule[y1],assets[y1],60,0) ~~|\n"
            "FINAL TIME = 12 ~~|\nINITIAL TIME = 0 ~~|\nTIME STEP = 12 ~~|\nSAVEPER = 12 ~~|\n"),
            document))
        return false;
    layoutModel(document);
    return save(document, QStringLiteral("asset-depreciation.qds"));
}

bool generateMacroReporting()
{
    Document document;
    if (!importText(QStringLiteral(
            ":MACRO: Summarize(val1,val2,val3:minval,maxval)\n"
            "Summarize = val1 + val2 + val3 ~~|\n"
            "minval = MIN(val1,MIN(val2,val3)) ~~|\n"
            "maxval = MAX(val1,MAX(val2,val3)) ~~|\n"
            ":END OF MACRO:\n"
            "LineA = 10 ~~|\nLineB = 20 ~~|\nLineC = 30 ~~|\n"
            "TotalOutput = Summarize(LineA,LineB,LineC:LowestLine,HighestLine) ~~|\n"
            "FINAL TIME = 0 ~~|\nINITIAL TIME = 0 ~~|\nTIME STEP = 1 ~~|\nSAVEPER = 1 ~~|\n"),
            document))
        return false;
    layoutModel(document);
    return save(document, QStringLiteral("macro-reporting.qds"));
}

bool generateArrayOperations()
{
    Document document;
    if (!importFile(QStringLiteral(QDS_VECTOR_ORDER_MDL_PATH), document))
        return false;
    layoutModel(document);
    return save(document, QStringLiteral("array-operations.qds"));
}

bool generateMatrixAnalysis()
{
    Document document;
    if (!importFile(QStringLiteral(QDS_INVERT_MATRIX_MDL_PATH), document))
        return false;
    layoutModel(document);
    return save(document, QStringLiteral("matrix-analysis.qds"));
}

bool generateMarketEquilibrium()
{
    Document document;
    if (!importText(QStringLiteral(
            "one = 1 ~~|\n"
            "Target Capacity = 3 ~~|\n"
            "Sales Capacity = FIND ZERO(one,Capacity Residual,one,0,1,0,0.000001,100,0) ~~|\n"
            "Capacity Residual = Sales Capacity - Target Capacity ~~|\n"
            "Market Price = SIMULTANEOUS(Market Price / 2 + 1,0) ~~|\n"
            "FINAL TIME = 0 ~~|\nINITIAL TIME = 0 ~~|\nTIME STEP = 1 ~~|\nSAVEPER = 1 ~~|\n"),
            document))
        return false;
    layoutModel(document);
    return save(document, QStringLiteral("market-equilibrium.qds"));
}

} // namespace

int main()
{
    QDir().mkpath(QStringLiteral(QDS_EXAMPLES_DIR));
    const bool ok = generateTeacup()
        && generateWorkforceInventory()
        && generateLookupDemand()
        && generateExternalSales()
        && generateSupplyChain()
        && generateMarketAllocation()
        && generateFinancialInvestment()
        && generateAssetDepreciation()
        && generateMacroReporting()
        && generateArrayOperations()
        && generateMatrixAnalysis()
        && generateMarketEquilibrium();
    return ok ? 0 : 1;
}
