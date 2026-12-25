#pragma once

#include "protocol/Session.h"

#include <QList>
#include <QString>

namespace highraven
{

// Something that a session waits for, as long as it does.
struct Wait {
    QString kind;         // Notice::kind
    QString id;           // the same on every collector that has the same events
    Time since{};         // by the clock of the session's machine
    bool canWait = false; // a question that nothing stops for

    bool operator==(const Wait &) const = default;
};

// What the session waits for now, whichever kinds are on. `stateEventId` is the event that put it
// in its state. Possibly stuck is a wait from the last sign of life, so each spell is one.
QList<Wait> openWaits(const Session &session, const QString &stateEventId);

// Session::wait: what it needs me for now, by the event that asked for it (`askEventId`). Unlike a
// notice's wait, it is another one with each question, also when nothing came between the two.
QString waitForMe(const Session &session, const QString &askEventId);

} // namespace highraven
