#include "ui/data/CollectorClient.h"

#include "protocol/Json.h"
#include "ui/data/CollectorChoice.h"

#include <QJsonDocument>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Enough for the body of an error.
constexpr qsizetype kMaxRefusal = 16 * 1024;

QByteArray encoded(const QString &path, const QUrlQuery &query)
{
    QUrl url;
    url.setPath(path, QUrl::DecodedMode); // what has a meaning in an address is encoded
    if (!query.isEmpty())
        url.setQuery(query);
    return url.toEncoded();
}

// Why a request got no answer.
QString noAnswer(const PinnedAnswer &answer, const CollectorChoice &choice)
{
    const QString address = choice.current() ? choice.current()->address : QString();
    switch (answer.result) {
    case PinnedAnswer::Result::WrongServer:
        return CollectorClient::tr("Something else than this collector answers at %1.")
            .arg(address);
    case PinnedAnswer::Result::TooLarge:
        return CollectorClient::tr("The collector's answer is too large.");
    default:
        return address.isEmpty() ? CollectorClient::tr("The collector was not found.")
                                 : CollectorClient::tr("No collector answers at %1.").arg(address);
    }
}

QString removed()
{
    return CollectorClient::tr(
        "This computer was removed from the collector. Connect to it again to see its sessions.");
}

// What an answer that is an error says, in the user's words when it is something they can act on.
QString wordsFor(int status, const QJsonObject &json)
{
    switch (status) {
    case 401:
        if (json.value("error"_L1) == "removed"_L1)
            return removed();
        [[fallthrough]];
    case 403:
        return CollectorClient::tr("The collector does not accept this computer's token.");
    case 426:
        return CollectorClient::tr("The collector is older than this app. Update the collector.");
    default:
        break;
    }
    const QString message = json.value("message"_L1).toString();
    return message.isEmpty() ? CollectorClient::tr("The collector answered %1.").arg(status)
                             : message;
}

} // namespace

CollectorClient::CollectorClient(CollectorChoice &choice, const Timing &timing, QObject *parent)
    : QObject(parent), m_choice(choice), m_timing(timing), m_wait(timing.firstRetry)
{
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &CollectorClient::connectStream);
    m_firstAnswer.setSingleShot(true);
    connect(&m_firstAnswer, &QTimer::timeout, this, [this] {
        if (m_stream)
            m_stream->abort(); // then streamEnded()
    });
    m_tellAgain.setSingleShot(true);
    connect(&m_tellAgain, &QTimer::timeout, this, [this] {
        // Otherwise the next stream says it.
        if (m_state == State::Connected && !m_followed.isEmpty())
            tellFollowing(m_followed, true);
    });
    connect(&choice, &CollectorChoice::currentChanged, this, [this] {
        if (!m_started || m_paused)
            return;
        const auto now = m_choice.current();
        stopFollowing(now ? now->id : QString());
        closeStream();
        setState(m_choice.current() ? State::Connecting : State::NoCollector, m_choice.problem());
        reconnect();
    });
    connect(&choice, &CollectorChoice::currentAnswers, this, [this] {
        if (m_started && m_state != State::Connected && !m_stream)
            reconnect();
    });
}

CollectorClient::CollectorClient(CustomTransport, CollectorChoice &choice, QObject *parent)
    : QObject(parent), m_choice(choice), m_timing(), m_wait(m_timing.firstRetry)
{
}

CollectorClient::~CollectorClient()
{
    closeStream();
}

void CollectorClient::start()
{
    m_started = true;
    reconnect();
}

void CollectorClient::setPaused(bool paused)
{
    if (std::exchange(m_paused, paused) == paused)
        return;
    if (paused) {
        m_retry.stop();
        stopFollowing();
        closeStream();
        setState(State::Paused);
    } else {
        setState(m_choice.current() ? State::Connecting : State::NoCollector, m_choice.problem());
        if (m_started)
            reconnect();
    }
}

void CollectorClient::reconnect()
{
    if (m_paused)
        return;
    m_wait = m_timing.firstRetry;
    m_retry.start(0);
}

