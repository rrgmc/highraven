#pragma once

#include <QJsonObject>

namespace highraven
{

// How a session looks in a list: which parts it has, and how each one shows (docs/design.md,
// "Session layouts"). At first it is as in the built-in layout Full.
//
// Each choice is saved as a text, so that it can get more values. One that this version does not
// know shows as in Full, and is written back.
struct SessionLook {
    enum class Mark { Label, Symbol, Hidden }; // a badge, or only its colored shape
    enum class Title { Beside, Below };
    // The line of the state, of those that a title below the status makes: before the status, or
    // before the title.
    enum class StatePlace { Status, Title };
    // Of what it belongs to: always, unless the list is grouped by it (the account: and only when
    // the collector has several), or the same without its name whatever the accounts.
    enum class Field { Always, UnlessGrouped, Icon, Hidden };
    // Where those pills are. At the left of a list whose titles have a line of their own, they
    // start at one place in all rows.
    enum class Pills { Right, Left };
    // A line whose bar has one piece for each step, or none; or only "4/6" beside the title.
    enum class Progress { Segments, Bar, Count, Hidden };
    enum class Repositories { All, AtMost, Hidden };
    // A problem is a conflict, a request for changes, or a failed check.
    enum class Pulls { All, Problems, Hidden };
    enum class Checks { Always, UnlessPassed, Hidden };
    // "46%" with a pie, "148k" with a bar, or "148k" alone, always or from 80%.
    enum class Context { Pie, Bar, Number, From80, Hidden };
    enum class Spacing { Tight, Medium, Wide };

    Mark state = Mark::Label;
    Mark status = Mark::Label;
    // The status, or on a line of its own under it. With neither state nor status, it is alone.
    Title title = Title::Beside;
    StatePlace statePlace = StatePlace::Status;
    Field project = Field::UnlessGrouped;
    Field account = Field::UnlessGrouped;
    Field agent = Field::UnlessGrouped;
    Field machine = Field::UnlessGrouped;
    Pills pills = Pills::Right;
    Progress progress = Progress::Segments;
    bool summary = true;
    Repositories repositories = Repositories::All;
    // Of AtMost: from 1 to kMostRepositories. Those with a problem come first.
    int mostRepositories = 3;
    static constexpr int kMostRepositories = 20;
    // Under it with their repositories, or beside its title without.
    Pulls pulls = Pulls::All;
    Checks checks = Checks::Always; // of the pull requests that show
    Context context = Context::Pie;
    bool workingTime = false;
    bool lastActivity = true; // how long ago
    Spacing spacing = Spacing::Tight;
    bool highlightsLatest = true; // the session of each group that was active last
    bool highlightFades = true;   // some seconds after its last activity
    bool stripes = true;          // every other row a little darker

    // A line of its own under the title.
    bool hasProgressLine() const
    {
        return progress == Progress::Segments || progress == Progress::Bar;
    }
    bool hasMarks() const { return state != Mark::Hidden || status != Mark::Hidden; }
    bool isTitleBelow() const { return title == Title::Below && hasMarks(); }
    // Without a status, the line above the title is the state's.
    bool hasStatePlace() const
    {
        return title == Title::Below && state != Mark::Hidden && status != Mark::Hidden;
    }
    bool isStateByTitle() const { return statePlace == StatePlace::Title && hasStatePlace(); }

    static SessionLook fromJson(const QJsonObject &json);
    // Over `stored`, whose other keys and values stay.
    QJsonObject toJson(const QJsonObject &stored = {}) const;

    bool operator==(const SessionLook &) const = default;
};

} // namespace highraven
