#pragma once

#include <QJsonObject>

namespace highraven
{

// Up to version 1.14 a filter had the agent's "state" beside the "status", a list could be grouped
// by either, and a session layout chose how each one shows. Now one status says both
// (docs/design.md, "Settings of earlier versions"). The cases of filters and groups are in
// tests/cases/old_settings.json, for the phone apps too.

// The filter with its state as the status. A status that was chosen beside it stays, and the state
// goes, unless it names only what is no status any more.
QJsonObject withOneStatus(QJsonObject filter);

// The settings of a panel, with its filter and its groups by the status alone.
QJsonObject panelWithOneStatus(QJsonObject settings);

// The choices of a session layout, with one for the status: a circle and a label where the two had
// different ones. A title after the status is on a line of its own, or beside the status where the
// line above it would be empty at the left.
QJsonObject layoutWithOneStatus(QJsonObject choices);

// The choices of a session layout, which says whether the progress has its text. Until December
// 2026 the numbers in the first line never had it, so a layout with them and no such choice goes
// without.
QJsonObject layoutWithTextChoice(QJsonObject choices);

} // namespace highraven
