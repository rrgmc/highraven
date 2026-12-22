#pragma once

#include <QMutex>
#include <QObject>
#include <QThreadPool>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>

namespace highraven
{

// Runs what can block, such as git or a file on a server, outside the event loop. The answer comes
// back in the thread that asked, or nothing once the limit is over: work that hangs holds up its
// own event for that long, and nobody else.
class Aside
{
public:
    Aside();
    // No answer comes after this. Work that hangs is left behind.
    ~Aside();
    Q_DISABLE_COPY_MOVE(Aside)

    // `work` takes copies of all that it needs. `then` is called once, never from inside run().
    template <typename Work, typename Then>
    void run(std::chrono::milliseconds limit, Work work, Then then)
    {
        using Result = std::invoke_result_t<Work>;
        auto answer = std::make_shared<std::optional<Then>>(std::move(then)); // until it is given
        const std::weak_ptr<Relay> open = m_relay;
        QTimer::singleShot(limit, Qt::PreciseTimer, &m_relay->object, [answer, open] {
            const auto relay = open.lock();
            if (relay && !relay->closed && *answer)
                (*std::exchange(*answer, std::nullopt))(std::optional<Result>());
        });
        m_pool->start(
            [relay = m_relay, answer = std::move(answer), work = std::move(work)]() mutable {
                auto result = std::make_shared<std::optional<Result>>(work());
                relay->post([answer = std::move(answer), result] {
                    if (*answer)
                        (*std::exchange(*answer, std::nullopt))(std::move(*result));
                });
            });
    }

private:
    // Outlives the Aside while work goes on.
    struct Relay {
        QMutex mutex;
        bool closed = false;
        QObject object;

        void post(std::function<void()> call)
        {
            const QMutexLocker locker(&mutex);
            if (!closed)
                QMetaObject::invokeMethod(&object, std::move(call), Qt::QueuedConnection);
        }
    };

    std::shared_ptr<Relay> m_relay;
    QThreadPool *m_pool;
};

} // namespace highraven
