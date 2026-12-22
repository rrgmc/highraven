#pragma once

#include "platform/core/AppPaths.h"

#include <QString>

#include <chrono>
#include <optional>

class QLocalServer;
class QLocalSocket;

namespace highraven
{

// How our programs find each other on this computer, and know that it is them. ProgramChannel and
// UiChannel say what goes through it.
//
// - Every start takes a new name that nobody can guess, so no other user can take it first, and
//   writes it to a file in the app's private folder (AppPaths::channelFile()). On Windows it is a
//   pipe. Elsewhere it is a socket in that same folder, or in a new private folder in /tmp where
//   the path is too long for a socket or the disk takes none.
// - Who connects says nothing before it knows that the other end belongs to the same user: the file
//   can be of a program that crashed, and its name free for others.
// - Who listens needs no such check: only the user can open the pipe, or the socket's folder.

// The longest line that a program may answer.
inline constexpr qint64 kLongestAnswer = 1024 * 1024;
// The longest that it may be asked.
inline constexpr qint64 kLongestRequest = 64 * 1024;

// Makes `server` listen for the app. Only while holding its lock.
bool listenForPrograms(QLocalServer &server, const AppPaths &paths, App app, QString *error);
// Closes it, and leaves nothing behind but the file, which the next start replaces.
void stopListening(QLocalServer &server);
// The next one that connected, or null. With too many open at once it is turned away. It keeps no
// more unread than the longest request.
QLocalSocket *nextCaller(QLocalServer &server);

// Connects `socket` to the app that runs. That takes no time, unless many others do it: then
// `limit`. False when there is none, or when it is not the user's.
bool connectToProgram(QLocalSocket &socket, const AppPaths &paths, App app,
                      std::chrono::milliseconds limit);

// The rest is one per system.
namespace channel
{

// Where a new name is.
enum class Place {
    Usual,
    Elsewhere // when nothing can listen there
};
// Empty where that place has none.
QString newName(const QString &folder, Place place);
// Deletes what a program that has ended left under a name of newName().
void removeName(const QString &name);

bool connectTo(QLocalSocket &socket, const QString &name, std::chrono::milliseconds limit);
// Whether the program at the other end runs as this user, or as one who may do everything anyway.
// `folder` is the app's.
bool isOurs(const QLocalSocket &socket, const QString &folder);

} // namespace channel

// The process that `socket` connected to, from the system and not from what it says. 0 when that is
// not known: only Windows needs it.
qint64 serverProcessOf(const QLocalSocket &socket);

} // namespace highraven
