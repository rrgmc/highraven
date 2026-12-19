#include "platform/channel/UiOpener.h"

#include "platform/channel/UiChannel.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Enough for one that runs. The other is for one that starts.
constexpr int kAskMs = 1000;
constexpr int kStartMs = 15000;

} // namespace

UiOpener::UiOpener(const AppPaths &paths, Start start, QObject *parent)
    : QObject(parent), m_paths(paths), m_start(start ? start : Start(startUi)), m_isReal(!start)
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
    const QJsonObject request =
        sessionId.isEmpty() ? uichannel::request(uichannel::show)
                            : uichannel::request(uichannel::openSession, {{u"id"_s, sessionId}});
    auto answer = uichannel::send(m_paths, request, kAskMs);
    if (answer == uichannel::Answer::NoUi) {
        if (QString error; !m_start(m_paths, &error)) {
            QMetaObject::invokeMethod(this, [this, error] { emit failed(error); });
            return;
        }
        answer = uichannel::send(m_paths, request, kStartMs);
    }
    if (answer == uichannel::Answer::Done && m_isReal)
        bringUiForward(m_paths);
    // In the opener's own thread, whoever listens and however.
    QMetaObject::invokeMethod(this, [this, sessionId, done = answer == uichannel::Answer::Done] {
        if (done)
            emit opened(sessionId);
        else
            emit failed(u"the UI does not answer"_s);
    });
}

} // namespace highraven
