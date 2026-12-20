#pragma once

#include "protocol/Session.h"

#include <QList>
#include <QString>

namespace highraven
{

// Something that a session waits for, as long as it does.
struct Wait {
    QString kind; // Notice::kind
    QString id;   // the same on every collector that has the same events
    Time since{}; // by the clock of the session's machine

    bool operator==(const Wait &) const = default;
};

// What the session waits for now, whichever kinds are on. `stateEventId` is the event that put it
// in its state. Possibly stuck is a wait from the last sign of life, so each spell is one.
QList<Wait> openWaits(const Session &session, const QString &stateEventId);

} // namespace highraven
