#pragma once

#include "platform/core/AppPaths.h"

#include <QHash>
#include <QJsonObject>
#include <QLocalServer>
#include <QObject>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

// How the commands, and the tray version that takes over, talk to the Watcher or the collector
// that runs for the same user and data folder: a local socket that only this user can open
// (Channel.h). One line of JSON asks, such as {"do": "status"}, and one answers. The hooks do not
// use it: they have their own way in, which answers before it does anything. The UI has a channel
// of its own (UiChannel.h).
//
// Both programs know "status", whose answer has "tray": whether it has an icon. Watcher knows
// "giveWay": it ends in order, and is not marked as stopped on purpose. The app with the icon also
// takes "shareIcon", which keeps its connection (SharedIcon.h), and "menu", "runEntry" and
// "settings" (tray/MenuHost.h).

// Nothing when no such program answers within `limit`.
std::optional<QJsonObject> askProgram(const AppPaths &paths, App app, const QJsonObject &request,
                                      std::chrono::milliseconds limit);

// The running program's end. Make it only while holding its lock: it takes the place of what a
// crash left behind.
class ProgramChannel : public QObject
{
    Q_OBJECT

public:
    // Answers now or later, once.
    using Answer = std::function<void(const QJsonObject &)>;
    using Handler = std::function<void(const QJsonObject &request, const Answer &answer)>;

    ProgramChannel(const AppPaths &paths, App app, Handler handler, QObject *parent = nullptr);
    ~ProgramChannel() override;

    bool listen(QString *error);
    void close();

    // Answers `action` in place of the handler. An empty one leaves it to the handler again.
    void setAction(const QString &action, Handler handler);

    // Takes over the connection that asked `action`, and says true. With false it is refused. An
    // empty one leaves the action to the handler again.
    using Keeper = std::function<bool(QLocalSocket *socket)>;
    void setKeeper(const QString &action, Keeper keeper);

private:
    void connected();
    void read(QLocalSocket *socket);

    const AppPaths m_paths;
    const App m_app;
    Handler m_handler;
    QHash<QString, Handler> m_actions;
    QHash<QString, Keeper> m_keepers;
    QLocalServer m_server;
};

} // namespace highraven
