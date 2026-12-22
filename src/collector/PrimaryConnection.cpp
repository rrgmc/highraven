#include "collector/PrimaryConnection.h"

#include <QFileInfo>
#include <QHttpHeaders>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Of an answer to the stream that is not one.
constexpr qsizetype kMaxRefusal = 64 * 1024;

} // namespace

PrimaryConnection::PrimaryConnection(const AppPaths &paths, const Fingerprint &primary,
                                     const QString &name, const Timing &timing, QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_primary(primary),
      m_name(name),
      m_timing(timing),
      m_list(paths),
      m_search(paths),
      m_pause(timing.firstPause)
{
    m_search.setWait(timing.link.searchFor);
    m_search.setPauses(timing.link.firstSearchPause, timing.link.lastSearchPause);
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &PrimaryConnection::listen);
    m_firstAnswer.setSingleShot(true);
    connect(&m_firstAnswer, &QTimer::timeout, this,
            [this] { breakOff(u"its stream does not begin"_s); });
    connect(&m_lookAtList, &QTimer::timeout, this, [this] { readList(false); });
    m_newer.setSingleShot(true);
    connect(&m_newer, &QTimer::timeout, this, [this] {
        readList(true);
        if (m_takenBack)
            giveUp();
    });
}

PrimaryConnection::~PrimaryConnection()
{
    drop();
    m_link.reset();
}

void PrimaryConnection::start()
{
    readList(true);
    m_lookAtList.start(m_timing.lookAtList);
}

void PrimaryConnection::lookNow()
{
    if (m_link && !m_takenBack && !m_hasMoved)
        m_link->lookNow();
}

std::optional<HostPort> PrimaryConnection::place() const
{
    return m_link ? m_link->place() : std::nullopt;
}

void PrimaryConnection::readList(bool always)
{
    if (m_hasMoved)
        return;
    const QFileInfo info(m_list.path());
    const std::pair<QDateTime, qint64> seen{info.lastModified(), info.size()};
    if (!always && seen == m_seen)
        return;
    m_seen = seen;
    QString error;
    const auto content = m_list.load(&error);
    if (!content) {
        // The message can hold paths of this machine. Until it is mended, what is known goes on.
        qWarning("cannot read this computer's list of collectors: %s", qPrintable(error));
        return;
    }
    const KnownCollector *known = content->find(m_primary);
    if (known && !known->collectorToken.isEmpty()) {
        take(*known);
        return;
    }
    // This computer moved to the one that took the primary's place, after its user's yes, which is
    // for its collector too (docs/protocol.md, "The secondaries move").
    const KnownCollector *next = content->movedTo(m_primary);
    if (next && !next->collectorToken.isEmpty()) {
        m_hasMoved = true;
        m_lookAtList.stop();
        m_retry.stop();
        m_newer.stop();
        drop();
        if (m_link)
            m_link->setPaused(true);
        setState(State::Away, u"this computer moved to \"%1\""_s.arg(next->name));
        emit moved(*next);
        return;
    }
    if (next && !m_takenBack) {
        drop();
        m_retry.stop();
        m_link.reset();
        m_token.clear();
        setState(
            State::NoToken,
            u"this computer moved from \"%1\" to \"%2\", which has no token for its collector: "
            "let it work as a secondary there"_s.arg(m_name, next->name));
        return;
    }
    if (m_takenBack) {
        // Not even the old one: this computer has forgotten the primary meanwhile.
        m_newer.stop();
        giveUp();
        return;
    }
    drop();
    m_retry.stop();
    m_link.reset();
    m_token.clear();
    m_takenBack.reset();
    m_newer.stop();
    setState(State::NoToken,
             u"this computer has no token of \"%1\" for its collector: let it work as a "
             "secondary there"_s.arg(m_name));
}

void PrimaryConnection::take(const KnownCollector &known)
{
    if (m_takenBack) {
        if (known.collectorToken == *m_takenBack) {
            if (m_link)
                m_link->update(known); // its addresses
            return;
        }
        // A newer one: the old one was replaced, not taken back.
        m_takenBack.reset();
        m_newer.stop();
        m_isRemoved = false;
    }
    if (!m_link) {
        m_link =
            std::make_unique<CollectorLink>(known, TokenKind::Collector, m_search, m_timing.link);
        connect(m_link.get(), &CollectorLink::stateChanged, this, &PrimaryConnection::linkChanged);
        m_token = known.collectorToken;
        setState(State::Away, u"looking for it"_s);
        m_link->start();
        return;
    }
    if (known.collectorToken != m_token) {
        drop(); // it carries the old one
        m_retry.stop();
        m_token = known.collectorToken;
        setState(State::Away, u"looking for it"_s);
    }
    m_link->update(known);
    m_link->setPaused(false);
}

bool PrimaryConnection::isAtASecondary() const
{
    return m_state == State::Away && (m_isReadOnly || (m_link && m_link->isOthersOff()));
}

