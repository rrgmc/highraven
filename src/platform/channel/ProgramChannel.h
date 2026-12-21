#pragma once

#include "platform/core/AppPaths.h"

#include <QJsonObject>
#include <QLocalServer>
#include <QObject>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

// How the commands, and the tray version that takes over, talk to the Reporter or the collector
// that runs for the same user and data folder: a local socket that only this user can open. One
// line of JSON asks, such as {"do": "status"}, and one answers. The hooks do not use it: they have
// their own way in, which answers before it does anything. The UI has a channel of its own
// (UiChannel.h).
//
// Both programs know "status", whose answer has "tray": whether it has an icon. Reporter knows
// "giveWay": it ends in order, and is not marked as stopped on purpose. The collector refuses it,
// which only its own app of 0.4.0 asked for.

// Nothing when no such program answers within `limit`.
std::optional<QJsonObject> askProgram(const AppPaths &paths, App app, const QJsonObject &request,
                                      std::chrono::milliseconds limit);

// The running program's end. Make it only while holding its lock: it takes the place of a socket
// that a crash left behind.
class ProgramChannel : public QObject
{
    Q_OBJECT

public:
    // Answers now or later, once.
    using Answer = std::function<void(const QJsonObject &)>;
    using Handler = std::function<void(const QJsonObject &request, const Answer &answer)>;

    ProgramChannel(const AppPaths &paths, App app, Handler handler, QObject *parent = nullptr);

    bool listen(QString *error);
    void close() { m_server.close(); }

private:
    void connected();
    void read(QLocalSocket *socket);

    QString m_name;
    Handler m_handler;
    QLocalServer m_server;
};

} // namespace highraven
