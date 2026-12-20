#pragma once

#include "protocol/Notice.h"

#include <QString>

namespace highraven
{

// The simple style of a notice (docs/collector.md, "Notifications"):
//
//   Needs input: Fix the tray icon
//   Should I merge it? (example/shop, laptop)
//
// Only what shows a notice turns it into text. Everything before that passes its fields on.

// What the first line begins with: "Needs input". Empty for a kind that this version does not know.
QString noticeHeading(const QString &kind);
// The first line.
QString noticeTitle(const Notice &notice);
// The second: the question, when there is one, and where.
QString noticeBody(const Notice &notice);
// "example/shop, laptop".
QString noticePlace(const Notice &notice);

} // namespace highraven
