#include "watcher/ClaudeUsage.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTimeZone>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

constexpr int kSession = 5 * 60;
constexpr int kWeek = 7 * 24 * 60;

// "resets Jan 2 at 3pm (UTC)", "resets Jan 2, 3:30pm (UTC)", "resets Jan 2, 2027 at 3pm (UTC)" or
// "resets 3pm (UTC)". The year is there only when it is not the present one. Without it, this is
// the next such time that a limit of that length can have. kNoTime when no time fits.
Time resetTime(const QString &text, int minutes, Time now)
{
    static const QRegularExpression form(QRegularExpression::anchoredPattern(
        u"resets (?:([A-Z][a-z]{2}) (\\d{1,2})(?:, (\\d{4}))?(?:,| at) )?"
        "(\\d{1,2})(?::(\\d{2}))?([ap])m \\(([^()]+)\\)"_s));
    static const QStringList months{u"Jan"_s, u"Feb"_s, u"Mar"_s, u"Apr"_s, u"May"_s, u"Jun"_s,
                                    u"Jul"_s, u"Aug"_s, u"Sep"_s, u"Oct"_s, u"Nov"_s, u"Dec"_s};
    const QRegularExpressionMatch match = form.match(text);
    const QTimeZone zone(match.captured(7).toLatin1());
    const int hour = match.captured(4).toInt();
    if (!match.hasMatch() || !zone.isValid() || hour < 1 || hour > 12)
        return kNoTime;
    const QTime time(hour % 12 + (match.captured(6) == "p"_L1 ? 12 : 0), match.captured(5).toInt());
    const QDate today =
        QDateTime::fromMSecsSinceEpoch(now.time_since_epoch().count(), zone).date();
    QList<QDate> days;
    if (match.captured(1).isEmpty()) {
        days = {today, today.addDays(1)};
    } else {
        const int month = int(months.indexOf(match.captured(1))) + 1;
        const int day = match.captured(2).toInt();
        if (const QString year = match.captured(3); !year.isEmpty())
            days = {QDate(year.toInt(), month, day)};
        else
            days = {QDate(today.year(), month, day), QDate(today.year() + 1, month, day)};
    }
    // It is rounded, to the hour at most.
    const Time latest =
        now + std::chrono::minutes(minutes > 0 ? minutes : UsageLimit::kMostMinutes) + 1h;
    for (const QDate &day : std::as_const(days)) {
        const QDateTime at(day, time, zone);
        const Time found{std::chrono::milliseconds(at.isValid() ? at.toMSecsSinceEpoch() : 0)};
        if (at.isValid() && found > now && found <= latest)
            return found;
    }
    return kNoTime;
}

// Of one line that starts with "Current ". Nothing for one that is no limit as they are known.
std::optional<UsageLimit> limitIn(const QString &line, Time now, QString &why)
{
    static const QRegularExpression form(
        QRegularExpression::anchoredPattern(u"Current ([^:()]+?)(?: \\(([^()]+)\\))?: (.+)"_s));
    static const QRegularExpression percentage(
        QRegularExpression::anchoredPattern(u"(\\d{1,3})% used"_s));
    const QRegularExpressionMatch match = form.match(line);
    if (!match.hasMatch()) {
        why = u"a line of a limit has another form"_s;
        return std::nullopt;
    }
    UsageLimit limit;
    const QString name = match.captured(1);
    if (name == "session"_L1)
        limit.minutes = kSession;
    else if (name == "week"_L1)
        limit.minutes = kWeek;
    else
        limit.name = u"Current "_s + name; // as it calls it
    QString scope = match.captured(2);
    if (scope == "all models"_L1)
        scope.clear();
    else if (scope.endsWith(" only"_L1))
        scope.chop(5);
    limit.scope = scope;
    if (limit.name.size() > UsageLimit::kMostText || scope.size() > UsageLimit::kMostText) {
        why = u"the name of a limit is too long"_s;
        return std::nullopt;
    }
    const QStringList parts = match.captured(3).split(u" \u00B7 "_s);
    for (const QString &part : parts) {
        if (const auto used = percentage.match(part); used.hasMatch()) {
            limit.used = std::min(used.captured(1).toInt(), 100);
        } else if (part.startsWith("resets "_L1)) {
            limit.resetsAt = resetTime(part, limit.minutes, now);
            if (!isSet(limit.resetsAt))
                why = u"the time of a limit has another form, or does not fit its length"_s;
        }
    }
    if (!limit.used)
        why = u"a limit has no percentage"_s;
    return limit;
}

} // namespace

UsageAnswer claudeUsageIn(const QByteArray &output, Time now)
{
    using enum UsageReading::Trouble;
    const QJsonObject json = QJsonDocument::fromJson(output).object();
    if (json.value("local_command"_L1) != "usage"_L1 || !json.value("result"_L1).isString())
        return UsageAnswer::none(Unreadable, u"it is not the answer of /usage"_s);
    const QString text = json.value("result"_L1).toString();
    UsageAnswer answer;
    bool hasBegun = false;
    // What comes after the limits names my skills and plugins: it is not even looked at.
    for (const QStringView whole : QStringView(text).split(u'\n')) {
        const QStringView line = whole.trimmed();
        if (hasBegun && line.isEmpty())
            break;
        if (!line.startsWith("Current "_L1))
            continue;
        hasBegun = true;
        const auto limit = limitIn(line.toString(), now, answer.why);
        if (limit && answer.limits.size() < UsageReading::kMostLimits)
            answer.limits.append(*limit);
    }
    if (!answer.limits.isEmpty())
        return answer;
    if (hasBegun)
        return UsageAnswer::none(Unreadable, answer.why);
    // Nobody is signed in, or with a key. But not when it speaks of limits in other words.
    if (text.contains("% used"_L1))
        return UsageAnswer::none(Unreadable, u"no line starts with \"Current\""_s);
    return UsageAnswer::none(NoPlan);
}

} // namespace highraven
