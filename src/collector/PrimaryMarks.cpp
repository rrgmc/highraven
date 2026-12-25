#include "collector/PrimaryMarks.h"

#include "collector/Board.h"
#include "collector/PrimaryConnection.h"
#include "collector/StoreError.h"
#include "protocol/Json.h"
#include "secure/PinnedClient.h"

#include <QJsonArray>
#include <QLoggingCategory>
#include <QStringList>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Of an answer of GET /marks: the marks of the sessions of one computer that changed since.
constexpr qint64 kMaxAnswer = 16 * 1024 * 1024;

} // namespace

PrimaryMarks::PrimaryMarks(PrimaryConnection &connection, Board &board, const QString &primary,
                           const QString &name, const QString &machine, const Timing &timing,
                           std::function<Time()> clock, QObject *parent)
    : QObject(parent),
      m_connection(connection),
      m_board(board),
      m_primary(primary),
      m_name(name),
      m_machine(machine),
      m_timing(timing),
      m_clock(std::move(clock))
{
    m_soon.setSingleShot(true);
    connect(&m_soon, &QTimer::timeout, this, &PrimaryMarks::syncNow);
    connect(&m_every, &QTimer::timeout, this, &PrimaryMarks::syncNow);
    connect(&board, &Board::markMade, this, [this] {
        if (m_connection.state() == PrimaryConnection::State::Open)
            m_soon.start(m_timing.afterMark);
        // Else the next stream begins with a round.
    });
    connect(&connection, &PrimaryConnection::stateChanged, this, &PrimaryMarks::connectionChanged);
    connectionChanged();
}

PrimaryMarks::~PrimaryMarks()
{
    stop();
}

QJsonObject PrimaryMarks::status() const
{
    return {
        {"synced_at"_L1, isSet(m_syncedAt) ? QJsonValue(timeToText(m_syncedAt)) : QJsonValue::Null},
        {"error"_L1, m_error}};
}

void PrimaryMarks::connectionChanged()
{
    if (m_connection.state() == PrimaryConnection::State::Open) {
        if (!m_every.isActive())
            m_every.start(m_timing.every);
        return;
    }
    m_every.stop();
    m_soon.stop();
    m_kinds.reset(); // it can come back as another version
    if (m_isRunning) {
        stop();
        finish(u"the connection to \"%1\" ended"_s.arg(m_name));
    }
}

void PrimaryMarks::syncNow()
{
    m_soon.stop();
    if (m_isRunning) {
        m_again = true;
        return;
    }
    if (m_connection.state() != PrimaryConnection::State::Open || !m_connection.client())
        return;
    try {
        // Before the first copy, a category's ID would name another one on the primary.
        if (m_board.categoriesFrom() != m_primary)
            return;
    } catch (const StoreError &error) {
        m_isRunning = true;
        finish(error.message());
        return;
    }
    m_isRunning = true;
    m_isFetched = false;
    m_sent = 0;
    m_unknown = 0;
    m_taken = 0;
    if (m_kinds)
        send();
    else
        fetch();
}

void PrimaryMarks::send()
{
    try {
        m_toSend = m_board.pendingMarks(m_machine, *m_kinds);
    } catch (const StoreError &error) {
        finish(error.message());
        return;
    }
    if (!m_toSend.isEmpty())
        m_isFetched = false;
    sendNext();
}

void PrimaryMarks::sendNext()
{
    if (m_toSend.isEmpty()) {
        if (m_isFetched)
            finishWell();
        else
            fetch();
        return;
    }
    PinnedClient *client = m_connection.client();
    if (!client) {
        finish(u"the connection to \"%1\" ended"_s.arg(m_name));
        return;
    }
    const qsizetype count = std::min(m_toSend.size(), std::max<qsizetype>(m_timing.batch, 1));
    m_sending = m_toSend.first(count);
    m_toSend.remove(0, count);
    m_reply =
        client->send("POST", "/marks", {{"marks"_L1, toJsonArray(m_sending)}}, m_timing.limit);
    connect(m_reply, &PinnedReply::finished, this, &PrimaryMarks::sent);
}

void PrimaryMarks::sent(const PinnedAnswer &answer)
{
    m_reply = nullptr;
    if (!isGood(answer))
        return;
    QStringList unknown;
    const QJsonArray sessions = answer.json()->value("unknown"_L1).toArray();
    for (const QJsonValue &session : sessions)
        unknown.append(session.toString());
    try {
        m_board.acknowledgeMarks(m_sending, unknown);
    } catch (const StoreError &error) {
        finish(error.message());
        return;
    }
    m_sent += m_sending.size();
    m_unknown += unknown.size();
    m_sending.clear();
    sendNext();
}

