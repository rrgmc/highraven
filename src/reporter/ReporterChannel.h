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

// How the commands, and later the tray and the UI, talk to the Reporter that runs for the same user
// and data folder: a local socket that only this user can open. One line of JSON asks, such as
// {"do": "status"}, and one answers. The hooks do not use it: they have their own way in, which
// answers before it does anything.

// Nothing when no Reporter answers within `limit`.
std::optional<QJsonObject> askReporter(const AppPaths &paths, const QJsonObject &request,
                                       std::chrono::milliseconds limit);

// Reporter's end. Make it only while holding Reporter's lock: it takes the place of a socket that a
// crash left behind.
class ReporterChannel : public QObject
{
    Q_OBJECT

public:
    // Answers now or later, once.
    using Answer = std::function<void(const QJsonObject &)>;
    using Handler = std::function<void(const QJsonObject &request, const Answer &answer)>;

    ReporterChannel(const AppPaths &paths, Handler handler, QObject *parent = nullptr);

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
