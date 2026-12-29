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
constexpr auto valuesOf(SessionLook::Status)
{
    using enum SessionLook::Status;
    return std::array{Named{Label, "label"_L1}, Named{Symbol, "symbol"_L1},
                      Named{SymbolAndLabel, "symbol_and_label"_L1}};
}

constexpr auto valuesOf(SessionLook::Title)
{
    using enum SessionLook::Title;
    return std::array{Named{Beside, "beside"_L1}, Named{Below, "below"_L1}};
}

constexpr auto valuesOf(SessionLook::Field)
{
    using enum SessionLook::Field;
    return std::array{Named{Name, "name"_L1}, Named{Icon, "icon"_L1}, Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(SessionLook::Pills)
{
    using enum SessionLook::Pills;
    return std::array{Named{Right, "right"_L1}, Named{Left, "left"_L1}};
}

constexpr auto valuesOf(SessionLook::Progress)
{
    using enum SessionLook::Progress;
    return std::array{Named{Line, "line"_L1}, Named{Numbers, "numbers"_L1},
                      Named{Count, "count"_L1}, Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(SessionLook::Branches)
{
    using enum SessionLook::Branches;
    return std::array{Named{All, "all"_L1},       Named{UpTo1, "up_to_1"_L1},
                      Named{UpTo2, "up_to_2"_L1}, Named{UpTo3, "up_to_3"_L1},
                      Named{UpTo5, "up_to_5"_L1}, Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(SessionLook::Pulls)
{
    using enum SessionLook::Pulls;
    return std::array{Named{All, "all"_L1}, Named{ChecksUnlessPassed, "checks_unless_passed"_L1},
                      Named{Problems, "problems"_L1}, Named{Summary, "summary"_L1},
                      Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(SessionLook::Context)
{
    using enum SessionLook::Context;
    return std::array{Named{Pie, "pie"_L1}, Named{From80, "from_80"_L1},
                      Named{Hidden, "hidden"_L1}};
}

constexpr auto valuesOf(RowsLook::Highlight)
{
    using enum RowsLook::Highlight;
    return std::array{Named{Off, "off"_L1}, Named{Fades, "fades"_L1}, Named{Stays, "stays"_L1}};
}

constexpr auto valuesOf(RowsLook::Spacing)
{
    using enum RowsLook::Spacing;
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

// Every choice with its key, for reading and for writing.
template <typename Visit>
void forEachChoice(auto &look, Visit visit)
{
    if constexpr (requires { look.spacing; }) {
        visit("highlight"_L1, look.highlight);
        visit("spacing"_L1, look.spacing);
        visit("stripes"_L1, look.stripes);
        visit("edges"_L1, look.edges);
    } else {
        visit("status"_L1, look.status);
        visit("title"_L1, look.title);
        visit("project"_L1, look.project);
        visit("account"_L1, look.account);
        visit("agent"_L1, look.agent);
        visit("machine"_L1, look.machine);
        visit("pills"_L1, look.pills);
        visit("progress"_L1, look.progress);
        visit("wide_bars"_L1, look.wideBars);
        visit("branches"_L1, look.branches);
        visit("pulls"_L1, look.pulls);
        visit("context"_L1, look.context);
        visit("summary"_L1, look.summary);
        visit("last_activity"_L1, look.lastActivity);
        visit("working_time"_L1, look.workingTime);
        visit("equal_heights"_L1, look.equalHeights);
    }
}

template <typename Look>
Look lookFrom(const QJsonObject &json)
{
    Look look;
    forEachChoice(look,
                  [&json](QLatin1StringView key, auto &choice) { read(json.value(key), choice); });
    return look;
}

template <typename Look>
QJsonObject jsonOf(const Look &look, const QJsonObject &stored)
{
    QJsonObject json = stored;
    // What reads as the same choice stays: it can be a value of a newer version.
    const Look before = lookFrom<Look>(stored);
    QJsonObject same;
    forEachChoice(before, [&](QLatin1StringView key, const auto &choice) {
        same.insert(key, written(choice));
    });
    forEachChoice(look, [&](QLatin1StringView key, const auto &choice) {
        const QJsonValue value = written(choice);
        if (!stored.contains(key) || same.value(key) != value)
            json.insert(key, value);
    });
    return json;
}

// The choices of versions up to 1.14, as the ones that took their place. It had a look for the
// agent's state and another for the status, and a title could be on its own line with the state
// before it.
//
// The status is one now. As a label alone or a circle alone before such a title, it would leave
// nothing at the left of the first line. The title goes beside it there, unless the pills begin
// that line. A title "after the status" was never in a release, and is read in the same way.
QJsonObject withOneStatus(QJsonObject json)
{
    const QJsonValue state = json.take("state"_L1);
    const QString status = json.value("status"_L1).toString(u"label"_s);
    if (status != "symbol_and_label"_L1) { // which only came when the state had gone
        if (state == "label"_L1)
            json.insert("status"_L1, "label"_L1);
        else if (state == "symbol"_L1) // the status could be hidden up to 1.10
            json.insert("status"_L1, status == "label"_L1 ? "symbol_and_label"_L1 : "symbol"_L1);
    }

    const QJsonValue title = json.value("title"_L1);
    if (title != "below_with_state"_L1 && title != "below_with_status"_L1)
        return json;
    using enum SessionLook::Field;
    const auto look = lookFrom<SessionLook>(json);
    const bool hasPills = look.project != Hidden || look.account != Hidden ||
                          look.agent != Hidden || look.machine != Hidden;
    const bool isFilled = look.status == SessionLook::Status::SymbolAndLabel ||
                          (look.pills == SessionLook::Pills::Left && hasPills);
    json.insert("title"_L1,
                written(isFilled ? SessionLook::Title::Below : SessionLook::Title::Beside));
    return json;
}

} // namespace

std::optional<int> SessionLook::mostBranches() const
{
    switch (branches) {
    case Branches::UpTo1:
        return 1;
    case Branches::UpTo2:
        return 2;
    case Branches::UpTo3:
        return 3;
    case Branches::UpTo5:
        return 5;
    case Branches::All:
    case Branches::Hidden:
        break;
    }
    return std::nullopt;
}

SymbolLook SessionLook::symbols() const
{
    using Mark = SymbolLook::Mark;
    return {status == Status::Label ? Mark::Label : Mark::Symbol,
            status == Status::Symbol ? Mark::Symbol : Mark::Label};
}

SessionLook SessionLook::fromJson(const QJsonObject &json)
{
    return lookFrom<SessionLook>(withOneStatus(json));
}

QJsonObject SessionLook::toJson(const QJsonObject &stored) const
{
    return jsonOf(*this, withOneStatus(stored));
}

RowsLook RowsLook::fromJson(const QJsonObject &json)
{
    return lookFrom<RowsLook>(json);
}

QJsonObject RowsLook::toJson(const QJsonObject &stored) const
{
    return jsonOf(*this, stored);
}

} // namespace highraven
