#include "collector/PrimaryCopy.h"

#include "collector/PrimaryConnection.h"
#include "collector/SettingsCopy.h"
#include "collector/SettingsDesk.h"
#include "secure/PinnedClient.h"

#include <QLoggingCategory>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

const QString kWaiting = u"waiting"_s;
const QString kCopied = u"copied"_s;
const QString kFailed = u"failed"_s;
const QString kUpgrade = u"upgrade"_s;
const QString kNoToken = u"no_token"_s;
const QString kRevoked = u"revoked"_s;

QString nameOf(PrimaryConnection::State state)
{
    switch (state) {
    case PrimaryConnection::State::NoToken:
        return u"no_token"_s;
    case PrimaryConnection::State::Away:
        break;
    case PrimaryConnection::State::Open:
        return u"open"_s;
    case PrimaryConnection::State::Refused:
        return u"refused"_s;
    case PrimaryConnection::State::TakenBack:
        return u"taken_back"_s;
    }
    return u"away"_s;
}

} // namespace

PrimaryCopy::PrimaryCopy(PrimaryConnection &connection, SettingsCopy &copy, SettingsDesk &settings,
                         const QString &name, std::function<Time()> clock, QObject *parent)
    : QObject(parent),
      m_connection(connection),
      m_copy(copy),
      m_settings(settings),
      m_name(name),
      m_clock(std::move(clock))
{
    connect(&connection, &PrimaryConnection::stateChanged, this, &PrimaryCopy::connectionChanged);
    connect(&connection, &PrimaryConnection::opened, this, &PrimaryCopy::ask);
    connect(&connection, &PrimaryConnection::received, this, [this](const QByteArray &event) {
        if (event == "settings")
            ask();
    });
    m_settings.setCopy(m_state);
    connectionChanged();
}

PrimaryCopy::~PrimaryCopy()
{
    if (PinnedReply *reply = m_reply) {
        reply->disconnect(this);
        reply->abort();
    }
}

QJsonObject PrimaryCopy::status() const
{
    const auto &primary = m_settings.running().primary;
    QJsonObject status{{"state"_L1, m_state.state},
                       {"error"_L1, m_state.error},
                       {"primary"_L1, m_name},
                       {"connection"_L1, nameOf(m_connection.state())},
                       {"connection_error"_L1, m_connection.error()}};
    status.insert("copied_at"_L1, primary && isSet(primary->copiedAt)
                                      ? QJsonValue(timeToText(primary->copiedAt))
                                      : QJsonValue::Null);
    if (const auto place = m_connection.place())
        status.insert("address"_L1, place->toString());
    return status;
}

void PrimaryCopy::connectionChanged()
{
    switch (m_connection.state()) {
    case PrimaryConnection::State::Open:
        return; // opened() asks
    case PrimaryConnection::State::Away:
        m_droppedForges = false;
        if (m_connection.isAtASecondary()) {
            setState(kFailed, isASecondary());
            return;
        }
        // A set with a mistake, or a primary to upgrade, is still the last word of it.
        if (m_state.state != kFailed && m_state.state != kUpgrade)
            setState(kWaiting);
        return;
    case PrimaryConnection::State::NoToken:
        setState(kNoToken, m_connection.error());
        return;
    case PrimaryConnection::State::Refused:
        setState(kFailed, m_connection.error());
        return;
    case PrimaryConnection::State::TakenBack:
        break;
    }
    if (PinnedReply *reply = m_reply) {
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
    }
    m_askAgain = false;
    QString error = m_connection.error();
    if (!m_droppedForges) {
        QString why;
        m_droppedForges = m_copy.dropForges(why);
        if (!m_droppedForges) {
            // The message can hold paths of this machine.
            qWarning("cannot delete the copied tokens for GitHub and GitLab: %s", qPrintable(why));
            error = u"\"%1\" took this collector's token back, and the copied tokens for GitHub "
                    "and GitLab cannot be deleted: the collector's log says why"_s.arg(m_name);
        }
    }
    setState(kRevoked, error);
}

void PrimaryCopy::ask()
{
    if (m_reply) {
        m_askAgain = true;
        return;
    }
    PinnedClient *client = m_connection.client();
    if (!client)
        return;
    m_askAgain = false;
    m_reply = client->send("GET", "/settings", {}, 30s);
    connect(m_reply, &PinnedReply::finished, this, &PrimaryCopy::heard);
}

void PrimaryCopy::heard(const PinnedAnswer &answer)
{
    m_reply = nullptr;
    const auto json = answer.json();
    if (answer.result != PinnedAnswer::Result::Answered) {
        // The stream breaks too, and the next one asks again.
        qInfo("cannot ask \"%s\" for its settings now: %s", qPrintable(m_name),
              qPrintable(answer.error));
    } else if (answer.status == 200 && json) {
        QString error;
        if (m_copy.take(*json, m_clock(), error)) {
            qInfo("copied the settings of the primary \"%s\"", qPrintable(m_name));
            setState(kCopied);
        } else {
            setState(kFailed, u"the settings of \"%1\" were not copied: %2"_s.arg(m_name, error));
        }
    } else if (answer.status == 404) {
        setState(kUpgrade,
                 u"\"%1\" is too old to be copied from: it needs an upgrade"_s.arg(m_name));
    } else if (answer.status == 401) {
        m_connection.lookNow(); // it learns whether it was taken back
    } else if ((answer.status == 409 && json && json->value("error"_L1) == "read_only"_L1) ||
               (answer.status == 503 && json && json->value("error"_L1) == "others_off"_L1)) {
        setState(kFailed, isASecondary());
    } else {
        const QString message = json ? json->value("message"_L1).toString() : QString();
        setState(kFailed,
                 u"\"%1\" did not give its settings: %2"_s.arg(
                     m_name, message.isEmpty() ? u"status %1"_s.arg(answer.status) : message));
    }
    if (answer.result == PinnedAnswer::Result::Answered && answer.status != 401)
        emit answered();
    if (m_askAgain)
        ask();
}

QString PrimaryCopy::isASecondary() const
{
    return u"\"%1\" is a secondary itself, and is not copied from"_s.arg(m_name);
}

void PrimaryCopy::setState(const QString &state, const QString &error)
{
    const SharedSettings::Copy next{state, error};
    if (next == m_state)
        return;
    m_state = next;
    if (!error.isEmpty())
        qWarning("%s", qPrintable(error));
    else if (state == kWaiting)
        qInfo("goes on with the last copy of the settings of \"%s\" until it is back: %s",
              qPrintable(m_name), qPrintable(m_connection.error()));
    m_settings.setCopy(m_state);
}

} // namespace highraven
