#include "RunInputTooltip.h"

#include "LookupChoicePresentation.h"

#include <QCoreApplication>

using namespace qds::core;

QString runInputToolTip(const SimulationRun &run, const Document *document, const QColor &differenceColor)
{
    QStringList literalLines;
    int literalCount = 0;
    for (const RunVariableInfo &variable : run.variables()) {
        if (!variable.inputKind())
            continue;
        const std::optional<double> value = run.literalValue(variable.nameKey());
        if (!value)
            continue;
        ++literalCount;
        if (literalLines.size() >= 30)
            continue;
        QString line = variable.displayName().toHtmlEscaped() + QStringLiteral(" = ")
            + QString::number(*value, 'g', 15);
        const auto *element = document ? document->findByNameKey(variable.nameKey()) : nullptr;
        const std::optional<double> current = element
            && document->scalarLiteralTargetKind(element->id()) == variable.inputKind()
            ? document->scalarLiteralTargetValue(element->id()) : std::nullopt;
        if (current && *current != *value) {
            line = QStringLiteral("<span style=\"color:%1\">%2 (current: %3)</span>")
                .arg(differenceColor.name(), line, QString::number(*current, 'g', 15));
        } else if (document && (!element || !current)) {
            line += QCoreApplication::translate("RunInputTooltip", " (unavailable)");
        }
        literalLines.push_back(line);
    }

    QStringList lookupLines;
    for (const SimulationRunLookupChoice &choice : run.lookupChoices()) {
        if (lookupLines.size() >= 30)
            continue;
        const auto *currentLookup = document
            ? dynamic_cast<const Lookup *>(document->findByNameKey(choice.lookupNameKey)) : nullptr;
        const LookupAlternative *recordedChoice = currentLookup
            ? currentLookup->alternatives().find(choice.choiceKey) : nullptr;
        const QString choiceName = recordedChoice
            ? lookupChoiceDisplayText(currentLookup->alternatives(), *recordedChoice) : choice.choiceDisplayName;
        QString line = choice.lookupDisplayName.toHtmlEscaped() + QStringLiteral(" = ")
            + choiceName.toHtmlEscaped();
        if (currentLookup && !recordedChoice) {
            line += QCoreApplication::translate("RunInputTooltip", " (unavailable)");
        } else if (currentLookup) {
            const LookupAlternative *current = currentLookup->alternatives().defaultAlternative();
            if (current && current->choiceKey() != choice.choiceKey) {
                const QString currentName = lookupChoiceDisplayText(currentLookup->alternatives(), *current)
                    .toHtmlEscaped();
                line = QStringLiteral("<span style=\"color:%1\">%2 (current: %3)</span>")
                    .arg(differenceColor.name(), line, currentName);
            }
        }
        lookupLines.push_back(line);
    }

    if (literalCount == 0 && run.lookupChoices().isEmpty())
        return QCoreApplication::translate("RunInputTooltip", "No fixed inputs");
    QString result = QStringLiteral("<b>%1</b>").arg(run.name().toHtmlEscaped());
    if (!literalLines.isEmpty())
        result += QStringLiteral("<br>") + literalLines.join(QStringLiteral("<br>"));
    if (!run.lookupChoices().isEmpty()) {
        result += QStringLiteral("<br><b>") + QCoreApplication::translate("RunInputTooltip", "Lookup parameters") + QStringLiteral("</b>");
        if (!lookupLines.isEmpty())
            result += QStringLiteral("<br>") + lookupLines.join(QStringLiteral("<br>"));
    }
    const int omitted = literalCount - literalLines.size() + run.lookupChoices().size() - lookupLines.size();
    if (omitted > 0)
        result += QStringLiteral("<br>") + QCoreApplication::translate("RunInputTooltip", "... and %1 more inputs").arg(omitted);
    return result;
}
