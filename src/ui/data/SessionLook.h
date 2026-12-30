#pragma once

#include "ui/data/SymbolLook.h"

#include <QJsonObject>

#include <optional>

namespace highraven
{

// How a session looks in a list: which parts it has, and how each one shows (docs/design.md,
// "Session layouts"). At first it is as in the built-in layout Full.
//
// Each choice is saved as a text, so that it can get more values. One that this version does not
// know shows as in Full, and is written back.
struct SessionLook {
    // A badge, only its colored circle, or both.
    enum class Status { Label, Symbol, SymbolAndLabel };
    // Beside the status, or on a line of its own under it. Of a circle and a label, the circle is
    // before the title there. The first line always has something of the status.
    enum class Title { Beside, Below };
    // Of what it belongs to: a pill with its name, or only its icon. It is left out when the list
    // is grouped by it, and the account also when the collector has only one.
    enum class Field { Name, Icon, Hidden };
    // Where those pills are. At the left of a list whose titles have a line of their own, they
    // start at one place in all rows.
    enum class Pills { Right, Left };
    // Where the project shows: with the other pills; there and as a picture before the status and
    // the title; or in place of its pill right after the title.
    enum class ProjectPlace { Pills, Picture, AfterTitle };
    // A line with a bar, the numbers and the step; or the bar and the numbers in a column of the
    // first line, with the step on a line under it, and all on one line in a narrow list; or only
    // "4/6" beside the title.
    enum class Progress { Line, Numbers, Count, Hidden };
    // Those with a problem come first, unless all of them show.
    enum class Branches { All, UpTo1, UpTo2, UpTo3, UpTo5, Hidden };
    // Under it with their branches, or beside its title without. A problem is a conflict, a request
    // for changes, or a failed check. Those with one show their checks unless all passed. The
    // summary is a line of its own for all of them, whatever the branches show.
    enum class Pulls { All, ChecksUnlessPassed, Problems, Summary, Hidden };
    // "46%" with a pie, always or from 80%.
    enum class Context { Pie, From80, Hidden };

    Status status = Status::SymbolAndLabel;
    Title title = Title::Below;
    Field project = Field::Name;
    Field account = Field::Name;
    Field agent = Field::Name;
    Field machine = Field::Name;
    Pills pills = Pills::Left;
    ProjectPlace projectPlace = ProjectPlace::Pills;
    Progress progress = Progress::Line;
    bool progressWithoutText = false; // only the bar and the numbers
    // The bars of the progress take what the line has left, up to a limit, all as wide as each
    // other. Those in a column are up to twice as wide.
    bool wideBars = false;
    Branches branches = Branches::All;
    Pulls pulls = Pulls::All;
    Context context = Context::Pie;
    bool summary = true;
    bool lastActivity = true; // how long ago
    bool workingTime = false;
    // All rows of a list are as high as the highest one, without counting the lines of branches.
    bool equalHeights = false;

    bool isTitleBelow() const { return title == Title::Below; }
    // The circle is on the line of the title, and the label above it.
    bool isStatusSplit() const { return isTitleBelow() && status == Status::SymbolAndLabel; }
    SymbolLook symbols() const;
    bool hasProgressLine() const
    {
        return progress == Progress::Line || progress == Progress::Numbers;
    }
    bool showsStep() const { return hasProgressLine() && !progressWithoutText; }
    // How many branches have a line at most; empty when all have one, or none.
    std::optional<int> mostBranches() const;

    static SessionLook fromJson(const QJsonObject &json);
    // Over `stored`, whose other keys and values stay.
    QJsonObject toJson(const QJsonObject &stored = {}) const;

    bool operator==(const SessionLook &) const = default;
};

// How the rows of all session lists look, whatever their layouts (docs/design.md, "The rows of all
// lists"). It is read and written as a look is.
struct RowsLook {
    // Of the session of each group that was active last: it goes some seconds after its last
    // activity, or stays.
    enum class Highlight { Off, Fades, Stays };
    enum class Spacing { Tight, Medium, Wide };

    Highlight highlight = Highlight::Fades;
    Spacing spacing = Spacing::Tight;
    bool stripes = true; // every other row a little darker
    bool edges = true;   // a color at the left of what needs me, and its background

    static RowsLook fromJson(const QJsonObject &json);
    QJsonObject toJson(const QJsonObject &stored = {}) const;

    bool operator==(const RowsLook &) const = default;
};

} // namespace highraven
