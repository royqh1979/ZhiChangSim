#pragma once

#include <core/Lookup.h>

#include <QString>

QString lookupChoiceDisplayText(const qds::core::LookupAlternatives &alternatives,
    const qds::core::LookupAlternative &choice);
