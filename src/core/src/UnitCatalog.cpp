#include <core/UnitCatalog.h>

#include <QCoreApplication>
#include <QHash>

namespace qds::core {

QMap<QString, int> UnitCatalog::definition(const QString &name)
{
    const QString lower = name.toCaseFolded();
    if (name == QStringLiteral("N") || lower == QStringLiteral("newton") || lower == QStringLiteral("newtons"))
        return {{"kg", 1}, {"m", 1}, {"s", -2}};
    if (name == QStringLiteral("J") || lower == QStringLiteral("joule") || lower == QStringLiteral("joules"))
        return {{"kg", 1}, {"m", 2}, {"s", -2}};
    if (name == QStringLiteral("W") || lower == QStringLiteral("watt") || lower == QStringLiteral("watts"))
        return {{"kg", 1}, {"m", 2}, {"s", -3}};
    if (name == QStringLiteral("Pa") || lower == QStringLiteral("pascal") || lower == QStringLiteral("pascals"))
        return {{"kg", 1}, {"m", -1}, {"s", -2}};
    if (name == QStringLiteral("Hz") || lower == QStringLiteral("hertz"))
        return {{"s", -1}};
    if (name == QStringLiteral("C") || lower == QStringLiteral("coulomb") || lower == QStringLiteral("coulombs"))
        return {{"A", 1}, {"s", 1}};
    if (name == QStringLiteral("V") || lower == QStringLiteral("volt") || lower == QStringLiteral("volts"))
        return {{"kg", 1}, {"m", 2}, {"A", -1}, {"s", -3}};

    static const QHash<QString, QString> aliases {
        {"m", "m"}, {"meter", "m"}, {"meters", "m"}, {"metre", "m"}, {"metres", "m"},
        {"km", "km"}, {"kilometer", "km"}, {"kilometers", "km"}, {"kilometre", "km"}, {"kilometres", "km"},
        {"cm", "cm"}, {"centimeter", "cm"}, {"centimeters", "cm"}, {"centimetre", "cm"}, {"centimetres", "cm"},
        {"mm", "mm"}, {"millimeter", "mm"}, {"millimeters", "mm"}, {"millimetre", "mm"}, {"millimetres", "mm"},
        {"um", "um"}, {"micrometer", "um"}, {"micrometers", "um"}, {"micrometre", "um"}, {"micrometres", "um"},
        {"nm", "nm"}, {"nanometer", "nm"}, {"nanometers", "nm"}, {"nanometre", "nm"}, {"nanometres", "nm"},
        {"kg", "kg"}, {"kilogram", "kg"}, {"kilograms", "kg"},
        {"g", "g"}, {"gram", "g"}, {"grams", "g"},
        {"mg", "mg"}, {"milligram", "mg"}, {"milligrams", "mg"},
        {"t", "t"}, {"tonne", "t"}, {"tonnes", "t"},
        {"s", "s"}, {"sec", "s"}, {"second", "s"}, {"seconds", "s"},
        {"min", "min"}, {"minute", "min"}, {"minutes", "min"},
        {"h", "h"}, {"hr", "h"}, {"hour", "h"}, {"hours", "h"},
        {"day", "day"}, {"days", "day"}, {"week", "week"}, {"weeks", "week"},
        {"month", "month"}, {"months", "month"}, {"year", "year"}, {"years", "year"},
        {"a", "A"}, {"ampere", "A"}, {"amperes", "A"},
        {"k", "K"}, {"kelvin", "K"}, {"kelvins", "K"},
        {"l", "L"}, {"liter", "L"}, {"liters", "L"}, {"litre", "L"}, {"litres", "L"},
        {"rad", "rad"}, {"radian", "rad"}, {"radians", "rad"}
    };
    const auto alias = aliases.constFind(lower);
    return {{alias != aliases.constEnd() ? alias.value() : name, 1}};
}

QString UnitCatalog::displayName(const QString &canonicalName)
{
    if (canonicalName == QStringLiteral("m"))
        return QCoreApplication::translate("UnitCatalog", "m");
    if (canonicalName == QStringLiteral("km"))
        return QCoreApplication::translate("UnitCatalog", "km");
    if (canonicalName == QStringLiteral("cm"))
        return QCoreApplication::translate("UnitCatalog", "cm");
    if (canonicalName == QStringLiteral("mm"))
        return QCoreApplication::translate("UnitCatalog", "mm");
    if (canonicalName == QStringLiteral("um"))
        return QCoreApplication::translate("UnitCatalog", "um");
    if (canonicalName == QStringLiteral("nm"))
        return QCoreApplication::translate("UnitCatalog", "nm");
    if (canonicalName == QStringLiteral("kg"))
        return QCoreApplication::translate("UnitCatalog", "kg");
    if (canonicalName == QStringLiteral("g"))
        return QCoreApplication::translate("UnitCatalog", "g");
    if (canonicalName == QStringLiteral("mg"))
        return QCoreApplication::translate("UnitCatalog", "mg");
    if (canonicalName == QStringLiteral("t"))
        return QCoreApplication::translate("UnitCatalog", "t");
    if (canonicalName == QStringLiteral("s"))
        return QCoreApplication::translate("UnitCatalog", "s");
    if (canonicalName == QStringLiteral("min"))
        return QCoreApplication::translate("UnitCatalog", "min");
    if (canonicalName == QStringLiteral("h"))
        return QCoreApplication::translate("UnitCatalog", "h");
    if (canonicalName == QStringLiteral("day"))
        return QCoreApplication::translate("UnitCatalog", "day");
    if (canonicalName == QStringLiteral("week"))
        return QCoreApplication::translate("UnitCatalog", "week");
    if (canonicalName == QStringLiteral("month"))
        return QCoreApplication::translate("UnitCatalog", "month");
    if (canonicalName == QStringLiteral("year"))
        return QCoreApplication::translate("UnitCatalog", "year");
    if (canonicalName == QStringLiteral("A"))
        return QCoreApplication::translate("UnitCatalog", "A");
    if (canonicalName == QStringLiteral("K"))
        return QCoreApplication::translate("UnitCatalog", "K");
    if (canonicalName == QStringLiteral("L"))
        return QCoreApplication::translate("UnitCatalog", "L");
    if (canonicalName == QStringLiteral("rad"))
        return QCoreApplication::translate("UnitCatalog", "rad");
    if (canonicalName == QStringLiteral("N"))
        return QCoreApplication::translate("UnitCatalog", "N");
    if (canonicalName == QStringLiteral("J"))
        return QCoreApplication::translate("UnitCatalog", "J");
    if (canonicalName == QStringLiteral("W"))
        return QCoreApplication::translate("UnitCatalog", "W");
    if (canonicalName == QStringLiteral("Pa"))
        return QCoreApplication::translate("UnitCatalog", "Pa");
    if (canonicalName == QStringLiteral("Hz"))
        return QCoreApplication::translate("UnitCatalog", "Hz");
    if (canonicalName == QStringLiteral("C"))
        return QCoreApplication::translate("UnitCatalog", "C");
    if (canonicalName == QStringLiteral("V"))
        return QCoreApplication::translate("UnitCatalog", "V");
    return canonicalName;
}

} // namespace qds::core
