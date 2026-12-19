#pragma once

#include "secure/Tokens.h"

#include <QByteArray>
#include <QList>

namespace highraven
{

// What the caller of a request may do (docs/design.md, "Pairing a machine"). Reporter's token has
// the first two, and the UI's the first three.
struct Access {
    bool sendEvents = false;
    // GET /notices, a stream of nothing else, and, for a machine, asking whether to show one.
    bool readNotices = false;
    bool everything = false; // read and change all the rest
    // Open pairing and allow a machine: only for this computer's own user, who is at the screen
    // that shows the number.
    bool openPairing = false;

    qint64 machine = 0; // whose token it is; 0 for none of the machines'
    // The token was right once. Its machine was removed, and is told so.
    bool wasRemoved = false;

    bool claimNotices() const { return readNotices && machine != 0; }
    bool isNone() const { return !sendEvents && !readNotices && !everything && !openPairing; }
};

// Knows the tokens, by their hashes, and is the one place that says what each may do.
class AccessList
{
public:
    struct Entry {
        qint64 machine = 0;
        TokenHash reporterToken;
        TokenHash uiToken;
        bool wasRemoved = false;
    };

    void setMachines(const QList<Entry> &machines) { m_machines = machines; }
    // What a program of the collector's own user shows, who can read its pairing.json
    // (secure/LocalPairing.h). Only taken from this computer. Null for none.
    void setOwner(const TokenHash &token) { m_owner = token; }

    // Takes the value of the Authorization header, "Bearer <token>", and whether the request came
    // over loopback.
    Access accessOf(const QByteArray &authorization, bool isFromHere) const;

private:
    QList<Entry> m_machines;
    TokenHash m_owner;
};

} // namespace highraven