void CollectorClient::connectStream()
{
    closeStream();
    PinnedClient *client = m_choice.client();
    if (!client) {
        setState(State::NoCollector, m_choice.problem());
        retryLater();
        return;
    }
    if (m_state == State::NoCollector)
        setState(State::Connecting);
    m_stream = client->follow("/stream", {}, m_timing.silence);
    connect(m_stream, &PinnedReply::opened, this, [this](int status) {
        m_firstAnswer.stop();
        m_status = status;
    });
    connect(m_stream, &PinnedReply::received, this, &CollectorClient::read);
    connect(m_stream, &PinnedReply::finished, this, &CollectorClient::streamEnded);
    m_firstAnswer.start(m_timing.firstAnswer);
}

void CollectorClient::closeStream()
{
    m_firstAnswer.stop();
    m_parser.clear();
    m_status = 0;
    m_refusal.clear();
    cancel(std::exchange(m_stream, nullptr));
}

void CollectorClient::read(const QByteArray &data)
{
    if (m_status != 200) {
        m_refusal += data.first(qMin(data.size(), kMaxRefusal - m_refusal.size()));
        return;
    }
    const QPointer<PinnedReply> stream = m_stream;
    const bool makesSense = m_parser.add(data, [this, &stream](const auto &message) {
        if (stream && m_stream == stream) // what it led to may have closed it
            take(message);
    });
    if (!makesSense && stream && m_stream == stream) {
        closeStream();
        setState(State::Offline, tr("The collector's answer makes no sense."));
        retryLater();
    }
}

void CollectorClient::take(const EventStreamParser::Message &message)
{
    const QJsonObject data = QJsonDocument::fromJson(message.data).object();
    if (message.event == "reset") {
        m_wait = m_timing.firstRetry;
        // With each stream, as it counts for as long as that is open.
        if (const auto now = m_choice.current()) {
            m_tellAgain.stop();
            m_followed = now->id;
            tellFollowing(now->id, true);
        }
        setState(State::Connected);
        emit reset(message.id ? message.id->toLongLong() : 0);
    } else if (message.event == "session") {
        emit sessionChanged(Session::fromJson(data));
    } else if (message.event == "categories") {
        emit categoriesChanged(Categories::fromJson(data));
    } else if (message.event == "looks") {
        emit looksChanged(PillLooks::fromJson(data.value(QLatin1StringView("looks")).toArray()));
    } else if (message.event == "accounts") {
        emit accountsChanged(
            fromJsonArray<Account>(data.value(QLatin1StringView("accounts")).toArray()));
    } else if (message.event == "activity") {
        emit activityChanged();
    } else if (message.event == "forges") {
        emit forgeTroublesChanged(
            fromJsonArray<ForgeTrouble>(data.value(QLatin1StringView("troubles")).toArray()));
    } else if (message.event == "usage") {
        emit usageChanged(
            fromJsonArray<UsageReading>(data.value(QLatin1StringView("usage")).toArray()));
    } else if (message.event == "load") {
        emit machineLoadsChanged(
            fromJsonArray<MachineLoad>(data.value(QLatin1StringView("load")).toArray()));
    } else if (message.event == "settings") {
        emit settingsChanged();
    } else if (message.event == "notice") {
        emit noticeSent(Notice::fromJson(data));
    } else if (message.event == "handled") {
        QList<qint64> ids;
        const QJsonArray sent = data.value(QLatin1StringView("notices")).toArray();
        for (const QJsonValue &one : sent)
            ids.append(one.toInteger());
        emit noticesHandled(ids);
    } else if (message.event == "removed") {
        closeStream();
        m_wait = m_timing.lastRetry;
        setState(State::Refused, removed());
        m_choice.failed();
        retryLater();
    }
}

