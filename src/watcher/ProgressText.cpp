#include "watcher/ProgressText.h"

#include "protocol/Text.h"
#include "watcher/Text.h"

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <array>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMaxLines = 200;       // far more than what is asked for
constexpr qsizetype kMaxLineToRead = 1000; // the rest of a longer one is no part of it

QString clean(const QString &text)
{
    return lineToSend(text, kMaxTask);
}

// The task that a line of the list says, and its size.
std::optional<Task> stepIn(const QString &line, int &size)
{
    static const QRegularExpression pattern(uR"(\A[-*+]?\s*\[([ xX~])\]\s+(.+)\z)"_s);
    static const QRegularExpression sized(uR"(\s*\(([1-3])\)\z)"_s);
    const auto found = pattern.match(line);
    if (!found.hasMatch())
        return std::nullopt;
    QString text = found.captured(2);
    size = 1;
    if (const auto match = sized.match(text); match.hasMatch()) {
        size = match.captured(1).toInt();
        text.truncate(match.capturedStart());
    }
    Task step;
    step.text = clean(text);
    const QString mark = found.captured(1);
    step.status = mark == u' '   ? Task::Status::Pending
                  : mark == u'~' ? Task::Status::InProgress
                                 : Task::Status::Completed;
    return step.text.isEmpty() ? std::nullopt : std::optional(step);
}

// "45m", "1h 30m", "about 2 hours", "30-45 min". Nothing for one without a unit, or that cannot be:
// no time is better than a wrong one.
std::optional<int> secondsIn(const QString &text)
{
    static const QString amount =
        uR"((?:(\d{1,4}(?:[.,]\d{1,2})?)\s*d(?:ays?)?(?![a-z]))?\s*)"
        uR"((?:(\d{1,4}(?:[.,]\d{1,2})?)\s*h(?:(?:ou)?rs?)?(?![a-z]))?\s*)"
        uR"((?:(\d{1,5}(?:[.,]\d{1,2})?)\s*m(?:in(?:ute)?s?)?(?![a-z]))?)"_s;
    // The first of a range can leave its unit to the second. A number behind it all means that
    // something was not understood, as in "1h30".
    static const QRegularExpression pattern(
        uR"(\A(?:(?:about|around|roughly|~|≈)\s*)?)"_s +
            uR"((?:(?:(\d{1,4}(?:[.,]\d{1,2})?)|%1)\s*(?:-|–|to)\s*(?=\d))?%1(?!\s*[-–:.]?\s*\d))"_s
                .arg(amount),
        QRegularExpression::CaseInsensitiveOption);
    const auto found = pattern.match(text);
    if (!found.hasMatch())
        return std::nullopt;
    constexpr std::array units{24 * 60 * 60.0, 60 * 60.0, 60.0};
    const auto number = [&found](int group) {
        return found.captured(group).replace(u',', u'.').toDouble();
    };
    const auto sum = [&](int first) {
        double seconds = 0;
        for (int i = 0; i < int(units.size()); ++i)
            seconds += number(first + i) * units[i];
        return seconds;
    };
    const double last = sum(5);
    double first = sum(2);
    if (found.hasCaptured(1)) {
        int unit = 0;
        while (unit < 2 && !found.hasCaptured(5 + unit))
            ++unit;
        first = number(1) * units[unit];
    }
    if (last <= 0 || last > kMaxReportSeconds || first > last)
        return std::nullopt;
    return int(first > 0 ? (first + last) / 2 : last);
}

} // namespace

std::optional<Progress> progressIn(const QString &reply)
{
    static const QRegularExpression named(
        uR"(\A(progress|steps|eta|every|goal|now|next)\s*:\s*(.+)\z)"_s,
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression percentage(
        uR"(\A~?\s*(\d{1,3})(?:[.,]\d+)?\s*(?:%|per\s?cent\b))"_s,
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression counted(uR"(\A(\d{1,6})\s*(?:/|of)\s*(\d{1,6})\b)"_s);

    Progress progress;
    std::optional<int> said;
    // Twice the sizes, so that a step in progress can count half.
    qint64 done = 0;
    qint64 all = 0;
    const QStringList lines = reply.split(u'\n').first(std::min(reply.count(u'\n') + 1, kMaxLines));
    for (const QString &raw : lines) {
        QString line = raw.first(std::min(raw.size(), kMaxLineToRead)).trimmed();
        line.remove(u"**"_s).remove(u'`');
        int size = 0;
        if (const auto step = stepIn(line, size)) {
            if (progress.steps.size() == kMaxTasks)
                continue;
            progress.steps.append(*step);
            all += 2 * size;
            done += step->status == Task::Status::Completed    ? 2 * size
                    : step->status == Task::Status::InProgress ? size
                                                               : 0;
            continue;
        }
        const auto match = named.match(line);
        if (!match.hasMatch())
            continue;
        const QString name = match.captured(1).toLower();
        const QString value = match.captured(2);
        if (name == "progress"_L1) {
            if (const auto number = percentage.match(value); number.hasMatch())
                said = std::min(number.captured(1).toInt(), 100);
        } else if (name == "steps"_L1) {
            const auto count = counted.match(value);
            const int total = count.captured(2).toInt();
            if (total > 0 && count.captured(1).toInt() <= total) {
                progress.done = count.captured(1).toInt();
                progress.total = total;
            }
        } else if (name == "eta"_L1) {
            progress.etaSeconds = secondsIn(value).value_or(0);
        } else if (name == "every"_L1) {
            progress.everySeconds = secondsIn(value).value_or(0);
        } else {
            QString &field = name == "goal"_L1  ? progress.goal
                             : name == "now"_L1 ? progress.now
                                                : progress.next;
            field = clean(value);
        }
    }

    if (progress.total == 0 && !progress.steps.isEmpty()) {
        progress.done = completedTasks(progress.steps);
        progress.total = int(progress.steps.size());
    }
    // Only the session knows how far a long step is, which a count leaves out.
    if (said) {
        progress.percent = *said;
        progress.isGuess = true;
    } else if (progress.total > 0) {
        // A list of only some of the steps says less than their count.
        progress.percent = progress.steps.size() == progress.total
                               ? percentOf(done, all)
                               : percentOf(progress.done, progress.total);
    }
    return progress.isEmpty() ? std::nullopt : std::optional(progress);
}

} // namespace highraven
