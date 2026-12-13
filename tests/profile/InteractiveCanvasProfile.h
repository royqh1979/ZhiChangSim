#pragma once

#include <QtGlobal>

namespace qds_interactive_canvas_profile {

inline quint64 valueUpdates = 0;
inline quint64 geometryChanges = 0;
inline quint64 paints = 0;

inline void reset()
{
    valueUpdates = 0;
    geometryChanges = 0;
    paints = 0;
}

} // namespace qds_interactive_canvas_profile
