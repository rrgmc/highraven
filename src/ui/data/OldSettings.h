#pragma once

#include <QJsonObject>

namespace highraven
{

// Up to version 1.14 a filter had the agent's "state" beside the "status", and a list could be
// grouped by either. Now one status says both (docs/design.md, "Settings of earlier versions").
// The cases are in tests/cases/old_settings.json, for the phone apps too.

// The filter with its state as the status. A status that was chosen beside it stays, and the state
// goes, unless it names only what is no status any more.
QJsonObject withOneStatus(QJsonObject filter);

// The settings of a panel, with its filter and its groups by the status alone.
QJsonObject panelWithOneStatus(QJsonObject settings);

} // namespace highraven
