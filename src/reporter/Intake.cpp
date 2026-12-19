#include "reporter/Intake.h"

#include "platform/core/AppPaths.h"
#include "reporter/Endpoint.h"
#include "reporter/HandledIds.h"
#include "reporter/HookListener.h"
#include "reporter/Log.h"
#include "reporter/Spool.h"

#include <highraven/Version.h>

#include <QElapsedTimer>
#include <QHash>
#include <QQueue>
#include <QSet>
#include <QTimer>

#include <utility>

namespace highraven
{

namespace
{

// How long the worker handles events before it looks at its connections again.
constexpr qint64 kTurn = 10;

// Work that takes longer than this, in milliseconds, has its event in the spool meanwhile: a turn's
// end is held, and waits for its transcript, and nobody else has it if Reporter is killed then.
constexpr qint64 kQuick = 20;

} // namespace

class IntakeWorker : public QObject
{
    Q_OBJECT

public:
    IntakeWorker(Intake &owner, const AppPaths &paths, const Intake::Options &options)
        : m_owner(owner),
          m_options(options),
          m_spool(paths),
          m_ids(paths),
          m_endpoint(paths),
          m_listener(m_endpoint.token(), this),
          m_step(this),
          m_look(this),
          m_keep(this)
    {
        m_clock.start();
        m_keep.setInterval(kQuick);
        connect(&m_keep, &QTimer::timeout, this, &IntakeWorker::keepSlowOnes);
        m_step.setSingleShot(true);
        connect(&m_step, &QTimer::timeout, this, &IntakeWorker::step);
        connect(&m_look, &QTimer::timeout, this, &IntakeWorker::lookAtSpool);
        connect(&m_listener, &HookListener::received, this,
                [this](const QByteArray &body, const QDateTime &arrived) {
                    m_waiting.enqueue({body, arrived, {}});
                    lookAtSpool();
                });
    }

    // The port, or 0 with a reason in `error`.
    quint16 start(QString *error)
    {
        if (!m_listener.listen(m_options.port)) {
            *error = m_listener.errorString();
            return 0;
        }
        if (!m_endpoint.announce(m_listener.port(), error)) {
            m_listener.close();
            return 0;
        }
        m_look.start(m_options.spoolInterval);
        lookAtSpool();
        return m_listener.port();
    }

    void stopTaking(Intake::Stop why)
    {
        m_look.stop();
        m_step.stop();
        m_keep.stop();
        // First the file, so that no hook finds the port closed and starts Reporter again.
        QString error;
        if (!m_endpoint.withdraw(why == Intake::Stop::OnPurpose, &error))
            qCWarning(reporterLog) << "The stop cannot be written down:" << error;
        m_listener.close();
        m_files.clear();
    }

    void finish()
    {
        while (!m_waiting.isEmpty()) {
            const std::optional<HandOver> event = parsed(m_waiting.dequeue());
            if (event && !isKnown(event->id))
                m_inHand.insert(event->id, {*event, {}, 0});
        }
        for (const InHand &item : std::as_const(m_inHand)) {
            QString error;
            if (item.file.path.isEmpty() && !m_spool.write(item.event, &error))
                qCWarning(reporterLog) << "Event" << item.event.id << "is lost:" << error;
        }
        m_inHand.clear();
    }

    void afterEvents(std::function<void()> then)
    {
        m_afterEvents.append(std::move(then));
        lookAtSpool();
    }

    void handled(const QString &id)
    {
        const InHand item = m_inHand.take(id);
        m_ids.add(id);
        if (!item.file.path.isEmpty())
            Spool::remove(item.file);
    }

private:
    // An event that arrived, parsed when its turn comes.
    struct Arrived {
        QByteArray body;
        QDateTime when;
        std::optional<HandOver> event;
    };
    // An event that the sink has.
    struct InHand {
        HandOver event;
        Spool::File file; // its copy in the spool, when there is one
        qint64 since = 0; // m_clock's time
    };

    void lookAtSpool()
    {
        m_spoolChanged = true;
        if (!m_step.isActive())
            m_step.start(0);
    }

    bool isKnown(const QString &id) const { return m_inHand.contains(id) || m_ids.contains(id); }

    static std::optional<HandOver> parsed(const Arrived &arrived)
    {
        if (arrived.event)
            return arrived.event;
        std::optional<HandOver> event = HandOver::fromJson(arrived.body);
        if (event)
            event->arrived = arrived.when;
        else
            qCWarning(reporterLog) << "A hook handed over something that is not an event";
        return event;
    }

    // Handles what waits, for one turn.
    void step()
    {
        QElapsedTimer turn;
        turn.start();
        while (!turn.hasExpired(kTurn)) {
            if (m_spoolChanged)
                readFolder();
            if (!m_waiting.isEmpty() && !m_waiting.head().event) {
                m_waiting.head().event = parsed(m_waiting.head());
                if (!m_waiting.head().event) {
                    m_waiting.dequeue();
                    continue;
                }
            }
            if (!m_files.isEmpty() && (m_waiting.isEmpty() || beganFirst(m_files.head())))
                takeFile(m_files.dequeue());
            else if (!m_waiting.isEmpty())
                give(*m_waiting.dequeue().event, {});
            else {
                tellThatAllIsGiven();
                return;
            }
        }
        m_step.start(0);
    }

