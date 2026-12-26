#pragma once

#include "protocol/Attention.h"

#include <QList>
#include <QString>

namespace highraven
{

// What a level does (docs/collector.md, "Attention"). The defaults are those of a session that I
// said nothing of.
struct AttentionLevel {
    // Of a group of notices.
    enum class Notify {
        AsSet,  // as the settings say
        Always, // also a kind that is off there
        Silent
    };
    // Of what the session waits for me for: a question, a failed turn, or that it may be stuck.
    enum class Counts {
        All,
        New, // only a question or a failed turn from after I set the level
        None
    };
    // What becomes of that when it was there before I set the level.
    enum class Open {
        Counts,
        SetAside, // as with Set Aside, for as long as the level lasts
        LeftOut   // it does not count, and its status stays
    };
    enum class Ends {
        Never,
        Prompt,  // at my next prompt
        Finished // once I was told that a turn finished
    };

    AttentionChoice choice; // `isDefault` for one level of the table
    Notify questions = Notify::AsSet;
    Notify errors = Notify::AsSet;
    Notify stuck = Notify::AsSet;
    Notify trouble = Notify::AsSet;
    Notify goodNews = Notify::AsSet;
    // Of "turn_finished", for which there is no setting: as set is off.
    Notify finished = Notify::AsSet;
    Counts counts = Counts::All;
    Open open = Open::Counts;
    bool isDimmed = false;
    bool isKept = false;    // on the board, whatever the clocks say
    bool hidesNews = false; // no mark of what I have not seen (Session::unseenSince)
    Ends ends = Ends::Never;

    // Of Notice::kind. As the settings say for one in no group.
    Notify notifyOf(QStringView kind) const;
    // Whether it leaves out what the session waited for already when I set the level.
    bool leavesOutOpen() const { return open != Open::Counts || counts == Counts::New; }
};

// What a switch adds to the level.
struct AttentionSwitch {
    AttentionChoice choice;
    bool isKept = false;
    // The session reads "Merged" only until my next prompt (statusWithNewMerges()).
    bool isMergeNews = false;
};

// All that I can say of a session, in the order of the menu. The one place that knows a level or a
// switch by its ID: a new one with the effects above is a row here, and nothing else.
struct AttentionTable {
    QList<AttentionLevel> levels;
    QList<AttentionSwitch> switches;

    static AttentionTable builtIn();

    // That of a session that I said nothing of.
    const AttentionLevel &defaultLevel() const;
    // Null for one that is not here, such as one of a newer version.
    const AttentionLevel *level(const QString &id) const;
    const AttentionSwitch *switchOf(const QString &id) const;
    AttentionChoices choices() const;
};

} // namespace highraven
