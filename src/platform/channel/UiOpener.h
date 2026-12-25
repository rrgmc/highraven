#pragma once

#include "platform/core/AppPaths.h"

#include <QObject>
#include <QThread>

#include <functional>

namespace highraven
{

// Starts the UI. For a test, something else.
using UiStart = std::function<bool(const AppPaths &paths, QString *error)>;

// Shows the UI's window, or the session in it when there is one, and starts the UI first when none
// runs. It waits for the answer, which takes seconds when the UI has to start. Without `start` it
// is the real one, which it also brings to the front.
bool openInUi(const AppPaths &paths, const QString &sessionId, const UiStart &start,
              QString *error);

// Opens the UI for the tray programs, whether it runs or not. It works in a thread of its own, one
// request after the other: a UI takes seconds to start.
class UiOpener : public QObject
{
    Q_OBJECT

public:
    explicit UiOpener(const AppPaths &paths, UiStart start = {}, QObject *parent = nullptr);
    // Waits for a request under way.
    ~UiOpener() override;

    // Shows its window, or the session's when there is one.
    void open(const QString &sessionId = {});

signals:
    void opened(const QString &sessionId);
    void failed(const QString &error);

private:
    void ask(const QString &sessionId);

    const AppPaths m_paths;
    const UiStart m_start;
    QThread m_thread;
    QObject m_worker; // lives in m_thread
};

// The real UiStart, one per system.
bool startUi(const AppPaths &paths, QString *error);
// After the UI has shown a window: what it takes more to bring that to the front. On macOS a
// program cannot always do so by itself, and the one that the user clicked has to ask for it.
void bringUiForward(const AppPaths &paths);

} // namespace highraven
