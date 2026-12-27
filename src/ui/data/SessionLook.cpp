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

constexpr auto valuesOf(SessionLook::StatePlace)
{
    using enum SessionLook::StatePlace;
    return std::array{Named{Status, "status"_L1}, Named{Title, "title"_L1}};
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
    return std::array{Named{Segments, "segments"_L1}, Named{Bar, "bar"_L1},
                      Named{Count, "count"_L1}, Named{Hidden, "hidden"_L1}};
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
    return std::array{Named{Pie, "pie"_L1}, Named{Bar, "bar"_L1}, Named{Number, "number"_L1},
                      Named{From80, "from_80"_L1}, Named{Hidden, "hidden"_L1}};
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
    visit("state_place"_L1, look.statePlace);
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

} // namespace

SessionLook SessionLook::fromJson(const QJsonObject &json)
{
    SessionLook look;
    forEachChoice(look,
                  [&json](QLatin1StringView key, auto &choice) { read(json.value(key), choice); });
    return look;
}

QJsonObject SessionLook::toJson(const QJsonObject &stored) const
{
    QJsonObject json = stored;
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

} // namespace highraven
