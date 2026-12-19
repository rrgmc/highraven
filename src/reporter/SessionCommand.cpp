#include "reporter/SessionCommand.h"

#include "reporter/Text.h"

#include <highraven/Version.h>

#include <QJsonArray>
#include <QRandomGenerator>

#include <array>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// As the hook makes them: 32 hexadecimal digits.
QString randomId()
{
    std::array<quint32, 4> parts{};
    QRandomGenerator::system()->fillRange(parts.data(), static_cast<qsizetype>(parts.size()));
    return QString::fromLatin1(
        QByteArray(reinterpret_cast<const char *>(parts.data()), sizeof parts).toHex());
}

} // namespace

HandOver SessionCommand::handOver() const
{
    HandOver made;
    made.id = randomId();
    made.at = QDateTime::currentDateTimeUtc();
    made.agent = kSessionCommandAgent;
    made.account = account;
    made.version = QLatin1StringView(kVersion);
    made.input = {{"agent"_L1, agent},
                  {"session_id"_L1, sessionId},
                  {"cwd"_L1, folder},
                  {"summary"_L1, summary},
                  {"pr_urls"_L1, QJsonArray::fromStringList(pullRequests)}};
    return made;
}

std::optional<AgentEvent> readSessionCommand(const HandOver &handOver)
{
    const QJsonObject &input = handOver.input;
    AgentEvent read;
    Event &event = read.event;
    event.id = eventId(handOver, "event");
    event.agent = input.value("agent"_L1).toString();
    event.sessionId = input.value("session_id"_L1).toString();
    event.account = handOver.account;
    event.time = Time(std::chrono::milliseconds(handOver.at.toMSecsSinceEpoch()));
    event.cwd = input.value("cwd"_L1).toString();
    if (event.agent.isEmpty() || event.sessionId.isEmpty())
        return std::nullopt;
    event.summary = cleanLine(withoutLocalPaths(input.value("summary"_L1).toString()));
    if (!event.summary.isEmpty()) {
        event.type = EventType::Summary;
        event.summarySource = SummarySource::Manual;
        return read;
    }
    event.type = EventType::PullRequestLink;
    const QJsonArray urls = input.value("pr_urls"_L1).toArray();
    for (const QJsonValue &url : urls)
        event.prUrls.append(url.toString());
    if (event.prUrls.isEmpty())
        return std::nullopt;
    return read;
}

} // namespace highraven
