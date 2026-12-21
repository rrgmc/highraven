#include "paired/PrimaryRequest.h"

#include "protocol/ProtocolVersion.h"

#include <QJsonObject>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

std::optional<StepDownAnswer> StepDownAnswer::fromJson(const QJsonObject &json)
{
    const QJsonValue state = json.value("state"_L1);
    StepDownAnswer answer;
    if (state == "asked"_L1)
        return answer;
    if (state == "refused"_L1) {
        answer.state = State::Refused;
        return answer;
    }
    if (state != "stepped_down"_L1)
        return std::nullopt;
    answer.state = State::SteppedDown;
    answer.primary = Successor::fromJson(json.value("primary"_L1));
    if (!answer.primary)
        return std::nullopt;
    answer.revision = std::max<qint64>(json.value("revision"_L1).toInteger(0), 0);
    return answer;
}

PrimaryRequest::PrimaryRequest(const KnownCollector &primary, const Fingerprint &own,
                               Options options, QObject *parent)
    : QObject(parent), m_primary(primary), m_own(own), m_options(options)
{
    m_next.setSingleShot(true);
    m_next.callOnTimeout(this, &PrimaryRequest::ask);
}

PrimaryRequest::~PrimaryRequest()
{
    if (m_client)
        m_client->stopTelling(this);
}

void PrimaryRequest::start()
{
    ask();
}

void PrimaryRequest::ask()
{
    if (m_client)
        m_client->stopTelling(this);
    m_client = std::make_unique<PinnedClient>(m_primary.id);
    std::optional<HostPort> place = m_primary.last;
    if (!place && !m_primary.byHand.isEmpty())
        place = m_primary.byHand.first();
    if (!place) {
        // Nowhere to ask: as one that does not answer.
        QTimer::singleShot(0, this, [this] {
            emit silent(m_hasAnswered);
            m_next.start(m_options.askEvery);
        });
        return;
    }
    m_client->setAddress(place->host, place->port);
    m_client->setToken(m_primary.collectorToken);
    m_client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    connect(m_client->send("POST", "/machines/this/primary",
                           QJsonObject{{"since"_L1, QJsonValue::Null}}, m_options.answerLimit),
            &PinnedReply::finished, this, &PrimaryRequest::take);
}

void PrimaryRequest::take(const PinnedAnswer &answer)
{
    if (answer.result != PinnedAnswer::Result::Answered) {
        emit silent(m_hasAnswered);
        m_next.start(m_options.askEvery);
        return;
    }
    m_hasAnswered = true;
    const QJsonObject json = answer.json().value_or(QJsonObject());
    const QString code = json.value("error"_L1).toString();
    const QString name = m_primary.name;
    if (answer.status == 401) {
        emit failed(code == "removed"_L1
                        ? tr("\"%1\" has removed this computer from its list, so it cannot be "
                             "asked.")
                              .arg(name)
                        : tr("\"%1\" does not take the token of this computer's collector any "
                             "more, so it cannot be asked.")
                              .arg(name));
        return;
    }
    if (answer.status == 404) {
        emit failed(tr("\"%1\" is too old to step down.").arg(name));
        return;
    }
    if ((answer.status == 409 && code == "read_only"_L1) ||
        (answer.status == 503 && code == "others_off"_L1)) {
        emit failed(tr("\"%1\" is a secondary itself now.").arg(name));
        return;
    }
    if (answer.status == 409) {
        // This collector names itself as its stream to the primary opens, which may not have
        // happened yet.
        again();
        return;
    }
    const auto state = answer.status == 200 ? StepDownAnswer::fromJson(json) : std::nullopt;
    if (!state) {
        const QString message = json.value("message"_L1).toString();
        emit failed(tr("\"%1\" refuses it: %2")
                        .arg(name, message.isEmpty() ? QString::number(answer.status) : message));
        return;
    }
    switch (state->state) {
    case StepDownAnswer::State::Asked:
        again();
        return;
    case StepDownAnswer::State::Refused:
        emit refused();
        return;
    case StepDownAnswer::State::SteppedDown:
        break;
    }
    if (state->primary->id == m_own)
        emit steppedDown(state->revision);
    else
        emit steppedDownForAnother(*state->primary);
}

void PrimaryRequest::again()
{
    emit waiting();
    m_next.start(m_options.askEvery);
}

} // namespace highraven
