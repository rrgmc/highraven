#include "secure/MachinePairer.h"

#include "secure/Hex.h"
#include "secure/LocalPairing.h"
#include "secure/ShownName.h"

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

// Every message of pairing is far smaller.
constexpr qint64 kLargestAnswer = 16 * 1024;
// Questions in a row without an answer before it is given up. The collector forgets a machine after
// 20 s.
constexpr int kSilences = 4;

} // namespace

MachinePairer::MachinePairer(const QString &machineName, QObject *parent)
    : QObject(parent), m_machineName(toShownName(machineName)), m_pairing(m_machineName)
{
    m_poll.setSingleShot(true);
    m_poll.setInterval(1s);
    connect(&m_poll, &QTimer::timeout, this, &MachinePairer::poll);
}

MachinePairer::~MachinePairer()
{
    m_state = State::Over; // the client's last signals mean nothing any more
}

void MachinePairer::start(const QString &host, quint16 port,
                          const std::optional<Fingerprint> &claimed)
{
    Q_ASSERT(m_state == State::New);
    connectTo(host, port,
              claimed ? std::make_unique<PinnedClient>(*claimed)
                      : std::make_unique<PinnedClient>(PinnedClient::TrustFirst()));
    post(m_pairing.start(), [this](const PinnedAnswer &answer) {
        if (answer.result == PinnedAnswer::Result::Answered && answer.status == 200)
            takeStart(answer.json().value_or(QJsonObject()));
        else
            failWith(answer);
    });
}

void MachinePairer::startLocally(const QString &collectorFolder, const QByteArray &replacedToken)
{
    Q_ASSERT(m_state == State::New);
    QString error;
    const std::optional<LocalPairing> file = LocalPairing::read(collectorFolder, &error);
    if (!file) {
        m_state = State::Starting;
        // Never from inside this call, like every other end.
        QMetaObject::invokeMethod(
            this, [this, error] { fail(Failure::Unreachable, error); }, Qt::QueuedConnection);
        return;
    }
    connectTo(u"127.0.0.1"_s, file->port, std::make_unique<PinnedClient>(file->fingerprint));
    QJsonObject message{{"step"_L1, "local"_L1},
                        {"version"_L1, kPairingVersion},
                        {"name"_L1, m_machineName},
                        {"secret"_L1, toHex(file->secret)}};
    if (!replacedToken.isEmpty())
        message.insert("replaces"_L1, QString::fromLatin1(replacedToken));
    post(message, [this](const PinnedAnswer &answer) {
        if (answer.result != PinnedAnswer::Result::Answered || answer.status != 200) {
            failWith(answer);
            return;
        }
        const QJsonObject body = answer.json().value_or(QJsonObject());
        finishWith(body, toShownName(body.value("name"_L1).toString()));
    });
}

void MachinePairer::confirm()
{
    m_isConfirmed = true;
    collectWhenAgreed();
}

void MachinePairer::cancel()
{
    if (m_state == State::Over)
        return;
    if (m_state == State::Comparing || m_state == State::Allowed)
        post(m_pairing.cancel(), [](const PinnedAnswer &) {});
    fail(Failure::Cancelled, u"cancelled"_s);
}

void MachinePairer::connectTo(const QString &host, quint16 port,
                              std::unique_ptr<PinnedClient> client)
{
    m_state = State::Starting;
    m_client = std::move(client);
    m_client->setAddress(host, port);
}

template <typename Handler>
void MachinePairer::post(const QJsonObject &message, Handler handler)
{
    connect(m_client->send("POST", "/pair", message, m_answerLimit, kLargestAnswer),
            &PinnedReply::finished, this, [this, handler](const PinnedAnswer &answer) {
                if (m_state != State::Over)
                    handler(answer);
            });
}

void MachinePairer::takeStart(const QJsonObject &answer)
{
    const std::optional<QJsonObject> reveal = m_pairing.reveal(answer, m_client->server());
    if (!reveal) {
        fail(Failure::Failed, u"the collector's answer is malformed"_s);
        return;
    }
    post(*reveal, [this](const PinnedAnswer &revealed) {
        if (revealed.result != PinnedAnswer::Result::Answered || revealed.status != 200) {
            failWith(revealed);
            return;
        }
        m_state = State::Comparing;
        m_poll.start();
        emit numberReady(m_pairing.number(), m_pairing.collectorName());
    });
}

