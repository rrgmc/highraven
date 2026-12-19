#pragma once

#include "platform/core/AppPaths.h"

#include <QJsonObject>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>

class QLocalServer;

namespace highraven
{

// How another program of the same user and data folder talks to the UI that is running: a second
// start of the UI, which asks it to show its window, and Reporter, when a notification is clicked.
// Over a local socket that only this user can open. Core and Network only, so a headless program
// can use it.
//
// One request per connection, as lines of JSON:
//
//   UI:      {"app":"highraven","pid":4242}
//   Caller:  {"do":"show"}
//   UI:      {"ok":true}
//
// "do" says what, and the other keys are its arguments: a clicked notification sends
// {"do":"openSession","id":"..."}. A UI that does not know the action shows its window all the same
// and answers {"ok":false,"error":"unknown"}. The UI speaks first, so that the caller can let that
// process take the keyboard (Foreground.h) before it asks for a window.
namespace uichannel
{

inline constexpr char ping[] = "ping"; // only answers: the UI is there
inline constexpr char show[] = "show"; // shows the main window
inline constexpr char quit[] = "quit"; // saves the windows and ends, for a setup
// Opens the details window of the session in "id". A clicked notification sends it.
inline constexpr char openSession[] = "openSession";

QJsonObject request(const char *action, QJsonObject arguments = {});

enum class Answer {
    Done,
    Refused, // the UI answered, but did not do it
    NoUi     // nothing answered in time
};

// Sends a request and waits for the answer, `timeoutMs` at most. While nothing listens it tries
// again until then: a UI that has just started may not yet.
Answer send(const AppPaths &paths, const QJsonObject &request, int timeoutMs);

} // namespace uichannel

// The UI's end. Make it only while holding the UI's InstanceLock: it takes the place of a socket
// that a crash left behind.
class UiChannelServer : public QObject
{
    Q_OBJECT

public:
    // Does what a request asks. False for an action it does not know. "ping" does not reach it.
    using Handler = std::function<bool(const QString &action, const QJsonObject &request)>;

    UiChannelServer(const AppPaths &paths, Handler handler, QObject *parent = nullptr);
    ~UiChannelServer() override;

    bool listen();
    QString errorString() const;

private:
    void connected();

    QString m_name;
    Handler m_handler;
    std::unique_ptr<QLocalServer> m_server;
};

} // namespace highraven
