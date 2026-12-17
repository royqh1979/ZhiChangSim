#pragma once

#include <core/Document.h>
#include <core/Validation.h>
#include <io/DocumentFile.h>

#include <QJsonArray>
#include <QJsonObject>

namespace qds::ai {

QJsonObject elementToJson(const core::ElementSnapshot &data);
bool elementFromJson(const QJsonObject &object, core::ElementSnapshot *data, QString *error);
QJsonObject projectionToJson(const core::ElementViewSnapshot &data);
bool projectionFromJson(const QJsonObject &object, core::ElementViewSnapshot *data, QString *error);
QJsonObject simulationSettingsToJson(const core::SimulationSettings &settings);
bool simulationSettingsFromJson(const QJsonObject &object, core::SimulationSettings *settings, QString *error);
QJsonObject interactiveSettingsToJson(const core::InteractiveSimulationSettings &settings);
QJsonObject monteCarloSettingsToJson(const core::MonteCarloSettings &settings);
bool monteCarloSettingsFromJson(const QJsonObject &object, core::MonteCarloSettings *settings, QString *error);
QJsonObject workspaceToJson(const io::Workspace &workspace);
bool workspaceFromJson(const QJsonObject &object, io::Workspace *workspace, QString *error);
QJsonObject issueToJson(const core::ModelIssue &issue);
QJsonArray issuesToJson(const QVector<core::ModelIssue> &issues);
QString idString(quint64 id);
quint64 idValue(const QJsonValue &value);

} // namespace qds::ai
