#include "watcher/NewestSender.h"

#include "paired/CollectorWatch.h"
#include "secure/PinnedClient.h"
#include "watcher/Log.h"

#include <algorithm>
#include <utility>

namespace highraven
{

NewestSender::NewestSender(const CollectorWatch &collectors, Options options, QObject *parent)
    : QObject(parent), m_collectors(collectors), m_options(std::move(options))
{
    connect(&collectors, &CollectorWatch::listChanged, this, &NewestSender::follow);
    follow();
}

NewestSender::~NewestSender()
{
    stop();
}

void NewestSender::send(const QString &key, const QJsonObject &reading)
{
    m_readings.insert_or_assign(key, Reading{reading, WallClock::now()});
    for (const auto &target : m_targets) {
        target->waiting.insert(key);
        sendNext(*target);
    }
}

void NewestSender::forget()
{
    m_readings.clear();
    for (const auto &target : m_targets)
        target->waiting.clear();
}

void NewestSender::dropOld()
{
    if (!m_options.goodFor)
        return;
    const WallClock::time_point cut = WallClock::now() - *m_options.goodFor;
    std::erase_if(m_readings, [cut](const auto &entry) { return entry.second.at < cut; });
}

void NewestSender::stop()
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

bool NewestSender::isSending() const
{
    return std::ranges::any_of(m_targets, [](const auto &target) { return bool(target->reply); });
}

void NewestSender::follow()
{
    if (m_isStopped)
        return;
    std::vector<std::unique_ptr<Target>> before = std::exchange(m_targets, {});
    for (const auto &link : m_collectors.links()) {
        const auto known = std::ranges::find_if(
            before, [&link](const auto &target) { return target && target->link == link.get(); });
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

void NewestSender::linkChanged(Target &target)
{
    const bool isAnswering = target.link->isAnswering();
    if (isAnswering && !std::exchange(target.wasAnswering, isAnswering)) {
        // It may have lost what it had.
        for (const auto &[key, reading] : m_readings)
            target.waiting.insert(key);
        target.retry.stop();
        sendNext(target);
    }
    target.wasAnswering = isAnswering;
}

void NewestSender::sendNext(Target &target)
{
    if (m_isStopped || !target.link || !target.link->isAnswering() || target.reply ||
        target.retry.isActive() || target.waiting.isEmpty())
        return;
    dropOld();
    QSet<QString> keys;
    QJsonArray readings;
    for (const QString &key : QSet<QString>(target.waiting)) {
        if (readings.size() == m_options.most)
            break;
        target.waiting.remove(key);
        const auto newest = m_readings.find(key);
        if (newest == m_readings.end())
            continue; // it was dropped
        keys.insert(key);
        readings.append(newest->second.json);
    }
    if (keys.isEmpty())
        return;
    target.reply = target.link->client().send("POST", m_options.path, m_options.body(readings),
                                              m_options.answerLimit, 64 * 1024);
    connect(target.reply, &PinnedReply::finished, this,
            [this, &target, keys](const PinnedAnswer &answer) {
                target.reply = nullptr;
                sent(target, answer, keys);
            });
}

void NewestSender::sent(Target &target, const PinnedAnswer &answer, const QSet<QString> &keys)
{
    const bool isAnswered = answer.result == PinnedAnswer::Result::Answered;
    if (isAnswered && answer.status == 400) {
        // Never to be taken as it is.
        qCWarning(watcherLog).noquote()
            << "collector" << target.link->name() << "refused" << m_options.what;
    } else if (!isAnswered || answer.status != 204) {
        target.waiting.unite(keys);
        target.retry.start(m_options.pause);
        if (!isAnswered || answer.status == 401 || answer.status == 403)
            target.link->lookNow();
        return;
    }
    sendNext(target);
}

} // namespace highraven
