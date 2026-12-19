#pragma once

#include "protocol/Session.h"
#include "ui/rows/RowDrawing.h"

#include <QCoreApplication>
#include <QStringList>

#include <vector>

namespace highraven
{

// The pieces of a session that more than one place shows: the session list and the details window.
class SessionParts
{
    Q_DECLARE_TR_FUNCTIONS(SessionParts)

public:
    // How many lines its repositories take.
    static int repoLines(const Session &session);
    // One of them: `shop · fix-login`, then each pull request's chip, its review, and the bar of
    // its checks.
    static void addRepoLine(RowLine &line, const Session &session, int which, Time now);

    // What stands beside a title.
    struct Tag {
        QString text;
        QColor colour;
        QString toolTip;
        bool isItalic = false;
    };
    // "possibly stuck", "checks failing", "stale", "archived".
    static std::vector<Tag> tagsOf(const Session &session);
    // Italic when it comes from the project's default.
    static Tag categoryTag(const SessionCategory &category);
    static void addTag(RowLine &line, const Tag &tag);

    static QString stateToolTip(const Session &session);
    // The context's numbers in full, the totals and the model.
    static QString tokensToolTip(const Tokens &tokens);
    static QString timesToolTip(const WorkTimes &times);
    static QString failingToolTip(const Session &session);

    // Amber from 80% of the window, red from 90%.
    static QColor contextColour(const Tokens &tokens);
    static QString checksToolTip(const Checks &checks, Time polledAt, Time now);
};

} // namespace highraven
