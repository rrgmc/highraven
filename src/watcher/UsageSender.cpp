#include "watcher/UsageSender.h"

#include "paired/CollectorWatch.h"
#include "protocol/Json.h"
#include "watcher/Log.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

UsageSender::UsageSender(const CollectorWatch &collectors, const Options &options, QObject *parent)
    : QObject(parent), m_collectors(collectors), m_options(options)
{
    connect(&collectors, &CollectorWatch::listChanged, this, &UsageSender::follow);
    follow();
}

UsageSender::~UsageSender()
{
    stop();
}

void UsageSender::send(const UsageReading &reading)
{
    const Account account{reading.agent, reading.accountId};
    m_readings.insert_or_assign(account, reading);
    for (const auto &target : m_targets) {
        target->waiting.insert(account);
        sendNext(*target);
    }
}

void UsageSender::stop()
{
    m_isStopped = true;
    for (const auto &target : m_targets) {
        target->retry.stop();
        if (target->reply) {
            target->reply->disconnect(this);
            target->reply->abort();
        }
    }
}

void UsageSender::follow()
{
    if (m_isStopped)
        return;
    std::vector<std::unique_ptr<Target>> before = std::exchange(m_targets, {});
    for (const auto &link : m_collectors.links()) {
        const auto known = std::ranges::find_if(before, [&link](const auto &target) {
            return target && target->link == link.get();
        });
        if (known != before.end()) {
            m_targets.push_back(std::move(*known));
            continue;
        }
        auto made = std::make_unique<Target>();
        Target *target = made.get();
        target->link = link.get();
        target->retry.setSingleShot(true);
        connect(&target->retry, &QTimer::timeout, this, [this, target] { sendNext(*target); });
        // The timer stands for the target, which goes with it.
        connect(link.get(), &CollectorLink::stateChanged, &target->retry,
                [this, target] { linkChanged(*target); });
        m_targets.push_back(std::move(made));
        linkChanged(*target);
    }
    for (const auto &gone : before) {
        if (gone && gone->reply) {
            gone->reply->disconnect(this);
            gone->reply->abort();
        }
    }
}

void UsageSender::linkChanged(Target &target)
{
    const bool isAnswering = target.link->isAnswering();
    if (isAnswering && !std::exchange(target.wasAnswering, isAnswering)) {
        // It may have been upgraded, or have lost what it had.
        target.isTooOld = false;
        for (const auto &[account, reading] : m_readings)
            target.waiting.insert(account);
        target.retry.stop();
        sendNext(target);
    }
    target.wasAnswering = isAnswering;
}

void UsageSender::sendNext(Target &target)
{
    if (m_isStopped || !target.link || !target.link->isAnswering() || target.isTooOld ||
        target.reply || target.retry.isActive() || target.waiting.isEmpty())
        return;
    QSet<Account> accounts;
    QJsonArray readings;
    for (const Account &account : std::as_const(target.waiting)) {
        if (readings.size() == UsageReading::kMostInRequest)
            break;
        accounts.insert(account);
        readings.append(m_readings.at(account).toJson());
    }
    target.waiting.subtract(accounts);
    target.reply = target.link->client().send("POST", "/usage", {{"readings"_L1, readings}},
                                              m_options.answerLimit, 64 * 1024);
    connect(target.reply, &PinnedReply::finished, this,
            [this, &target, accounts](const PinnedAnswer &answer) {
                target.reply = nullptr;
                sent(target, answer, accounts);
            });
}

void UsageSender::sent(Target &target, const PinnedAnswer &answer, const QSet<Account> &accounts)
{
    const bool isAnswered = answer.result == PinnedAnswer::Result::Answered;
    if (isAnswered && answer.status == 404) {
        target.isTooOld = true;
        qCInfo(watcherLog).noquote() << "collector" << target.link->name()
                                     << "is too old for how much of a plan is used";
        return;
    }
    if (isAnswered && answer.status == 400) {
        // Never to be taken as it is.
        qCWarning(watcherLog).noquote() << "collector" << target.link->name()
                                        << "refused how much of a plan is used";
    } else if (!isAnswered || answer.status != 204) {
        target.waiting.unite(accounts);
        target.retry.start(m_options.pause);
        if (!isAnswered || answer.status == 401 || answer.status == 403)
            target.link->lookNow();
        return;
    }
    sendNext(target);
}

} // namespace highraven
