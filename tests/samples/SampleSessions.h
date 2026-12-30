#pragma once

#include "protocol/Event.h"
#include "protocol/Session.h"

#include <QList>

// Invented sessions, to look at and to measure with: the pictures, the speed test, and the tool
// that fills a test collector (seed.cpp).
namespace highraven::samples
{

// The events of sessions in every state, over the last days, with long and short texts. They end
// at `now`, and have to be judged by a collector whose clock says the same.
QList<Event> events(Time now);
// The IDs of their accounts. The collector has a name for none, until it is given one.
inline const QStringList kAccounts{QStringLiteral("work"), QStringLiteral("home")};

// The events of only a few of them, with short titles and one pull request each at most: for the
// first picture that somebody sees of the app. `withForge` knows them too.
QList<Event> fewEvents(Time now);

// What no collector says yet (M8): the state of the pull requests that those sessions link. Gives
// the session with it, or as it was when it has none.
Session withForge(Session session, Time now);

// As many sessions as asked for, of 24 projects, 4 machines and 3 accounts, as a collector would
// give them.
QList<Session> many(int count, Time now);
// The events of as many sessions.
QList<Event> manyEvents(int count, Time now);

} // namespace highraven::samples
