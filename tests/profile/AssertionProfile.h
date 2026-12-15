#pragma once

#include <QtGlobal>

namespace qds_assertion_profile {

inline quint64 checks = 0;
inline quint64 boundaryComparisons = 0;
inline quint64 preconditionEvaluations = 0;
inline quint64 consequenceEvaluations = 0;

inline void reset()
{
    checks = 0;
    boundaryComparisons = 0;
    preconditionEvaluations = 0;
    consequenceEvaluations = 0;
}

} // namespace qds_assertion_profile
