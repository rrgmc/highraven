#pragma once

#include "collector/Access.h"

#include <QByteArray>
#include <QList>
#include <QString>

namespace highraven
{

// Whose token a request takes (docs/protocol.md, "A secondary's token").
enum class ApiCaller {
    Anyone,         // no token at all: /healthz, /pair and /move
    EventSender,    // Watcher's, the UI's and the owner's
    NoticeReader,   // the same, and a viewer's, which gets those that go to the phones
    NoticeClaimer,  // Watcher's and the UI's of a machine, which the collector must know
    StreamReader,   // every token, each getting its part of the stream
    SettingsReader, // the UI's and the owner's, and a secondary's with the tokens for the forges
    Everything,     // the UI's and the owner's
    // A viewer's too, besides the UI's and the owner's (docs/protocol.md, "A viewer's token").
    // Whatever does not say so is closed to viewers.
    Viewer,
    Machine,   // the UI's of a machine, about the machine itself
    Owner,     // the collector's own user
    Secondary, // the collector of a secondary alone: its marks (docs/one-app.md)
    // Watcher's, the UI's and the owner's: the secondaries that may take this one's place
    // (docs/protocol.md, "Moving to a new primary")
    SuccessorReader,
};

// One request of the API.
struct ApiRoute {
    QByteArray method;
    // With one "{…}" for a part that changes, which may hold slashes, as session IDs and projects
    // do. It is never empty.
    QString path;
    ApiCaller caller = ApiCaller::Everything;
};

// Every request that the API answers, in one table, which is all the router goes by: a path that
// is not in it is not found whatever the token, and a token gets only what its caller says. Paths
// are matched in this order, so a longer one comes before one that would take it too.
const QList<ApiRoute> &apiRoutes();
// The requests of the first path in apiRoutes() that `path` fits, one for each method. Empty for
// none.
QList<ApiRoute> apiRoutesOf(const QString &path);
bool fitsPath(const QString &pattern, const QString &path);
bool mayCall(ApiCaller caller, const Access &access);

} // namespace highraven
