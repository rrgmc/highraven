#include "ui/data/Texts.h"

#include "protocol/NoticeText.h"
#include "protocol/PullRequestUrl.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QLocale>

#include <algorithm>

namespace highraven::texts
{

using namespace Qt::StringLiterals;

namespace
{

QString tr(const char *text)
{
    return QCoreApplication::translate("Texts", text);
}

constexpr qint64 kMinute = 60;
constexpr qint64 kHour = 60 * kMinute;
constexpr qint64 kDay = 24 * kHour;

QDateTime local(Time time)
{
    return QDateTime::fromMSecsSinceEpoch(time.time_since_epoch().count());
}

// Names of days and months stand in the middle of our own words, so they are in their language.
// Whole dates and numbers are as the system writes them.
QLocale words()
{
    return QLocale(QLocale::English, QLocale::UnitedStates);
}

// One decimal, rounded down, and none when it is zero.
QString oneDecimal(qint64 value, qint64 unit)
{
    const qint64 tenths = value * 10 / unit;
    return tenths % 10 == 0 ? QString::number(tenths / 10)
                            : u"%1.%2"_s.arg(tenths / 10).arg(tenths % 10);
}

template <typename NameOf>
void addField(QList<FilterPart> &parts, const SessionFilter &filter,
              SessionFilter::Field SessionFilter::*field, NameOf nameOf)
{
    for (const QString &value : (filter.*field).include)
        parts.append({nameOf(value), false, field, value});
    for (const QString &value : (filter.*field).exclude)
        parts.append({nameOf(value), true, field, value});
}

// "on_hold" as "On hold": better than nothing for one that the list does not have.
QString asWords(QString id)
{
    id.replace(u'_', u' ');
    return id.left(1).toUpper() + id.mid(1);
}

} // namespace

QString state(SessionState state)
{
    switch (state) {
    case SessionState::Idle:
        return tr("Idle");
    case SessionState::Working:
        return tr("Working");
    case SessionState::NeedsInput:
        return tr("Needs you");
    case SessionState::Background:
        return tr("Background");
    case SessionState::Finished:
        return tr("Finished");
    case SessionState::Error:
        return tr("Failed");
    case SessionState::Ended:
        return tr("Ended");
    case SessionState::Unknown:
        break;
    }
    return tr("Unknown");
}

QString state(const Session &session)
{
    return session.mayNeedInput()    ? tr("May need you")
           : session.needsApproval() ? tr("Needs approval")
                                     : state(session.state);
}

QString status(SessionStatus::Kind kind)
{
    using Kind = SessionStatus::Kind;
    switch (kind) {
    case Kind::NeedsYou:
        return state(SessionState::NeedsInput);
    case Kind::Failed:
        return state(SessionState::Error);
    case Kind::Working:
        return state(SessionState::Working);
    case Kind::Background:
        return state(SessionState::Background);
    case Kind::Waiting:
        return tr("Waiting");
    case Kind::Finished:
        return state(SessionState::Finished);
    case Kind::Idle:
        return state(SessionState::Idle);
    case Kind::SetAside:
        return tr("Set aside");
    case Kind::Ended:
        return state(SessionState::Ended);
    case Kind::Unknown:
        break;
    }
    return state(SessionState::Unknown);
}

QString statusValue(const QString &value)
{
    if (value.compare(QLatin1StringView(kNeedsApproval), Qt::CaseInsensitive) == 0)
        return tr("Needs approval");
    const auto known = statusKindFromText(value);
    return known ? status(*known) : value;
}

QString hiddenStatus()
{
    return tr("Hidden");
}

QString status(const Session &session)
{
    const SessionStatus::Kind kind = session.status.kind;
    return kind == SessionStatus::Kind::NeedsYou ? state(session) : status(kind);
}

QString state(const Activity &entry)
{
    return entry.isInferred && entry.state == SessionState::NeedsInput ? tr("May need you")
                                                                       : state(entry.state);
}

QString agent(const QString &agent)
{
    if (agent == "claude"_L1)
        return u"Claude Code"_s;
    if (agent == "gemini"_L1)
        return u"Gemini CLI"_s;
    return agent.left(1).toUpper() + agent.mid(1);
}

QString app(const QString &agent)
{
    return agent == "claude"_L1 ? u"Claude"_s : texts::agent(agent);
}

QString howToOpen(const QString &agent)
{
    if (agent == "claude"_L1)
        return tr("needs Remote Control: type %1 in the session").arg("/remote-control"_L1);
    return {};
}

QString uncategorized()
{
    return tr("Uncategorized");
}

QString count(qint64 count)
{
    if (count < 1000)
        return QString::number(count);
    if (count < 10000)
        return oneDecimal(count, 1000) + "k"_L1;
    if (count < 1000000)
        return QString::number(count / 1000) + "k"_L1;
    if (count < 10000000)
        return oneDecimal(count, 1000000) + "M"_L1;
    return QString::number(count / 1000000) + "M"_L1;
}

QString percent(qint64 part, qint64 all)
{
    return u"%1%"_s.arg(all > 0 ? std::clamp<qint64>(part * 100 / all, 0, 100) : 0);
}

QString age(Time then, Time now)
{
    if (!isSet(then))
        return {};
    // A little in the future is another computer's clock.
    const qint64 seconds =
        std::max<qint64>(0, std::chrono::duration_cast<std::chrono::seconds>(now - then).count());
    if (seconds < kMinute)
        return tr("now");
    if (seconds < kHour)
        return tr("%1 min").arg(seconds / kMinute);
    if (seconds < 2 * kDay)
        return tr("%1 h").arg(seconds / kHour);
    return tr("%1 d").arg(seconds / kDay);
}

QString noticeTime(Time then, Time now)
{
    return now - then < std::chrono::hours(6) ? age(then, now) : clock(then);
}

QString duration(qint64 seconds)
{
    const qint64 minutes = std::max<qint64>(0, seconds) / kMinute;
    if (minutes < 60)
        return tr("%1 min").arg(minutes);
    if (minutes % 60 == 0)
        return tr("%1 h").arg(minutes / 60);
    return tr("%1 h %2 min").arg(minutes / 60).arg(minutes % 60);
}

QString silence(qint64 seconds)
{
    return seconds < 2 * kMinute ? tr("%1 s").arg(seconds) : duration(seconds);
}

QString timeLeft(int seconds)
{
    if (seconds < 0)
        return u'+' + duration(qint64(kMinute) - 1 - seconds);
    if (seconds == 0)
        return tr("overdue");
    if (seconds < kMinute)
        return tr("<1 min");
    return u'~' + duration(seconds + kMinute - 1);
}

QString overdue(int seconds)
{
    return seconds < 0 ? tr("Overdue by %1").arg(duration(qint64(kMinute) - 1 - seconds))
                       : tr("Overdue");
}

QString rangeLeft(int least, int most)
{
    // The longer, the rounder: the least down, and the most up.
    const auto stepOf = [](int minutes) { return minutes < 10 ? 1 : minutes < 60 ? 5 : 10; };
    int from = std::max(0, least) / int(kMinute);
    from -= from % stepOf(from);
    const bool isInHours = most > 2 * kHour;
    int to = 0;
    if (isInHours) {
        to = int((most + kHour - 1) / kHour);
    } else {
        to = int((most + kMinute - 1) / kMinute);
        const int step = stepOf(to);
        to = (to + step - 1) / step * step;
    }
    const QString until = isInHours ? tr("%1 h").arg(to) : tr("%1 min").arg(to);
    if (from == 0)
        return u'<' + until;
    if (!isInHours)
        return from >= to ? u'~' + until : u"~%1–%2"_s.arg(from).arg(until);
    if (from < 60)
        return u"~%1–%2"_s.arg(tr("%1 min").arg(from), until);
    return from / 60 >= to ? u'~' + until : u"~%1–%2"_s.arg(from / 60).arg(until);
}

QString leastLeft(int seconds)
{
    return seconds < kMinute ? timeLeft(seconds) : u'>' + duration(seconds);
}

QString waitLeft(int seconds)
{
    return u"∞ + "_s + (seconds < kMinute ? timeLeft(seconds) : duration(seconds + kMinute - 1));
}

QDate dayOf(Time time)
{
    return local(time).date();
}

QString clock(Time time)
{
    return isSet(time) ? local(time).toString(u"HH:mm"_s) : QString();
}

QString moment(Time time, Time now)
{
    if (!isSet(time) || dayOf(time) == dayOf(now))
        return clock(time);
    return u"%1 %2"_s.arg(words().toString(dayOf(time), u"MMM d"_s), clock(time));
}

QString momentAhead(Time time, Time now)
{
    if (dayOf(time) == dayOf(now))
        return clock(time);
    // Seven days ahead has the name of today.
    if (dayOf(now).daysTo(dayOf(time)) < 7)
        return u"%1 %2"_s.arg(words().toString(dayOf(time), u"ddd"_s), clock(time));
    return moment(time, now);
}

QString usageLimit(const UsageLimit &limit)
{
    constexpr int hour = 60;
    constexpr int day = 24 * hour;
    const int minutes = limit.minutes;
    const auto several = [](int count, const char *one, const char *many) {
        return count == 1 ? tr(one) : tr(many).arg(count);
    };
    const QString name = minutes <= 0               ? limit.name
                         : minutes == 7 * day       ? tr("Week")
                         : minutes % (7 * day) == 0 ? tr("%1 weeks").arg(minutes / (7 * day))
                         : minutes % day == 0       ? several(minutes / day, "Day", "%1 days")
                         : minutes % hour == 0      ? several(minutes / hour, "Hour", "%1 hours")
                                                    : tr("%1 min").arg(minutes);
    return limit.scope.isEmpty() ? name : name + QStringLiteral(" \u00B7 ") + limit.scope;
}

QString startsAgain(Time time, Time now)
{
    if (dayOf(time) != dayOf(now))
        return tr("starts again on %1").arg(momentAhead(time, now));
    return tr("starts again at %1, in %2")
        .arg(clock(time),
             duration(std::chrono::duration_cast<std::chrono::seconds>(time - now).count()));
}

QString usageOf(const UsageLimit &limit, Time now)
{
    switch (limit.shownAt(now)) {
    case UsageLimit::Shown::Used:
        return isSet(limit.resetsAt)
                   ? tr("%1% used, %2").arg(*limit.used).arg(startsAgain(limit.resetsAt, now))
                   : tr("%1% used").arg(*limit.used);
    case UsageLimit::Shown::StartedAgain:
        return (dayOf(limit.resetsAt) == dayOf(now) ? tr("started again at %1, not read since")
                                                    : tr("started again on %1, not read since"))
            .arg(moment(limit.resetsAt, now));
    case UsageLimit::Shown::Unknown:
        break;
    }
    return tr("unknown");
}

QString readAgo(Time then, Time now)
{
    return now - then < std::chrono::minutes(1) ? tr("read just now")
                                                : tr("read %1 ago").arg(age(then, now));
}

QString cpu()
{
    return tr("CPU");
}

QString memory()
{
    return tr("Memory");
}

QString shortMemory()
{
    return tr("RAM");
}

QString share(const std::optional<int> &of)
{
    return of ? tr("%1%").arg(*of) : tr("unknown");
}

QString usageTrouble(UsageReading::Trouble trouble, const QString &agent)
{
    switch (trouble) {
    case UsageReading::Trouble::NoPlan:
        return tr("No plan with limits");
    case UsageReading::Trouble::Unreadable:
        return tr("%1's answer cannot be read").arg(texts::agent(agent));
    case UsageReading::Trouble::None:
    case UsageReading::Trouble::NoAnswer:
        break;
    }
    return tr("No answer");
}

QString notLive(const CollectorData &data, Time now)
{
    const QString from = moment(data.asOf(), now);
    switch (data.client().state()) {
    case CollectorClient::State::Paused:
        return tr("Paused. This is from %1.").arg(from);
    case CollectorClient::State::Connecting:
    case CollectorClient::State::Connected: // and loading
        return tr("Connecting to %1. This is from %2.").arg(data.collectorName(), from);
    default:
        return tr("%1 does not answer. This is from %2.").arg(data.collectorName(), from);
    }
}

QString day(QDate day, QDate today)
{
    if (day == today)
        return tr("Today");
    if (day.addDays(1) == today)
        return tr("Yesterday");
    return words().toString(day, day.year() == today.year() ? u"dddd, MMMM d"_s
                                                            : u"dddd, MMMM d, yyyy"_s);
}

QString fullMoment(Time time)
{
    return isSet(time) ? QLocale().toString(local(time), QLocale::ShortFormat) : tr("unknown");
}

QString activeNow()
{
    return tr("Active now");
}

QString maxAge(std::chrono::seconds age)
{
    const qint64 seconds = age.count();
    if (seconds <= 0)
        return tr("any time");
    if (seconds % kDay == 0 && seconds > kDay)
        return tr("last %1 d").arg(seconds / kDay);
    if (seconds % kHour == 0)
        return tr("last %1 h").arg(seconds / kHour);
    return tr("last %1 min").arg(std::max<qint64>(1, seconds / kMinute));
}

QString level(const AttentionChoices &choices, const QString &id)
{
    const auto known = std::ranges::find_if(choices.levels, [&id](const AttentionChoice &one) {
        return id.isEmpty() ? one.isDefault : one.id == id;
    });
    if (known != choices.levels.end() && !known->name.isEmpty())
        return known->name;
    return id.isEmpty() ? tr("(no level)") : asWords(id);
}

QString switchName(const AttentionChoices &choices, const QString &id)
{
    const AttentionChoice *known = choices.switchOf(id);
    return known && !known->name.isEmpty() ? known->name : asWords(id);
}

QString newBadge()
{
    return tr("New");
}

QString renamed(const Session &session)
{
    return session.originalTitle.isEmpty() ? tr("Renamed, had no title")
                                           : tr("Renamed, was \"%1\"").arg(session.originalTitle);
}

QString unseen()
{
    return tr("New since you last looked");
}

// Not "at 14:02", which would read as the time when I looked.
QString unseen(Time since, Time now)
{
    return tr("%1 (news from %2)").arg(unseen(), moment(since, now));
}

QString lasting(Time since, Time now)
{
    if (!isSet(since))
        return {};
    const auto several = [](qint64 count, const char *one, const char *many) {
        return count == 1 ? tr(one) : tr(many).arg(count);
    };
    const qint64 seconds = std::chrono::duration_cast<std::chrono::seconds>(now - since).count();
    if (seconds < kMinute) // or a little in the future, by another computer's clock
        return tr("since just now");
    if (seconds < kHour)
        return several(seconds / kMinute, "for 1 minute", "for %1 minutes");
    if (seconds < kDay)
        return several(seconds / kHour, "for 1 hour", "for %1 hours");
    return several(seconds / kDay, "for 1 day", "for %1 days");
}

QString attention(const AttentionChoices &choices, const SessionAttention &attention, Time now)
{
    QString text = level(choices, attention.level);
    if (const QString lasts = lasting(attention.since, now); !lasts.isEmpty())
        text += u' ' + lasts;
    const QString note = attention.note.simplified();
    return note.isEmpty() ? text : text + u": "_s + note;
}

QString filter(const SessionFilter &filter, const AttentionChoices &choices, ProjectNames projects)
{
    return joined(filterParts(filter, choices, projects));
}

QString joined(const QList<FilterPart> &parts)
{
    QStringList texts;
    for (const FilterPart &part : parts)
        texts << (part.isLeftOut ? tr("not %1").arg(part.text) : part.text);
    return texts.join(", "_L1);
}

QList<FilterPart> filterParts(const SessionFilter &filter, const AttentionChoices &choices,
                              ProjectNames projects)
{
    const auto asIs = [](const QString &value) { return value.isEmpty() ? tr("none") : value; };
    QList<FilterPart> parts;
    addField(parts, filter, &SessionFilter::status,
             [](const QString &value) { return statusValue(value).toLower(); });
    addField(parts, filter, &SessionFilter::category, [](const QString &value) {
        return value.isEmpty() ? uncategorized().toLower() : value;
    });
    addField(parts, filter, &SessionFilter::project, [&](const QString &value) {
        return asIs(projects == ProjectNames::Full ? value : projectShortName(value));
    });
    addField(parts, filter, &SessionFilter::machine, asIs);
    addField(parts, filter, &SessionFilter::account, asIs);
    addField(parts, filter, &SessionFilter::agent,
             [](const QString &value) { return agent(value); });
    addField(parts, filter, &SessionFilter::attention,
             [&choices](const QString &value) { return level(choices, value); });
    addField(parts, filter, &SessionFilter::switches,
             [&choices](const QString &value) { return switchName(choices, value); });
    addField(parts, filter, &SessionFilter::active, [](const QString &value) {
        return value == QLatin1StringView(kActiveNow) ? activeNow().toLower() : value;
    });
    if (filter.maxAge.count() > 0)
        parts.append({maxAge(filter.maxAge), false});
    return parts;
}

QString counted(const HoursCount &count)
{
    QStringList parts{count.waiting ? tr("Working and waiting for my answer") : tr("Working")};
    if (count.waiting && count.longestWait.count() > 0) {
        parts << tr("a wait for %1 at most").arg(duration(count.longestWait.count()));
    }
    if (!count.background)
        parts << tr("not while only subagents or its own tasks run");
    return parts.join(", "_L1) + u',';
}

QString background(int subagents, const QString &waitPr, bool otherWork)
{
    QStringList parts;
    if (subagents > 0)
        parts << (subagents == 1 ? tr("1 subagent") : tr("%1 subagents").arg(subagents));
    if (otherWork)
        parts << tr("a background task");
    if (waitPr == QLatin1StringView(kWaitOnCi) || waitPr == QLatin1StringView(kWaitOnRun))
        parts << tr("waits on CI");
    else if (!waitPr.isEmpty())
        parts << tr("waits on CI of %1").arg("#"_L1 + waitPr.section(u'/', -1));
    return parts.join(", "_L1);
}

QString needInput(int count)
{
    return count == 1 ? tr("1 needs input") : tr("%1 need input").arg(count);
}

QString sessions(int count)
{
    return count == 1 ? tr("1 session") : tr("%1 sessions").arg(count);
}

QString counts(int all, int needInput)
{
    if (all == 0)
        return {};
    const QString count = QString::number(all);
    return needInput > 0 ? count + u" · "_s + texts::needInput(needInput) : count;
}

QString possiblyStuck(int count)
{
    return tr("%1 possibly stuck").arg(count);
}

QString model(const Tokens &tokens)
{
    return tokens.model.isEmpty() || tokens.effort.isEmpty()
               ? tokens.model
               : tr("%1, %2 effort").arg(tokens.model, tokens.effort);
}

QString cacheNote(const Session &session, Time now)
{
    if (!session.cache || session.state == SessionState::Working ||
        session.state == SessionState::Ended)
        return {};
    const ContextCache &cache = *session.cache;
    if (now < cache.until)
        return tr("The cache stays warm until %1.").arg(moment(cache.until, now));
    const QString cold = tr("The cache went cold at %1.").arg(moment(cache.until, now));
    if (cache.tokens == 0)
        return cold;
    return tr("%1 The next prompt writes about %2 tokens to it again.")
        .arg(cold, count(cache.tokens));
}

QString forgeTrouble(const ForgeTrouble &trouble, Time now)
{
    const QString owners = trouble.owners.join(", "_L1);
    // The time can be over while the collector is asking.
    const QString until = trouble.until > now ? moment(trouble.until, now) : QString();
    if (trouble.trouble == "rate_limited"_L1) {
        const QString what =
            owners.isEmpty()
                ? tr("%1 takes no more questions for now.").arg(trouble.host)
                : tr("%1 takes no more questions about %2 for now.").arg(trouble.host, owners);
        return what + u' ' +
               (until.isEmpty()
                    ? tr("Its pull requests and checks can be out of date.")
                    : tr("Its pull requests and checks can be out of date until %1.").arg(until));
    }
    QString what;
    if (trouble.trouble == "rejected"_L1)
        what = owners.isEmpty()
                   ? tr("%1 rejects the collector's token.").arg(trouble.host)
                   : tr("%1 rejects the collector's token for %2.").arg(trouble.host, owners);
    else // from a newer collector
        what =
            owners.isEmpty()
                ? tr("The collector's token for %1 does not work.").arg(trouble.host)
                : tr("The collector's token for %1, %2, does not work.").arg(trouble.host, owners);
    what += u' ' + tr("Its pull requests and checks are out of date.");
    if (!until.isEmpty())
        what += u' ' + tr("Next try: %1.").arg(until);
    return what;
}

namespace
{

// What a session needed me for, or why its turn failed.
QString need(const Activity &entry)
{
    if (entry.failure) {
        const QString why = failureText(*entry.failure, entry.time);
        return why.isEmpty() ? tr("Failed") : tr("Failed: %1").arg(why);
    }
    if (const QString asked = askedText(entry.reason, entry.question); !asked.isEmpty())
        return tr("Asked: %1").arg(asked);
    const QString what =
        entry.reason == "approval"_L1 ? tr("Asked for approval") : tr("Asked for an answer");
    return entry.tool.isEmpty() ? what : what + ": "_L1 + entry.tool;
}

QString pullRequest(const QString &url)
{
    const auto pull = PullRequestUrl::parse(url);
    return pull ? tr("Pull request %1")
                      .arg(u"%1#%2"_s.arg(pull->repo.section(u'/', 1)).arg(pull->number))
                : tr("Pull request");
}

} // namespace

QString activity(const Activity &entry)
{
    switch (entry.kind) {
    case ActivityKind::Need:
        return need(entry);
    case ActivityKind::Steps:
        return entry.steps.size() == 1
                   ? tr("Finished: %1").arg(entry.steps.first())
                   : tr("Finished %1 steps: %2")
                         .arg(QString::number(entry.steps.size()), entry.steps.join(", "_L1));
    case ActivityKind::Pull:
        return pullRequest(entry.pull);
    case ActivityKind::Tag:
        return tr("Pushed the tag %1").arg(entry.tag);
    case ActivityKind::Compact:
        return tr("The context was compacted");
    case ActivityKind::Start:
        if (entry.detail == "resume"_L1)
            return tr("Resumed");
        if (entry.detail == "clear"_L1)
            return tr("Started after a clear");
        return tr("Started");
    case ActivityKind::End:
        return tr("Ended");
    case ActivityKind::Stuck:
        return tr("Possibly stuck");
    case ActivityKind::Summary:
        return entry.summarySource == SummarySource::Manual ? tr("Summary, on request")
                                                            : tr("Summary");
    case ActivityKind::Notice:
        if (entry.detail == "needs_input"_L1)
            return entry.reason == QLatin1String(kReasonApproval) ? tr("Notified: needs approval")
                                                                  : tr("Notified: needs input");
        if (entry.detail == "may_need_input"_L1)
            return tr("Notified: may need input");
        if (entry.detail == "error"_L1)
            return tr("Notified: error");
        if (entry.detail == "stuck"_L1)
            return tr("Notified: possibly stuck");
        if (entry.detail == "ci_failed"_L1)
            return tr("Notified: CI failed");
        if (entry.detail == "pr_merged"_L1)
            return tr("Notified: merged");
        if (entry.detail == "turn_finished"_L1)
            return tr("Notified: turn finished");
        return tr("Notified");
    case ActivityKind::State:
        break;
    }
    if (const QString why = reason(entry); !why.isEmpty())
        return why;
    return entry.from ? tr("was %1").arg(state(*entry.from).toLower()) : QString();
}

QString reason(const Activity &entry)
{
    if (entry.detail == "cap"_L1)
        return tr("gave up waiting on CI");
    if (entry.detail == "merged"_L1)
        return tr("the wait on CI is over: merged");
    if (entry.detail == "closed"_L1)
        return tr("the wait on CI is over: closed");
    if (entry.detail == "failed"_L1)
        return tr("the wait on CI is over: a check failed");
    if (entry.detail == "conflict"_L1)
        return tr("the wait on CI is over: a conflict");
    if (entry.detail == "changes_requested"_L1)
        return tr("the wait on CI is over: changes requested");
    if (entry.detail == "quiet"_L1)
        return tr("its work in the background went quiet");
    if (const QString waits = background(entry.subagents, entry.waitPr, entry.background);
        !waits.isEmpty())
        return waits;
    // It was a guess until the agent said so itself.
    if (entry.from == entry.state && entry.state == SessionState::NeedsInput)
        return tr("it says so now");
    // The same state again: it moved after being possibly stuck.
    if (entry.from == entry.state)
        return tr("going on");
    return {};
}

QString notice(const Activity &entry)
{
    const QString heading = noticeHeading(entry.detail, entry.reason);
    return heading.isEmpty() ? tr("Notified") : heading;
}

QString waited(qint64 seconds)
{
    return tr("waited %1").arg(silence(seconds));
}

QString lookedHere()
{
    return tr("You last looked here");
}

QString turnsOfDay(int turns, int waits)
{
    if (turns <= 0)
        return {};
    const QString text = turns == 1 ? tr("1 turn") : tr("%1 turns").arg(turns);
    if (waits <= 0)
        return text;
    return text + ", "_L1 +
           (waits == 1 ? tr("waited for you once") : tr("waited for you %1 times").arg(waits));
}

} // namespace highraven::texts

namespace highraven
{

WorkTimes timesAt(const KnownSession &known, Time now)
{
    const Session &session = known.session;
    WorkTimes times = session.times;
    const qint64 since =
        std::chrono::duration_cast<std::chrono::seconds>(now - known.receivedAt).count();
    if (since <= 0 || !isSet(session.startedAt))
        return times;
    switch (session.state) {
    case SessionState::Working:
        (session.stuck ? times.idle : times.worked) += since;
        break;
    case SessionState::Background:
        if ((session.subagents > 0 || session.background) && !session.stuck) {
            times.worked += since;
            times.background += since;
        } else {
            times.idle += since;
        }
        break;
    case SessionState::NeedsInput:
    case SessionState::Error:
        times.waiting += since;
        break;
    case SessionState::Finished: // a finished turn asked nothing
    case SessionState::Idle:
    case SessionState::Unknown:
        times.idle += since;
        break;
    case SessionState::Ended:
        break;
    }
    return times;
}

} // namespace highraven