void PrimaryConnection::linkChanged()
{
    if (!m_link || m_takenBack || m_hasMoved)
        return;
    switch (m_link->state()) {
    case CollectorLink::State::Answering:
        if (!m_reply && !m_retry.isActive()) {
            m_pause = m_timing.firstPause;
            m_retry.start(0);
        }
        return;
    case CollectorLink::State::Removed:
        takenBack(true);
        return;
    case CollectorLink::State::Refused:
        if (m_link->refusal() == "revoked"_L1) {
            takenBack(false);
            return;
        }
        drop();
        m_retry.stop();
        setState(State::Refused,
                 u"\"%1\" does not know this collector's token: let it work as a secondary there "
                 "again"_s.arg(m_name));
        return;
    case CollectorLink::State::Looking:
    case CollectorLink::State::Silent:
        // A stream that is open goes on: it notices by itself when it is over.
        m_retry.stop();
        if (!m_reply)
            setState(State::Away,
                     m_link->error().isEmpty() ? u"looking for it"_s : m_link->error());
        return;
    }
}

void PrimaryConnection::listen()
{
    drop();
    m_isFirst = true;
    m_reply = m_link->client().follow("/stream", {}, m_timing.silence);
    connect(m_reply, &PinnedReply::opened, this, [this](int status) {
        m_firstAnswer.stop();
        m_status = status;
    });
    connect(m_reply, &PinnedReply::received, this, &PrimaryConnection::read);
    connect(m_reply, &PinnedReply::finished, this, &PrimaryConnection::ended);
    m_firstAnswer.start(m_timing.firstAnswer);
}

void PrimaryConnection::read(const QByteArray &data)
{
    if (m_status != 200) {
        // An error is short: what is over that is nothing that it says.
        if (m_refusal.size() < kMaxRefusal)
            m_refusal += data;
        return;
    }
    const QPointer<PinnedReply> reply = m_reply;
    const bool makesSense = m_parser.add(data, [this, &reply](const auto &message) {
        if (m_reply && m_reply == reply) // what it led to may have ended this
            takeMessage(message);
    });
    if (!makesSense && m_reply && m_reply == reply)
        breakOff(u"its stream makes no sense"_s);
}

void PrimaryConnection::takeMessage(const EventStreamParser::Message &message)
{
    if (message.event == "revoked" || message.event == "removed") {
        takenBack(message.event == "removed");
        return;
    }
    if (std::exchange(m_isFirst, false)) {
        m_pause = m_timing.firstPause;
        m_isReadOnly = false;
        setState(State::Open);
        emit opened();
        return;
    }
    emit received(message.event);
}

void PrimaryConnection::ended(const PinnedAnswer &answer)
{
    const int status = m_status > 0 ? m_status : answer.status;
    if (status == 401) {
        // The link asks again, and learns whether it was taken back or removed.
        drop();
        setState(State::Away, u"it refused the token"_s);
        m_link->lookNow();
        return;
    }
    // A secondary itself, which is never copied from. It may become a primary again, so it is
    // asked again with the same pauses.
    if (status == 409 &&
        QJsonDocument::fromJson(m_refusal).object().value("error"_L1) == "read_only"_L1) {
        m_isReadOnly = true;
        breakOff(u"it is a secondary itself"_s);
        return;
    }
    breakOff(status == 200 ? u"it ended the stream"_s
             : status == 0 ? answer.error
                           : u"its stream answered with status %1"_s.arg(status));
}

void PrimaryConnection::breakOff(const QString &why)
{
    drop();
    setState(State::Away, why);
    if (m_link->isAnswering()) {
        m_retry.start(m_pause);
        m_pause = std::min(m_pause * 2, m_timing.longestPause);
        // It may be gone. Then the link looks for it with its own pauses.
        m_link->lookNow();
    }
}

void PrimaryConnection::drop()
{
    m_firstAnswer.stop();
    m_parser.clear();
    m_status = 0;
    m_refusal.clear();
    if (PinnedReply *reply = m_reply) {
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
    }
}

void PrimaryConnection::takenBack(bool removed)
{
    drop();
    m_retry.stop();
    if (m_takenBack)
        return;
    m_takenBack = m_token;
    m_isRemoved = removed;
    // The old token is no use any more.
    m_link->setPaused(true);
    setState(State::Away, u"it took the token back"_s);
    readList(true);
    if (m_takenBack)
        m_newer.start(m_timing.newerToken);
}

void PrimaryConnection::giveUp()
{
    if (m_state == State::TakenBack)
        return;
    setState(State::TakenBack,
             m_isRemoved
                 ? u"this computer was removed from \"%1\": the copied tokens for GitHub and "
                   "GitLab are deleted"_s.arg(m_name)
                 : u"\"%1\" took this collector's token back: the copied tokens for GitHub and "
                   "GitLab are deleted"_s.arg(m_name));
}

void PrimaryConnection::setState(State state, const QString &error)
{
    if (state == m_state && error == m_error)
        return;
    m_state = state;
    m_error = error;
    emit stateChanged();
}

} // namespace highraven
