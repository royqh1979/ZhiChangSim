#include "LookupChoicePresentation.h"

QString lookupChoiceDisplayText(const qds::core::LookupAlternatives &alternatives,
    const qds::core::LookupAlternative &choice)
{
    bool duplicate = false;
    for (const qds::core::LookupAlternative &candidate : alternatives.choices()) {
        if (candidate.choiceKey() != choice.choiceKey() && candidate.displayName() == choice.displayName()) {
            duplicate = true;
            break;
        }
    }
    return duplicate
        ? choice.displayName() + QStringLiteral(" [") + choice.choiceKey() + QStringLiteral("]")
        : choice.displayName();
}
