#pragma once

#include "protocol/Notice.h"

#include <QString>

namespace highraven
{

// A notice as text (docs/collector.md, "Notifications"). Only what shows a notice turns it into
// text. Everything before that passes its fields on.

// The status in words: "Needs input", or "Needs approval" when that is the reason. Empty for a kind
// that this version does not know.
QString noticeHeading(const QString &kind, const QString &reason = {});
// The question, why it failed, or which pull request it is about and why.
QString noticeAbout(const Notice &notice);
// What a notification says, where the project counts most:
//
//   shop
//   Fix the tray icon
//   Should I merge it?
//
// The project goes without its owner, and the computer is left out. The phone apps have the same
// (tests/cases/notice.json).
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
// What a status is about: "#8: conflict", "fix-login: not pushed". Empty when there is nothing to
// add to its name.
QString statusReason(const WorkStatus &status);

} // namespace highraven