    void tellThatAllIsGiven()
    {
        // The same way as the events, so behind them.
        for (const auto &then : std::exchange(m_afterEvents, {}))
            QMetaObject::invokeMethod(&m_owner, then, Qt::QueuedConnection);
    }

    // Whether a spooled event began before the one that arrived first.
    bool beganFirst(const Spool::File &file) const
    {
        return file.time / 1000 <= m_waiting.head().event->at.toMSecsSinceEpoch();
    }

    void readFolder()
    {
        m_spoolChanged = false;
        m_files.clear();
        for (const Spool::File &file : m_spool.files()) {
            if (m_ids.contains(file.id))
                Spool::remove(file);
            else if (const auto item = m_inHand.find(file.id); item != m_inHand.end())
                item->file = file; // goes when the sink has finished
            else
                m_files.enqueue(file);
        }
    }

    void takeFile(const Spool::File &file)
    {
        const std::optional<QByteArray> content = Spool::read(file);
        if (!content)
            return; // the hook took it back, or something holds it: the next look tells
        std::optional<HandOver> event = HandOver::fromJson(*content);
        if (!event || event->id != file.id) {
            qCWarning(reporterLog) << "Spooled event" << file.id << "cannot be read";
            Spool::remove(file);
            return;
        }
        event->arrived = QDateTime::currentDateTimeUtc();
        event->spooled = true;
        give(*event, file);
    }

    void give(const HandOver &event, const Spool::File &file)
    {
        if (isKnown(event.id))
            return; // a copy of it in the spool goes at the next look
        if (event.version != QLatin1String(kVersion) && !m_versions.contains(event.version)) {
            m_versions.insert(event.version);
            qCInfo(reporterLog) << "Hooks of version" << event.version << "report to version"
                                << kVersion;
        }
        m_inHand.insert(event.id, {event, file, m_clock.elapsed()});
        if (file.path.isEmpty() && !m_keep.isActive())
            m_keep.start();
        QMetaObject::invokeMethod(
            &m_owner, [&owner = m_owner, event] { owner.deliver(event); }, Qt::QueuedConnection);
    }

    void keepSlowOnes()
    {
        QElapsedTimer turn;
        turn.start();
        bool isAnyLeft = false;
        for (InHand &item : m_inHand) {
            if (!item.file.path.isEmpty())
                continue;
            QString error;
            if (turn.hasExpired(kTurn) || m_clock.elapsed() - item.since < kQuick)
                isAnyLeft = true;
            else if (!m_spool.write(item.event, &error, &item.file))
                item.file.path.clear(); // tried again, and at the latest when Reporter stops
        }
        if (!isAnyLeft)
            m_keep.stop();
    }

    Intake &m_owner;
    Intake::Options m_options;
    Spool m_spool;
    HandledIds m_ids;
    Endpoint m_endpoint;
    HookListener m_listener;
    QTimer m_step;
    QTimer m_look;
    QTimer m_keep;
    QElapsedTimer m_clock;
    bool m_spoolChanged = false;
    QQueue<Arrived> m_waiting;
    QQueue<Spool::File> m_files; // the ones that nobody has yet
    QHash<QString, InHand> m_inHand;
    QSet<QString> m_versions;
    QList<std::function<void()>> m_afterEvents;
};

Intake::Intake(const AppPaths &paths, HandOverSink &sink, const Options &options, QObject *parent)
    : QObject(parent), m_sink(sink), m_worker(new IntakeWorker(*this, paths, options))
{
    m_thread.setObjectName(QStringLiteral("Intake"));
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread.start();
}

Intake::~Intake()
{
    stop();
    m_thread.quit();
    m_thread.wait();
}

bool Intake::start(QString *error)
{
    QMetaObject::invokeMethod(
        m_worker, [this, error] { return m_worker->start(error); }, Qt::BlockingQueuedConnection,
        &m_port);
    m_taking = m_port != 0;
    m_stopped = !m_taking;
    return m_taking;
}

void Intake::afterEvents(std::function<void()> then)
{
    QMetaObject::invokeMethod(
        m_worker,
        [worker = m_worker, then = std::move(then)]() mutable {
            worker->afterEvents(std::move(then));
        },
        Qt::QueuedConnection);
}

void Intake::handled(const QString &id)
{
    QMetaObject::invokeMethod(
        m_worker, [worker = m_worker, id] { worker->handled(id); }, Qt::QueuedConnection);
}

void Intake::stopTaking(Stop why)
{
    if (!m_taking)
        return;
    m_taking = false;
    QMetaObject::invokeMethod(
        m_worker, [this, why] { m_worker->stopTaking(why); }, Qt::BlockingQueuedConnection);
}

void Intake::stop()
{
    stopTaking(Stop::Ending);
    if (m_stopped)
        return;
    m_stopped = true;
    QMetaObject::invokeMethod(
        m_worker, [this] { m_worker->finish(); }, Qt::BlockingQueuedConnection);
}

void Intake::deliver(const HandOver &event)
{
    if (!m_stopped) // else it is back in the spool
        m_sink.take(event);
}

} // namespace highraven

#include "Intake.moc"
