#include "paired/SecondaryRequest.h"

#include "protocol/ProtocolVersion.h"
#include "secure/Tokens.h"

#include <QJsonObject>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Where it answered last, or else where the user said it is. Whoever answers there must have its
// key.
void aim(PinnedClient &client, const KnownCollector &collector)
{
    std::optional<HostPort> place = collector.last;
    if (!place && !collector.byHand.isEmpty())
        place = collector.byHand.first();
    if (place)
        client.setAddress(place->host, place->port);
    client.setToken(collector.uiToken);
    client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
}

QString errorCodeOf(const PinnedAnswer &answer)
{
    return answer.json().value_or(QJsonObject()).value("error"_L1).toString();
}

// A secondary says so whatever is asked, with its switch for other computers off too
// (docs/protocol.md, "Errors").
bool isOfASecondary(const PinnedAnswer &answer)
{
    const QString code = errorCodeOf(answer);
    return (answer.status == 409 && code == "read_only"_L1) ||
           (answer.status == 503 && code == "others_off"_L1) ||
           (answer.status < 300 &&
            answer.json().value_or(QJsonObject()).value("role"_L1) == "secondary"_L1);
}

QString secondaryWords(const KnownCollector &collector)
{
    return CopiedFromAsk::tr("\"%1\" is a secondary itself, which is never copied from.")
        .arg(collector.name);
}

QString messageOf(const PinnedAnswer &answer)
{
    return answer.json().value_or(QJsonObject()).value("message"_L1).toString();
}

// Why it says no, when it has answered with no.
QString refusalOf(const KnownCollector &collector, const PinnedAnswer &answer)
{
    const QString code = errorCodeOf(answer);
    if (answer.status == 401 && code == "removed"_L1)
        return CopiedFromAsk::tr("\"%1\" has removed this computer from its list. Connect to it "
                                 "again first.")
            .arg(collector.name);
    if (answer.status == 401)
        return CopiedFromAsk::tr("\"%1\" does not know this computer any more. Connect to it "
                                 "again first.")
            .arg(collector.name);
    const QString message = messageOf(answer);
    return CopiedFromAsk::tr("\"%1\" refuses it: %2")
        .arg(collector.name, message.isEmpty() ? QString::number(answer.status) : message);
}

} // namespace

CopiedFromAsk::CopiedFromAsk(const KnownCollector &collector, std::chrono::milliseconds limit,
                             QObject *parent)
    : QObject(parent), m_client(collector.id)
{
    if (!collector.last && collector.byHand.isEmpty()) {
        QTimer::singleShot(0, this, [this, name = collector.name] {
            emit answered(CopiedFrom::Silent, tr("Where \"%1\" is, is not known yet.").arg(name));
        });
        return;
    }
    aim(m_client, collector);
    connect(m_client.send("GET", "/settings", {}, limit), &PinnedReply::finished, this,
            [this, collector](const PinnedAnswer &answer) {
                if (answer.result != PinnedAnswer::Result::Answered) {
                    emit answered(CopiedFrom::Silent,
                                  tr("\"%1\" does not answer now.").arg(collector.name));
                } else if (isOfASecondary(answer)) {
                    emit answered(CopiedFrom::Secondary, secondaryWords(collector));
                } else if (answer.status == 404) {
                    emit answered(CopiedFrom::TooOld,
                                  tr("\"%1\" is too old to be copied from. Update it first.")
                                      .arg(collector.name));
                } else if (answer.status >= 300) {
                    emit answered(CopiedFrom::Refused, refusalOf(collector, answer));
                } else {
                    emit answered(CopiedFrom::Primary, {});
                }
            });
}

CopiedFromAsk::~CopiedFromAsk()
{
    m_client.stopTelling(this);
}

SecondaryRequest::SecondaryRequest(const AppPaths &paths, const KnownCollector &primary,
                                   Options options, QObject *parent)
    : QObject(parent), m_paths(paths), m_primary(primary), m_options(options)
{
    m_next.setSingleShot(true);
    m_next.callOnTimeout(this, [this] { m_isPrimary ? ask() : check(); });
}

SecondaryRequest::~SecondaryRequest()
{
    if (m_client)
        m_client->stopTelling(this);
}

void SecondaryRequest::start()
{
    check();
}

// A secondary would give a token all the same, and be copied from by nobody.
void SecondaryRequest::check()
{
    m_check = std::make_unique<CopiedFromAsk>(m_primary, m_options.answerLimit);
    connect(m_check.get(), &CopiedFromAsk::answered, this,
            [this](CopiedFrom what, const QString &why) {
                m_check.release()->deleteLater(); // it is the one that speaks
                switch (what) {
                case CopiedFrom::Primary:
                    m_isPrimary = true;
                    ask();
                    return;
                case CopiedFrom::Silent:
                    again(why);
                    return;
                case CopiedFrom::Secondary:
                case CopiedFrom::TooOld:
                case CopiedFrom::Refused:
                    break;
                }
                emit failed(why);
            });
}

void SecondaryRequest::ask()
{
    if (m_client)
        m_client->stopTelling(this);
    m_client = std::make_unique<PinnedClient>(m_primary.id);
    aim(*m_client, m_primary);
    connect(m_client->send("POST", "/machines/this/secondary", {}, m_options.answerLimit),
            &PinnedReply::finished, this, [this](const PinnedAnswer &answer) {
                if (answer.result != PinnedAnswer::Result::Answered) {
                    again(tr("\"%1\" does not answer now.").arg(m_primary.name));
                    return;
                }
                if (isOfASecondary(answer)) {
                    emit failed(secondaryWords(m_primary));
                    return;
                }
                if (answer.status >= 300) {
                    emit failed(answer.status == 404 ? tr("\"%1\" is too old for a secondary. "
                                                          "Update it first.")
                                                           .arg(m_primary.name)
                                                     : refusalOf(m_primary, answer));
                    return;
                }
                const QJsonObject json = answer.json().value_or(QJsonObject());
                if (json.value("state"_L1) != "allowed"_L1) {
                    again({});
                    return;
                }
                const QByteArray token = json.value("collector_token"_L1).toString().toLatin1();
                if (kindOfToken(token) != TokenKind::Collector) {
                    emit failed(tr("\"%1\" gave no token that works.").arg(m_primary.name));
                    return;
                }
                take(token);
            });
}

void SecondaryRequest::again(const QString &why)
{
    emit waiting(why);
    m_next.start(m_options.askEvery);
}

void SecondaryRequest::take(const QByteArray &token)
{
    bool isThere = false;
    QString error;
    const bool done = PairedList(m_paths).change(
        [this, &token, &isThere](PairedList::Content &content) {
            if (KnownCollector *known = content.find(m_primary.id)) {
                known->collectorToken = token;
                m_primary = *known;
                isThere = true;
            }
        },
        &error);
    if (!done)
        emit failed(tr("It was allowed, but that could not be stored: %1").arg(error));
    else if (!isThere)
        emit failed(tr("\"%1\" is not paired with this computer any more.").arg(m_primary.name));
    else
        emit allowed(m_primary);
}

} // namespace highraven
