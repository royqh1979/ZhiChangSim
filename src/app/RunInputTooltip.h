#pragma once

#include <core/Document.h>
#include <core/simulation/Simulation.h>

#include <QColor>
#include <QString>

QString runInputToolTip(const qds::core::SimulationRun &run, const qds::core::Document *document,
    const QColor &differenceColor);
