#pragma once

#include "platform/core/AppPaths.h"

#include <QObject>
#include <QThread>

#include <functional>

namespace highraven
{

// Opens the UI for the tray programs and a clicked notification, whether it runs or not. It works
// in a thread of its own, one request after the other: a UI takes seconds to start.
class UiOpener : public QObject
{
    Q_OBJECT

public:
    // Starts the UI. For a test, something else.
    using Start = std::function<bool(const AppPaths &paths, QString *error)>;

    explicit UiOpener(const AppPaths &paths, Start start = {}, QObject *parent = nullptr);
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
    const Start m_start;
    const bool m_isReal;
    QThread m_thread;
    QObject m_worker; // lives in m_thread
};

// The real Start, one per system.
bool startUi(const AppPaths &paths, QString *error);
// After the UI has shown a window: what it takes more to bring that to the front. On macOS a
// program cannot always do so by itself, and the one that the user clicked has to ask for it.
void bringUiForward(const AppPaths &paths);

} // namespace highraven
