#include "forge/ForgeCalls.h"

#include <QDeadlineTimer>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;

namespace
{

constexpr auto kStop = 500ms;

} // namespace

// It only uses what it holds itself, so it can be left behind.
class ForgeCalls::Call : public QThread
{
public:
    Call(int key, const ForgeEntry &entry, const QList<ForgeItem> &items, bool isCheck,
         const ForgeLimits &limits)
        : key(key), m_entry(entry), m_items(items), m_isCheck(isCheck), m_limits(limits)
    {
        setObjectName("forge call");
    }

    const int key;
    bool hasBegun = false;
    ForgeAnswer answer; // once it has finished

protected:
    void run() override
    {
        ForgeHttp http(m_limits, m_entry.isByOther);
        if (m_isCheck) {
            answer = m_entry.kind == ForgeKind::GitHub ? checkGitHub(m_entry, http)
                                                       : checkGitLab(m_entry, http);
        } else {
            answer = m_entry.kind == ForgeKind::GitHub ? askGitHub(m_entry, m_items, http)
                                                       : askGitLab(m_entry, m_items, http);
        }
    }

private:
    const ForgeEntry m_entry;
    const QList<ForgeItem> m_items;
    const bool m_isCheck;
    const ForgeLimits m_limits;
};

ForgeCalls::ForgeCalls(const ForgeLimits &limits, QObject *parent)
    : QObject(parent), m_limits(limits)
{
}

ForgeCalls::~ForgeCalls()
{
    stop();
}

bool ForgeCalls::isAsking(int key) const
{
    return std::ranges::any_of(m_calls, [key](const auto &call) { return call->key == key; });
}

void ForgeCalls::ask(int key, const ForgeEntry &entry, const QList<ForgeItem> &items)
{
    begin(key, entry, items, false);
}

void ForgeCalls::check(int key, const ForgeEntry &entry)
{
    begin(key, entry, {}, true);
}

void ForgeCalls::begin(int key, const ForgeEntry &entry, const QList<ForgeItem> &items,
                       bool isCheck)
{
    if (m_stopped || isAsking(key))
        return;
    Call *call =
        m_calls.emplace_back(std::make_unique<Call>(key, entry, items, isCheck, m_limits)).get();
    connect(call, &QThread::finished, this, [this, call] { finish(call); });
    startNext();
}

void ForgeCalls::startNext()
{
    for (const auto &call : m_calls) {
        if (m_running >= m_limits.calls)
            return;
        if (std::exchange(call->hasBegun, true))
            continue;
        ++m_running;
        call->start();
    }
}

void ForgeCalls::finish(Call *call)
{
    const auto it =
        std::ranges::find_if(m_calls, [call](const auto &known) { return known.get() == call; });
    if (it == m_calls.end())
        return;
    const std::unique_ptr<Call> done = std::move(*it);
    m_calls.erase(it);
    done->wait(); // it is past run(), and only has to leave
    --m_running;
    startNext();
    emit answered(done->key, done->answer);
}

QList<QPointer<QThread>> ForgeCalls::stop()
{
    m_stopped = true;
    for (const auto &call : m_calls) {
        disconnect(call.get(), nullptr, this, nullptr);
        call->requestInterruption();
        call->quit(); // ends the event loop in which ForgeHttp waits, and any that it begins
    }
    QList<QPointer<QThread>> leftBehind;
    const QDeadlineTimer deadline(kStop);
    for (auto &call : m_calls) {
        if (call->wait(deadline))
            continue;
        // Such as in the system's search for a proxy. Deleting a running thread is not possible.
        QThread *left = call.release();
        connect(left, &QThread::finished, left, &QObject::deleteLater);
        if (left->isFinished())
            left->deleteLater();
        leftBehind.append(left);
    }
    m_calls.clear();
    return leftBehind;
}

} // namespace highraven
