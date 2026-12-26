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
// The second: the question, or which pull request it is about and why, and where.
QString noticeBody(const Notice &notice);
// The second line without the place: the question, why it failed, or which pull request it is about
// and why.
QString noticeAbout(const Notice &notice);
// Of a notification that has a title, a subtitle and a text, and where the project counts most:
//
//   shop
//   Fix the tray icon
//   Should I merge it?
//
// The project goes without its owner, and the computer is left out.
struct NoticeLines {
    QString title;
    QString subtitle; // empty without a project
    QString text;

    bool operator==(const NoticeLines &) const = default;
};
// `showsStatus` is whether a picture beside the text shows the status. Only then a question goes
// without its "Needs input".
NoticeLines noticeLines(const Notice &notice, bool showsStatus);
// "shop" of "example/shop".
QString projectShortName(const QString &project);
// What a session asks: its question, or that it has a plan to approve. Empty for any other wait.
// `reason` is as in Needs.
QString askedText(const QString &reason, const QString &question);
// Why a turn failed, and until when: "5-hour limit, resets at 07:00". The time is this machine's.
// Empty for a reason that this version does not know.
QString failureText(const Failure &failure, Time now);
// "example/shop, laptop".
QString noticePlace(const Notice &notice);
// What a status is about: "#8: conflict", "fix-login: not pushed". Empty when there is nothing to
// add to its name.
QString statusReason(const SessionStatus &status);

} // namespace highraven
