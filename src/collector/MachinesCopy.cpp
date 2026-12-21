#include "collector/MachinesCopy.h"

#include "collector/Machines.h"
#include "collector/PrimaryConnection.h"
#include "collector/StoreError.h"
#include "secure/PinnedClient.h"

#include <QLoggingCategory>

#include <chrono>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr auto kAnswerLimit = 30s;

} // namespace

MachinesCopy::MachinesCopy(PrimaryConnection &connection, Machines &machines, const Successor &own,
                           const Fingerprint &primary, const QString &name, QObject *parent)
    : QObject(parent),
      m_connection(connection),
      m_machines(machines),
      m_own(own),
      m_primary(primary),
      m_name(name)
{
    connect(&connection, &PrimaryConnection::opened, this, &MachinesCopy::opened);
    connect(&connection, &PrimaryConnection::received, this, [this](const QByteArray &event) {
        if (event == "successors") {
            m_mustAsk = true;
            next();
        }
    });
    connect(&connection, &PrimaryConnection::stateChanged, this, &MachinesCopy::connectionChanged);
}

MachinesCopy::~MachinesCopy()
{
    drop();
}

QJsonObject MachinesCopy::status() const
{
    const auto kept = m_machines.primaryMachines();
    return {{"revision"_L1, kept ? QJsonValue(kept->revision) : QJsonValue(QJsonValue::Null)},
            {"machines"_L1, kept ? kept->machines.size() : 0}};
}

void MachinesCopy::opened()
{
    // As it opens each copy: the primary may have lost it, or it has another key now.
    m_mustName = true;
    m_mustAsk = true;
    next();
}

void MachinesCopy::connectionChanged()
{
    if (m_connection.state() == PrimaryConnection::State::Open)
        return; // opened() names it
    drop();
    if (m_connection.state() != PrimaryConnection::State::TakenBack)
        return; // it goes on with the list it has
    try {
        m_machines.dropPrimaryMachines();
    } catch (const StoreError &error) {
        qWarning("cannot delete the machines of the primary \"%s\": %s", qPrintable(m_name),
                 qPrintable(error.message()));
    }
}

void MachinesCopy::next()
{
    PinnedClient *client = m_connection.client();
    if (m_reply || !client || m_connection.state() != PrimaryConnection::State::Open)
        return;
    if (m_mustName) {
        m_mustName = false;
        m_reply = client->send("PUT", "/machines/this/collector", m_own.toJson(), kAnswerLimit);
        connect(m_reply, &PinnedReply::finished, this, &MachinesCopy::named);
        return;
    }
    if (!m_mustAsk)
        return;
    m_mustAsk = false;
    m_reply = client->send("GET", "/successors/machines", {}, kAnswerLimit);
    connect(m_reply, &PinnedReply::finished, this, &MachinesCopy::heard);
}

void MachinesCopy::named(const PinnedAnswer &answer)
{
    m_reply = nullptr;
    if (answer.result != PinnedAnswer::Result::Answered) {
        // The stream breaks too, and the next one names it again.
        note(u"cannot name this collector to \"%1\" now: %2"_s.arg(m_name, answer.error));
        return;
    }
    if (answer.status == 404) {
        // It does not know of successors at all, so there is no list to ask for.
        m_mustAsk = false;
        note(u"\"%1\" is too old to prepare for a new primary"_s.arg(m_name));
        return;
    }
    if (answer.status == 401) {
        m_connection.lookNow(); // it learns whether it was taken back
        return;
    }
    if (answer.status / 100 != 2) {
        note(u"\"%1\" did not take the name of this collector: status %2"_s.arg(m_name).arg(
            answer.status));
    }
    next();
}

void MachinesCopy::heard(const PinnedAnswer &answer)
{
    m_reply = nullptr;
    const auto json = answer.json();
    if (answer.result != PinnedAnswer::Result::Answered) {
        note(u"cannot ask \"%1\" for its machines now: %2"_s.arg(m_name, answer.error));
        return;
    }
    if (answer.status == 401) {
        m_connection.lookNow();
        return;
    }
    const auto machines =
        answer.status == 200 && json ? SuccessorMachines::fromJson(*json) : std::nullopt;
    if (!machines) {
        note(u"\"%1\" did not give its machines: status %2"_s.arg(m_name).arg(answer.status));
    } else if (machines->primary.id != m_primary) {
        // Over the connection that is checked by that key, so it cannot be another's list.
        note(u"\"%1\" gave its machines under another key"_s.arg(m_name));
    } else {
        try {
            if (m_machines.keepPrimaryMachines(*machines)) {
                qInfo("keeps the %lld machines of the primary \"%s\"",
                      static_cast<long long>(machines->machines.size()), qPrintable(m_name));
            }
            note({});
        } catch (const StoreError &error) {
            note(u"cannot keep the machines of \"%1\": %2"_s.arg(m_name, error.message()));
        }
    }
    next(); // a "successors" that came meanwhile
}

void MachinesCopy::note(const QString &trouble)
{
    if (trouble == m_trouble)
        return;
    m_trouble = trouble;
    if (!trouble.isEmpty())
        qWarning("%s", qPrintable(trouble));
}

void MachinesCopy::drop()
{
    if (PinnedReply *reply = m_reply) {
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
    }
}

} // namespace highraven