void CollectorClient::streamEnded(const PinnedAnswer &answer)
{
    const int status = m_status > 0 ? m_status : answer.status;
    QString problem;
    if (status == 0)
        problem = noAnswer(answer, m_choice);
    else if (status == 200)
        problem = answer.result == PinnedAnswer::Result::TimedOut
                      ? tr("The collector has stopped answering.")
                      : tr("The collector has stopped.");
    else
        problem = wordsFor(status, QJsonDocument::fromJson(m_refusal).object());
    closeStream();
    // One that is stopping, or whose database failed, is there again soon.
    const bool isRefusal = status >= 400 && status < 500;
    if (isRefusal)
        m_wait = m_timing.lastRetry;
    setState(isRefusal ? State::Refused : State::Offline, problem);
    m_choice.failed();
    retryLater();
}

void CollectorClient::tellFollowing(const QString &id, bool following)
{
    m_toTell.insert(id, following); // in place of what still waits
    tellNext(id);
}

// One request at a time to each collector: two on their way at once can overtake each other, and
// the collector keeps the last one that it gets.
void CollectorClient::tellNext(const QString &id)
{
    if (m_telling.contains(id) || !m_toTell.contains(id))
        return;
    const bool following = m_toTell.take(id);
    PinnedClient *client = m_choice.client(id);
    if (!client)
        return;
    m_telling.insert(id);
    PinnedReply *reply =
        client->send("PUT", "/following", {{"following"_L1, following}}, m_timing.request);
    connect(reply, &PinnedReply::finished, this, [this, id, following](const PinnedAnswer &answer) {
        m_telling.remove(id);
        // One that has lost the stream meanwhile answers 409: then the next stream says it again.
        // After no answer or a failure this stream has to.
        const bool failed = answer.result != PinnedAnswer::Result::Answered || answer.status >= 500;
        if (following && failed && id == m_followed)
            m_tellAgain.start(m_timing.lastRetry);
        // Later, as the client may be on its way out.
        QMetaObject::invokeMethod(this, [this, id] { tellNext(id); }, Qt::QueuedConnection);
    });
}

void CollectorClient::stopFollowing(const QString &except)
{
    const QString followed = std::exchange(m_followed, {});
    if (!followed.isEmpty() && followed != except)
        tellFollowing(followed, false);
}

void CollectorClient::retryLater()
{
    if (m_retry.isActive())
        return; // another collector was chosen meanwhile
    m_retry.start(m_wait);
    m_wait = std::min(m_wait * 2, m_timing.lastRetry);
}

void CollectorClient::setState(State state, const QString &problem)
{
    if (m_state == state && m_problem == problem)
        return;
    m_state = state;
    m_problem = problem;
    emit stateChanged();
}

PinnedReply *CollectorClient::get(const QString &path, const QUrlQuery &query, QObject *context,
                                  const Done &done)
{
    return ask("GET", encoded(path, query), {}, context, done);
}

PinnedReply *CollectorClient::send(const QByteArray &method, const QString &path,
                                   const QJsonObject &body, QObject *context, const Done &done)
{
    return ask(method, encoded(path, {}), body, context, done);
}

PinnedReply *CollectorClient::ask(const QByteArray &method, const QByteArray &path,
                                  const QJsonObject &body, QObject *context, const Done &done)
{
    PinnedClient *client = m_choice.client();
    if (!client) {
        QMetaObject::invokeMethod(
            context, [done] { done({.status = 0, .json = {}, .error = tr("No collector.")}); },
            Qt::QueuedConnection);
        return nullptr;
    }
    PinnedReply *reply = client->send(method, path, body, m_timing.request);
    connect(reply, &PinnedReply::finished, context,
            [this, self = QPointer(this), done](const PinnedAnswer &pinned) {
                Answer answer;
                answer.status = pinned.status;
                const auto json = pinned.json();
                answer.json = json.value_or(QJsonObject());
                if (pinned.result != PinnedAnswer::Result::Answered)
                    answer.error = self ? noAnswer(pinned, m_choice) : tr("No collector.");
                else if (answer.status < 200 || answer.status > 299)
                    answer.error = wordsFor(answer.status, answer.json);
                else if (!pinned.body.isEmpty() && !json)
                    answer.error = tr("The collector's answer makes no sense.");
                done(answer);
            });
    return reply;
}

void CollectorClient::cancel(PinnedReply *reply)
{
    if (!reply)
        return;
    reply->disconnect(); // nobody is told
    reply->abort();
}

} // namespace highraven
