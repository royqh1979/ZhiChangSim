#pragma once

#include <QtGlobal>

namespace qds_checkpoint_profile {

inline quint64 captures = 0;
inline quint64 cachedRestores = 0;
inline quint64 fullReplays = 0;
inline quint64 evictions = 0;
inline quint64 replayedSteps = 0;
inline quint64 lastCheckpointBytes = 0;

inline void reset()
{
    captures = 0;
    cachedRestores = 0;
    fullReplays = 0;
    evictions = 0;
    replayedSteps = 0;
    lastCheckpointBytes = 0;
}

} // namespace qds_checkpoint_profile
