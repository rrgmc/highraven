#include "ui/data/SessionLook.h"

#include <array>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

template <typename Choice>
struct Named {
    Choice choice;
    QLatin1StringView name; // as it is saved
};

// The values of each choice.
constexpr auto valuesOf(SessionLook::Mark)
{
    using enum SessionLook::Mark;
    return std::array{Named{Label, "label"_L1}, Named{Symbol, "symbol"_L1},
                      Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(SessionLook::Title)
{
    using enum SessionLook::Title;
    return std::array{Named{Beside, "beside"_L1}, Named{Below, "below"_L1}};
}

constexpr auto valuesOf(SessionLook::Field)
{
    using enum SessionLook::Field;
    return std::array{Named{Always, "always"_L1}, Named{UnlessGrouped, "unless_grouped"_L1},
                      Named{Icon, "icon"_L1}, Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(SessionLook::Pills)
{
    using enum SessionLook::Pills;
    return std::array{Named{Right, "right"_L1}, Named{Left, "left"_L1}};
}

constexpr auto valuesOf(SessionLook::Progress)
{
    using enum SessionLook::Progress;
    return std::array{Named{Bar, "bar"_L1}, Named{Count, "count"_L1}, Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(SessionLook::Repositories)
{
    using enum SessionLook::Repositories;
    return std::array{Named{All, "all"_L1}, Named{AtMost, "at_most"_L1},
                      Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(SessionLook::Pulls)
{
    using enum SessionLook::Pulls;
    return std::array{Named{All, "all"_L1}, Named{Problems, "problems"_L1},
                      Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(SessionLook::Checks)
{
    using enum SessionLook::Checks;
    return std::array{Named{Always, "always"_L1}, Named{UnlessPassed, "unless_passed"_L1},
                      Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(SessionLook::Context)
{
    using enum SessionLook::Context;
    return std::array{Named{Bar, "bar"_L1}, Named{Number, "number"_L1}, Named{From80, "from_80"_L1},
                      Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(SessionLook::Spacing)
{
    using enum SessionLook::Spacing;
    return std::array{Named{Tight, "tight"_L1}, Named{Medium, "medium"_L1}, Named{Wide, "wide"_L1}};
}

// Leaves the choice as it is when the text is none of them.
template <typename Choice>
void read(const QJsonValue &json, Choice &choice)
{
    const QString text = json.toString();
    for (const auto &value : valuesOf(Choice())) {
        if (text == value.name)
            choice = value.choice;
    }
}

void read(const QJsonValue &json, bool &choice)
{
    choice = json.toBool(choice);
}

void read(const QJsonValue &json, int &choice)
{
    if (const int number = json.toInt(); number >= 1 && number <= SessionLook::kMostRepositories)
        choice = number;
}

template <typename Choice>
QJsonValue written(Choice choice)
{
    for (const auto &value : valuesOf(Choice())) {
        if (value.choice == choice)
            return value.name;
    }
    return {};
}

QJsonValue written(bool choice)
{
    return choice;
}

QJsonValue written(int choice)
{
    return choice;
}

// Every choice with its key, for reading and for writing.
template <typename Look, typename Visit>
void forEachChoice(Look &look, Visit visit)
{
    visit("state"_L1, look.state);
    visit("status"_L1, look.status);
    visit("title"_L1, look.title);
    visit("project"_L1, look.project);
    visit("account"_L1, look.account);
    visit("agent"_L1, look.agent);
    visit("machine"_L1, look.machine);
    visit("pills"_L1, look.pills);
    visit("progress"_L1, look.progress);
    visit("summary"_L1, look.summary);
    visit("repositories"_L1, look.repositories);
    visit("most_repositories"_L1, look.mostRepositories);
    visit("pulls"_L1, look.pulls);
    visit("checks"_L1, look.checks);
    visit("context"_L1, look.context);
    visit("working_time"_L1, look.workingTime);
    visit("last_activity"_L1, look.lastActivity);
    visit("spacing"_L1, look.spacing);
    visit("highlight_latest"_L1, look.highlightsLatest);
    visit("highlight_fades"_L1, look.highlightFades);
    visit("stripes"_L1, look.stripes);
}

// The first files had one choice for the working time and the last activity.
constexpr QLatin1StringView kBothTimes{"times"};

} // namespace

SessionLook SessionLook::fromJson(const QJsonObject &json)
{
    SessionLook look;
    if (const QJsonValue both = json.value(kBothTimes); both.isBool())
        look.workingTime = look.lastActivity = both.toBool();
    forEachChoice(look,
                  [&json](QLatin1StringView key, auto &choice) { read(json.value(key), choice); });
    return look;
}

QJsonObject SessionLook::toJson(const QJsonObject &stored) const
{
    QJsonObject json = stored;
    json.remove(kBothTimes);
    // What reads as the same choice stays: it can be a value of a newer version.
    const SessionLook before = fromJson(stored);
    QJsonObject same;
    forEachChoice(before, [&](QLatin1StringView key, const auto &choice) {
        same.insert(key, written(choice));
    });
    forEachChoice(*this, [&](QLatin1StringView key, const auto &choice) {
        const QJsonValue value = written(choice);
        if (!stored.contains(key) || same.value(key) != value)
            json.insert(key, value);
    });
    return json;
}

SessionLook lookOfSwitches(const QJsonObject &listSettings, const SessionLook &inSettings)
{
    const auto isOn = [&listSettings](QLatin1StringView key, bool usual) {
        return listSettings.value(key).toBool(usual);
    };
    using Mark = SessionLook::Mark;
    using Title = SessionLook::Title;
    SessionLook look;
    look.state =
        isOn("state_as_circle"_L1, inSettings.state == Mark::Symbol) ? Mark::Symbol : Mark::Label;
    look.status =
        isOn("status_as_square"_L1, inSettings.status == Mark::Symbol) ? Mark::Symbol : Mark::Label;
    look.title =
        isOn("title_below"_L1, inSettings.title == Title::Below) ? Title::Below : Title::Beside;
    if (!isOn("tasks"_L1, true))
        look.progress = SessionLook::Progress::Hidden;
    look.summary = isOn("summaries"_L1, look.summary);
    const bool hasRepositories = isOn("repositories"_L1, true);
    if (!hasRepositories)
        look.repositories = SessionLook::Repositories::Hidden;
    // Before this switch, a list without the repositories had none of these either.
    if (!isOn("pulls"_L1, hasRepositories))
        look.pulls = SessionLook::Pulls::Hidden;
    if (!isOn("context"_L1, true))
        look.context = SessionLook::Context::Hidden;
    if (const QJsonValue both = listSettings.value("times"_L1); both.isBool())
        look.workingTime = look.lastActivity = both.toBool();
    look.highlightsLatest = isOn("highlight_latest"_L1, look.highlightsLatest);
    look.stripes = isOn("stripes"_L1, false); // a new layout has them
    return look;
}

} // namespace highraven
