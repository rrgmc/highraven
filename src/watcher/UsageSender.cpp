#include "watcher/UsageSender.h"

namespace highraven
{

using namespace Qt::StringLiterals;

UsageSender::UsageSender(const CollectorWatch &collectors, const Options &options, QObject *parent)
    : QObject(parent),
      m_sender(collectors, {.path = "/usage",
                            .what = u"how much of a plan is used"_s,
                            .most = UsageReading::kMostInRequest,
                            .body =
                                [](const QJsonArray &readings) {
                                    return QJsonObject{{"readings"_L1, readings}};
                                },
                            .pause = options.pause})
{
}

void UsageSender::send(const UsageReading &reading)
{
    m_sender.send(reading.agent + u'\n' + reading.accountId, reading.toJson());
}

} // namespace highraven
