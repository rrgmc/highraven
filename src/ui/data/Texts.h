#pragma once

#include "protocol/Activity.h"
#include "protocol/Attention.h"
#include "protocol/ForgeTrouble.h"
#include "protocol/Hours.h"
#include "protocol/SessionFilter.h"
#include "protocol/Usage.h"
#include "ui/data/CollectorData.h"

#include <QDate>
#include <QString>

#include <optional>

// How the UI writes what the collector says: short, and the same in every panel.
namespace highraven
{
}

namespace highraven::texts
{

QString state(SessionState state); // "Needs you"
// Also "May need you", for a guess, and "Needs approval".
QString state(const Session &session);
QString status(SessionStatus::Kind kind);  // "Finished", of a group or a filter
QString statusValue(const QString &value); // one of a filter: also "Needs approval"
QString hiddenStatus();                    // "Hidden", of the archived sessions
QString status(const Session &session);    // also as state() has it
QString agent(const QString &agent);       // "Claude Code"
QString app(const QString &agent);         // "Claude", its own app or page
QString uncategorized();                   // the name of no category
QString count(qint64 count);               // of tokens: "870", "9.5k", "252k", "1.3M"
QString percent(qint64 part, qint64 all);  // "42%"

// Over something that was loaded and is not live now: why, and the time that it is from.
QString notLive(const CollectorData &data, Time now);

// How long ago, or how long.
QString age(Time then, Time now); // "now", "3 min", "2 h", "5 d"
// When a notice came: how long ago, and from 6 hours on the time of day, since several in a row
// would say the same then.
QString noticeTime(Time then, Time now);
QString duration(qint64 seconds); // "0 min", "45 min", "1 h 5 min"
QString silence(qint64 seconds);  // "20 s", "2 min"
// "<1 min", "~3 min", "~1 h 5 min". Below 0 it is overdue by so much: "+5 min". "overdue" for 0,
// when nobody knows by how much.
QString timeLeft(int seconds);
QString overdue(int seconds); // the same in full: "Overdue by 5 min", or "Overdue"
// Rough, for a guess: "~20–60 min", "~40 min–3 h", "~1–3 h", or "<60 min" from less than a minute.
QString rangeLeft(int least, int most);
QString leastLeft(int seconds);   // the same with ">3 min", ">1 h 5 min": more may follow
QString waitLeft(int seconds);    // "∞ + 3 min": it begins after a wait without a known end

// On this computer's clock.
QDate dayOf(Time time);
QString clock(Time time);            // "14:32"
QString moment(Time time, Time now); // "14:32", or with its day when that is another one
QString day(QDate day, QDate today); // "Today", "Yesterday", "Monday, December 14"
QString fullMoment(Time time);       // for a tooltip

// Of a time to come: "14:00", "Sat 15:00", or with its date when that is further away.
QString momentAhead(Time time, Time now);

// How much of an account's plan is used.
QString usageLimit(const UsageLimit &limit);        // "5 hours", "Week · Fable"
QString startsAgain(Time time, Time now);           // "starts again at 14:00, in 2 h"
QString usageOf(const UsageLimit &limit, Time now); // "24% used, starts again at 14:00, in 2 h"
QString readAgo(Time then, Time now);               // "read 4 min ago"
// How busy a computer is.
QString cpu();                               // "CPU"
QString memory();                            // "Memory"
QString shortMemory();                       // "RAM", where there is little room
QString share(const std::optional<int> &of); // "24%", or "unknown"
// "No answer"
QString usageTrouble(UsageReading::Trouble trouble, const QString &agent);

// After the title of a session with news: "New".
QString newBadge();
// Of a session that I renamed: "Renamed, was “Fix the cart”".
QString renamed(const Session &session);
// In full: "New since you last looked".
QString unseen();
// The same with the time of the oldest of it: "New since you last looked (news from 14:02)".
QString unseen(Time since, Time now);

// What I say of a session by hand, in the words of the collector's list.
// The name of a level; "" is the default one. One that is not in the list has its ID as words.
QString level(const AttentionChoices &choices, const QString &id);
QString switchName(const AttentionChoices &choices, const QString &id);
QString lasting(Time since, Time now); // "for 12 days", or "since just now"
// "On Hold for 12 days: waits for the design team"
QString attention(const AttentionChoices &choices, const SessionAttention &attention, Time now);

// "working, shop, not ended": the short form of a filter, for a panel's header.
// Projects have their short names, unless they are wanted in full, as for a tooltip.
enum class ProjectNames { Short, Full };
QString filter(const SessionFilter &filter, const AttentionChoices &choices,
               ProjectNames projects = ProjectNames::Short);
// The same, value by value.
struct FilterPart {
    QString text;
    bool isLeftOut = false;
    // Where it comes from, as the filter has it. Null for one that is no value of a field.
    SessionFilter::Field SessionFilter::*field = nullptr;
    QString value = {};

    bool operator==(const FilterPart &) const = default;
};
QList<FilterPart> filterParts(const SessionFilter &filter, const AttentionChoices &choices,
                              ProjectNames projects = ProjectNames::Short);
QString joined(const QList<FilterPart> &parts);
QString activeNow();                      // a session in which something happens now, in a filter
QString maxAge(std::chrono::seconds age); // "last 24 h"

// What an Hours panel counts as time: "Working and waiting for my answer (30 min a wait at most),",
// ready to go on with the sessions that it is of.
QString counted(const HoursCount &count);

// "waits on CI", "2 subagents", for a session in the background. Empty otherwise.
QString background(int subagents, const QString &waitPr, bool otherWork);
// What a session of this agent needs, so that it can be opened from here.
QString howToOpen(const QString &agent);
// "1 needs input", "3 need input".
QString needInput(int count);
// "1 session", "12 sessions".
QString sessions(int count);
// For the header of a panel: "12 · 3 need input". Empty with none.
QString counts(int all, int needInput);
// "2 possibly stuck".
QString possiblyStuck(int count);
// "claude-opus-5-6, medium effort". Empty when the model is not known.
QString model(const Tokens &tokens);
// Until when the cache is warm, or what the next prompt costs since it went cold. Empty when that
// is not known, while a turn uses it, and once the session has ended.
QString cacheNote(const Session &session, Time now);
// Which token does not work, what that means and when it is tried again, in sentences.
QString forgeTrouble(const ForgeTrouble &trouble, Time now);
// "May need you", for an entry whose state is a guess.
QString state(const Activity &entry);
// What happened, in a few words: "Started", "was working", "Asked: Which one?".
QString activity(const Activity &entry);
// What a notice was about, where everything is a notice: "Needs input".
QString notice(const Activity &entry);
// Of a change of state, what there is to say besides the two states: "waits on CI". Mostly empty.
QString reason(const Activity &entry);
// How long a question waited for me: "waited 26 s".
QString waited(qint64 seconds);
// Between what is new in a timeline and what I have seen.
QString lookedHere();
// "5 turns, waited for you 3 times".
QString turnsOfDay(int turns, int waits);

} // namespace highraven::texts

namespace highraven
{

// How a session spent its life until `now`: the collector counted up to when it told us.
WorkTimes timesAt(const KnownSession &known, Time now);

} // namespace highraven
