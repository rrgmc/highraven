#pragma once

#include "secure/Tokens.h"

#include <QByteArray>
#include <QList>

namespace highraven
{

// What the caller of a request may do (docs/design.md, "Pairing a machine"). Watcher's token has
// the first two, and the UI's the first three. The token of a secondary's collector has only
// `copySettings`, and a viewer's only `view`.
struct Access {
    bool sendEvents = false;
    // GET /notices, which `view` opens too, a stream of nothing else, and, for a machine, asking
    // whether to show one.
    bool readNotices = false;
    bool everything = false; // read and change all the rest
    // Open pairing and allow a machine: only for this computer's own user, who is at the screen
    // that shows the number.
    bool openPairing = false;
    // What a secondary copies (docs/protocol.md, "A secondary's token"): GET /settings with the
    // tokens for GitHub and GitLab, the marks, and a stream of nothing but `settings`.
    bool copySettings = false;
    // What a viewer does (docs/protocol.md, "A viewer's token"): the requests that the table of
    // routes opens to it, and no other. It is not `everything` with exceptions, and none of the
    // rights above are in it, so that a new request is closed to viewers until the table says so.
    bool view = false;

    qint64 machine = 0; // whose token it is; 0 for none of the machines'
    // The machine is another computer, not the collector's own. A secondary refuses them while its
    // switch is off (docs/one-app.md, "A secondary for other computers").
    bool isOtherComputer = false;
    // The token was right once. Its machine was removed, and is told so.
    bool wasRemoved = false;
    // The token of a secondary that was taken back. Its machine is still paired.
    bool wasRevoked = false;

    bool claimNotices() const { return readNotices && machine != 0; }
    bool isNone() const
    {
        return !sendEvents && !readNotices && !everything && !openPairing && !copySettings && !view;
    }
};

// Knows the tokens, by their hashes, and is the one place that says what each may do.
class AccessList
{
public:
    struct Entry {
        qint64 machine = 0;
        TokenHash watcherToken;
        TokenHash uiToken;
        bool wasRemoved = false;
        bool isLocal = false; // the collector's own computer, paired by its pairing.json
        // Of its collector while it may be a secondary, and null otherwise.
        TokenHash collectorToken{};
        TokenHash revokedCollectorToken{}; // the last one that was taken back
        TokenHash viewerToken{};           // a viewer's, which has no other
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
