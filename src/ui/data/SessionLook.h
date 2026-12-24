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
    enum class Mark { Label, Symbol }; // a badge, or only its coloured shape
    enum class Title { Beside, Below };
    enum class Progress { Bar, Hidden };
    enum class Repositories { All, Hidden };
    enum class Pulls { All, Hidden }; // with their checks
    enum class Context { Bar, Hidden };

    Mark state = Mark::Label;
    Mark status = Mark::Label;
    Title title = Title::Beside; // the status, or on a line of its own under it
    Progress progress = Progress::Bar;
    bool summary = true;
    Repositories repositories = Repositories::All;
    // Under it with their repositories, or beside its title without.
    Pulls pulls = Pulls::All;
    Context context = Context::Bar;
    bool times = true;            // how long it worked, and how long ago it was active
    bool highlightsLatest = true; // the session of each group that was active last
    bool stripes = false;         // every other row a little darker

    static SessionLook fromJson(const QJsonObject &json);
    // Over `stored`, whose other keys and values stay.
    QJsonObject toJson(const QJsonObject &stored = {}) const;

    bool operator==(const SessionLook &) const = default;
};

// The look that a list had before there were layouts: that of the switches in its settings, and
// where they do not say it, of `inSettings`, which File > Settings had for every list: the state,
// the status and the title.
SessionLook lookOfSwitches(const QJsonObject &listSettings, const SessionLook &inSettings);

} // namespace highraven
