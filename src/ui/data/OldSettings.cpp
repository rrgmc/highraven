#include "ui/data/OldSettings.h"

#include "protocol/Json.h"

#include <QJsonArray>

#include <algorithm>
#include <array>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The statuses that say what the state did. Finished and idle counted as one, and a wait on CI
// alone was in the background.
QStringList statusesOf(const QString &state)
{
    if (state == "needs_input"_L1)
        return {u"needs_you"_s};
    if (state == "error"_L1)
        return {u"failed"_s};
    if (state == "finished"_L1 || state == "idle"_L1)
        return {u"finished"_s, u"idle"_s};
    if (state == "background"_L1)
        return {u"background"_s, u"waiting"_s};
    return {state};
}

// Said how the work stood, which is no status any more.
bool isGone(const QString &status)
{
    static const QStringList gone{u"pr_blocked"_s, u"ready_to_merge"_s,   u"your_turn"_s,
                                  u"not_landed"_s, u"ready_to_archive"_s, u"merged"_s};
    return gone.contains(status);
}

bool saysSomething(const QJsonObject &status)
{
    const QStringList values = textsAt(status, "include"_L1) + textsAt(status, "exclude"_L1);
    return !std::ranges::all_of(values, isGone);
}

void renameLevel(QJsonObject &settings, QLatin1StringView key)
{
    const QJsonArray levels = settings.value(key).toArray();
    if (!levels.contains("state"_L1))
        return;
    QJsonArray renamed;
    for (const QJsonValue &level : levels) {
        const QJsonValue now = level == "state"_L1 ? QJsonValue("status"_L1) : level;
        if (!renamed.contains(now))
            renamed.append(now);
    }
    settings.insert(key, renamed);
}

// Whether something was at the left of the first line of a layout whose status was before a title
// on the next one: the label of a circle and a label, or the pills.
bool startsTheFirstLine(const QJsonObject &choices)
{
    const QJsonValue status = choices.value("status"_L1);
    if (status != "label"_L1 && status != "symbol"_L1)
        return true;
    return choices.value("pills"_L1) != "right"_L1 &&
           std::ranges::any_of(
               std::array{"project"_L1, "account"_L1, "agent"_L1, "machine"_L1},
               [&](QLatin1StringView pill) { return choices.value(pill) != "hidden"_L1; });
}

} // namespace

QJsonObject withOneStatus(QJsonObject filter)
{
    const QJsonObject state = filter.take("state"_L1).toObject();
    if (saysSomething(filter.value("status"_L1).toObject()))
        return filter;
    QJsonObject status;
    for (const auto key : {"include"_L1, "exclude"_L1}) {
        QStringList values;
        const QStringList states = textsAt(state, key);
        for (const QString &one : states)
            values += statusesOf(one);
        values.removeDuplicates();
        if (!values.isEmpty())
            status.insert(key, QJsonArray::fromStringList(values));
    }
    if (!status.isEmpty())
        filter.insert("status"_L1, status);
    return filter;
}

QJsonObject panelWithOneStatus(QJsonObject settings)
{
    if (const QJsonValue filter = settings.value("filter"_L1); filter.isObject()) {
        const QJsonObject converted = withOneStatus(filter.toObject());
        if (converted != filter.toObject())
            settings.insert("filter"_L1, converted);
    }
    renameLevel(settings, "group"_L1);
    renameLevel(settings, "columns"_L1);
    return settings;
}

QJsonObject layoutWithOneStatus(QJsonObject choices)
{
    if (choices.contains("state"_L1)) {
        // Without a known value the state was a symbol, and the status a label.
        const bool isStateLabel = choices.take("state"_L1) == "label"_L1;
        const bool isStatusLabel = choices.value("status"_L1) != "symbol"_L1;
        choices.insert("status"_L1, isStateLabel != isStatusLabel ? "symbol_and_label"_L1
                                    : isStatusLabel               ? "label"_L1
                                                                  : "symbol"_L1);
    }
    const QJsonValue title = choices.value("title"_L1);
    if (title == "below_with_state"_L1 || title == "below_with_status"_L1)
        choices.insert("title"_L1, startsTheFirstLine(choices) ? "below"_L1 : "beside"_L1);
    return choices;
}

QJsonObject layoutWithTextChoice(QJsonObject choices)
{
    constexpr auto kWithoutText = "progress_without_text"_L1;
    if (choices.value("progress"_L1) == "numbers"_L1 && !choices.contains(kWithoutText))
        choices.insert(kWithoutText, true);
    return choices;
}

} // namespace highraven