void MachinePairer::poll()
{
    if (m_state != State::Comparing && m_state != State::Allowed)
        return;
    post(m_pairing.status(), [this](const PinnedAnswer &answer) {
        if (m_state != State::Comparing && m_state != State::Allowed)
            return;
        if (answer.result == PinnedAnswer::Result::Answered && answer.status == 200) {
            m_silences = 0;
            const bool isAllowed =
                answer.json().value_or(QJsonObject()).value("state"_L1) == "allowed"_L1;
            m_poll.start();
            if (isAllowed && m_state == State::Comparing) {
                m_state = State::Allowed;
                emit allowed();
                collectWhenAgreed();
            }
        } else if (mayAskAgain(answer)) {
            m_poll.start();
        } else {
            failWith(answer);
        }
    });
}

void MachinePairer::collectWhenAgreed()
{
    if (m_state != State::Allowed || !m_isConfirmed)
        return;
    m_state = State::Collecting;
    m_poll.stop();
    post(m_pairing.collect(), [this](const PinnedAnswer &answer) {
        if (answer.result == PinnedAnswer::Result::Answered && answer.status == 200) {
            finishWith(answer.json().value_or(QJsonObject()), m_pairing.collectorName());
        } else if (mayAskAgain(answer)) {
            m_state = State::Allowed; // the collector gives the same tokens again
            QTimer::singleShot(m_poll.intervalAsDuration(), this,
                               &MachinePairer::collectWhenAgreed);
        } else {
            failWith(answer);
        }
    });
}

void MachinePairer::finishWith(const QJsonObject &answer, const QString &collectorName)
{
    const std::optional<MachineTokens> tokens = MachinePairing::tokensIn(answer);
    if (!tokens) {
        fail(Failure::Failed, u"the collector's answer holds no tokens"_s);
        return;
    }
    m_state = State::Over;
    emit paired({m_client->server(), collectorName, m_client->host(), m_client->port(), *tokens});
}

void MachinePairer::fail(Failure why, const QString &error)
{
    if (m_state == State::Over)
        return;
    m_state = State::Over;
    m_poll.stop();
    emit failed(why, error);
}

bool MachinePairer::mayAskAgain(const PinnedAnswer &answer)
{
    return (answer.result == PinnedAnswer::Result::Unreachable ||
            answer.result == PinnedAnswer::Result::TimedOut) &&
           ++m_silences < kSilences;
}

void MachinePairer::failWith(const PinnedAnswer &answer)
{
    switch (answer.result) {
    case PinnedAnswer::Result::Answered:
        break;
    case PinnedAnswer::Result::WrongServer:
        fail(Failure::WrongServer, answer.error);
        return;
    case PinnedAnswer::Result::Unreachable:
    case PinnedAnswer::Result::TimedOut:
        fail(Failure::Unreachable, answer.error);
        return;
    case PinnedAnswer::Result::TooLarge:
    case PinnedAnswer::Result::Aborted:
        fail(Failure::Failed, answer.error);
        return;
    }
    const QJsonObject body = answer.json().value_or(QJsonObject());
    const QString code = body.value("error"_L1).toString();
    const QString reason = body.value("reason"_L1).toString();
    QString text = body.value("message"_L1).toString();
    text = text.isEmpty() ? u"the collector answered with HTTP status %1"_s.arg(answer.status)
                          : toShownName(text);
    if (code == "pairing_closed"_L1)
        fail(Failure::NotOpen, text);
    else if (code == "pairing_busy"_L1)
        fail(Failure::Busy, text);
    else if (code == "protocol_version"_L1)
        fail(Failure::OtherVersion, text);
    else if (code == "pairing_over"_L1 && reason == "refused"_L1)
        fail(Failure::Refused, text);
    else if (code == "pairing_over"_L1 && reason == "expired"_L1)
        fail(Failure::Expired, text);
    else
        fail(Failure::Failed, text);
}

} // namespace highraven