void PrimaryMarks::fetch()
{
    PinnedClient *client = m_connection.client();
    if (!client) {
        finish(u"the connection to \"%1\" ended"_s.arg(m_name));
        return;
    }
    qint64 since = 0;
    try {
        since = m_board.marksFetched();
    } catch (const StoreError &error) {
        finish(error.message());
        return;
    }
    // It leaves out the kinds that are not named.
    static const QByteArray kinds =
        SessionMark::namesOf(SessionMark::allKinds()).join(u',').toLatin1();
    m_reply = client->send("GET", "/marks?since=" + QByteArray::number(since) + "&kinds=" + kinds,
                           {}, m_timing.limit, kMaxAnswer);
    connect(m_reply, &PinnedReply::finished, this, &PrimaryMarks::fetched);
}

void PrimaryMarks::fetched(const PinnedAnswer &answer)
{
    m_reply = nullptr;
    if (!isGood(answer))
        return;
    const QJsonObject json = *answer.json();
    const QJsonValue entries = json.value("marks"_L1);
    const QJsonValue newest = json.value("newest"_L1);
    if (!entries.isArray() || !newest.isDouble() || newest.toInteger(-1) < 0) {
        finish(u"the marks of \"%1\" make no sense"_s.arg(m_name));
        return;
    }
    QList<SessionMark> marks;
    for (const QJsonValue &entry : entries.toArray()) {
        QString error;
        const QList<SessionMark> read = SessionMark::fromJson(entry.toObject(), &error);
        if (read.isEmpty()) {
            finish(u"the marks of \"%1\" make no sense: %2"_s.arg(m_name, error));
            return;
        }
        marks.append(read);
    }
    try {
        m_board.takePrimaryMarks(marks, newest.toInteger(), m_machine);
    } catch (const StoreError &error) {
        finish(error.message());
        return;
    }
    m_isFetched = true;
    m_taken += marks.size();
    if (!m_kinds) {
        const QStringList kinds = textsAt(json, "kinds"_L1);
        m_kinds = kinds.isEmpty() ? SessionMark::firstKinds() : SessionMark::kindsOf(kinds);
        send();
        return;
    }
    finishWell();
}

void PrimaryMarks::finishWell()
{
    if (m_sent > 0 || m_taken > 0) {
        qInfo("marks with \"%s\": %lld sent, %lld of sessions that it does not know yet, %lld "
              "taken",
              qPrintable(m_name), static_cast<long long>(m_sent), static_cast<long long>(m_unknown),
              static_cast<long long>(m_taken));
    }
    m_syncedAt = m_clock();
    finish({});
}

bool PrimaryMarks::isGood(const PinnedAnswer &answer)
{
    const auto json = answer.json();
    if (answer.result != PinnedAnswer::Result::Answered) {
        // The stream breaks too, and the next one begins with a round.
        finish(u"cannot reach \"%1\" for the marks now: %2"_s.arg(m_name, answer.error));
        return false;
    }
    if (answer.status == 200 && json)
        return true;
    if (answer.status == 401) {
        m_connection.lookNow(); // it learns whether the token was taken back
        finish(u"\"%1\" refused the token"_s.arg(m_name));
    } else if (answer.status == 404) {
        finish(u"\"%1\" is too old to take marks: it needs an upgrade"_s.arg(m_name));
    } else if (answer.status == 409 && json && json->value("error"_L1) == "read_only"_L1) {
        finish(u"\"%1\" is a secondary itself, and takes no marks"_s.arg(m_name));
    } else {
        const QString message = json ? json->value("message"_L1).toString() : QString();
        finish(u"\"%1\" did not take the marks: %2"_s.arg(
            m_name, message.isEmpty() ? u"status %1"_s.arg(answer.status) : message));
    }
    return false;
}

void PrimaryMarks::finish(const QString &error)
{
    m_isRunning = false;
    m_toSend.clear();
    m_sending.clear();
    if (error != m_error) {
        if (!error.isEmpty())
            qWarning("the marks wait for the next time: %s", qPrintable(error));
        m_error = error;
    }
    emit roundEnded();
    if (std::exchange(m_again, false))
        syncNow();
}

void PrimaryMarks::stop()
{
    if (PinnedReply *reply = m_reply) {
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
    }
}

} // namespace highraven
