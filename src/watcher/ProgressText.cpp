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

struct FoundTime {
    int seconds = 0;
    QStringView rest; // what stands behind it
};

// See reportTime().
std::optional<FoundTime> timeIn(const QString &text)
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
    return FoundTime{int(first > 0 ? (first + last) / 2 : last),
                     QStringView(text).sliced(found.capturedEnd()).trimmed()};
}

// What the work waits for, of the "left after !123 merges" that stands behind a time.
QString waitIn(QStringView behindTime)
{
    static const QRegularExpression pattern(uR"(\A(?:left)?\s*,?\s*(?:after|once)\s+(.+)\z)"_s,
                                            QRegularExpression::CaseInsensitiveOption);
    return clean(pattern.matchView(behindTime).captured(1));
}

// A line without what only makes it look better.
QString plainLine(const QString &raw)
{
    QString line = raw.first(std::min(raw.size(), kMaxLineToRead)).trimmed();
    return line.remove(u"**"_s).remove(u'`');
}

// "65% · 13/20 · 45m left · every 10m · Accounts page".
std::optional<Progress> progressInLine(const QString &line)
{
    static const QRegularExpression between(uR"(\s+[·•|]\s+)"_s);
    static const QRegularExpression percentage(uR"(\A~?\s*(\d{1,3})(?:[.,]\d+)?\s*%\z)"_s);
    static const QRegularExpression counted(uR"(\A(\d{1,6})\s*/\s*(\d{1,6})\z)"_s);
    Progress progress;
    bool hasNumber = false;
    QStringList rest;
    const QStringList parts = line.split(between, Qt::SkipEmptyParts);
    for (const QString &raw : parts) {
        const QString part = raw.trimmed();
        if (const auto percent = percentage.match(part); percent.hasMatch() && !progress.percent) {
            progress.percent = std::min(percent.captured(1).toInt(), 100);
            progress.isGuess = true;
            hasNumber = true;
        } else if (const auto count = counted.match(part);
                   count.hasMatch() && progress.total == 0) {
            const int done = count.captured(1).toInt();
            const int total = count.captured(2).toInt();
            if (total > 0 && done <= total) {
                progress.done = done;
                progress.total = total;
                hasNumber = true;
            }
        } else if (part.startsWith("every "_L1, Qt::CaseInsensitive) &&
                   progress.everySeconds == 0) {
            progress.everySeconds = reportTime(part.sliced(6).trimmed()).value_or(0);
            hasNumber = hasNumber || progress.everySeconds > 0;
        } else if (const auto time = timeIn(part);
                   time && progress.etaSeconds == 0 &&
                   (time->rest.isEmpty() || time->rest == "left"_L1 ||
                    (time->rest.startsWith("left"_L1) && !waitIn(time->rest).isEmpty()))) {
            progress.etaSeconds = time->seconds;
            progress.after = waitIn(time->rest);
            hasNumber = true;
        } else {
            rest << part;
        }
    }
    if (!hasNumber)
        return std::nullopt;
    progress.now = clean(rest.join(u" · "_s));
    if (!progress.percent && progress.total > 0)
        progress.percent = percentOf(progress.done, progress.total);
    return progress.isEmpty() ? std::nullopt : std::optional(progress);
}

} // namespace

std::optional<int> reportTime(const QString &text)
{
    const auto found = timeIn(text);
    return found ? std::optional(found->seconds) : std::nullopt;
}

std::optional<Progress> milestoneIn(const QString &text)
{
    std::optional<Progress> last;
    const QStringList lines = text.split(u'\n');
    for (const QString &raw : lines) {
        const QString line = plainLine(raw);
        if (!line.startsWith(kMilestone))
            continue;
        if (const auto found = progressInLine(line.sliced(kMilestone.size()).trimmed()))
            last = found;
    }
    return last;
}

QString withoutMilestones(const QString &text)
{
    if (!text.contains(kMilestone))
        return text;
    QStringList lines = text.split(u'\n');
    lines.removeIf([](const QString &line) { return plainLine(line).startsWith(kMilestone); });
    return lines.join(u'\n');
}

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
        const QString line = plainLine(raw);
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
            const auto time = timeIn(value);
            progress.etaSeconds = time ? time->seconds : 0;
            progress.after = time ? waitIn(time->rest) : QString();
        } else if (name == "every"_L1) {
            progress.everySeconds = reportTime(value).value_or(0);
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
    if (!progress.isEmpty())
        return progress;
    for (const QString &raw : lines) {
        if (const auto found = progressInLine(plainLine(raw)))
            return found;
    }
    return std::nullopt;
}

} // namespace highraven
