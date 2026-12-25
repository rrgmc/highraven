#include "platform/channel/UiOpener.h"

#include "platform/channel/UiChannel.h"

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Enough for one that runs. The other is for one that starts.
constexpr int kAskMs = 1000;
constexpr int kStartMs = 15000;

} // namespace

bool openInUi(const AppPaths &paths, const QString &sessionId, const UiStart &start, QString *error)
{
    const QJsonObject request =
        sessionId.isEmpty() ? uichannel::request(uichannel::show)
                            : uichannel::request(uichannel::openSession, {{u"id"_s, sessionId}});
    auto answer = uichannel::send(paths, request, kAskMs);
    if (answer == uichannel::Answer::NoUi) {
        if (!(start ? start(paths, error) : startUi(paths, error)))
            return false;
        answer = uichannel::send(paths, request, kStartMs);
    }
    if (answer != uichannel::Answer::Done) {
        *error = u"the UI does not answer"_s;
        return false;
    }
    if (!start)
        bringUiForward(paths);
    return true;
}

UiOpener::UiOpener(const AppPaths &paths, UiStart start, QObject *parent)
    : QObject(parent), m_paths(paths), m_start(std::move(start))
{
    m_worker.moveToThread(&m_thread);
    m_thread.start();
}

UiOpener::~UiOpener()
{
    m_thread.quit();
    m_thread.wait();
}

void UiOpener::open(const QString &sessionId)
{
    QMetaObject::invokeMethod(&m_worker, [this, sessionId] { ask(sessionId); });
}

void UiOpener::ask(const QString &sessionId)
{
    QString error;
    const bool done = openInUi(m_paths, sessionId, m_start, &error);
    // In the opener's own thread, whoever listens and however.
    QMetaObject::invokeMethod(this, [this, sessionId, done, error] {
        if (done)
            emit opened(sessionId);
        else
            emit failed(error);
    });
}

} // namespace highraven
