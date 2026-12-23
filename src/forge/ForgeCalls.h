#pragma once

#include "forge/ForgeClient.h"

#include <QObject>
#include <QPointer>
#include <QThread>

#include <memory>
#include <vector>

namespace highraven
{

// Asks the forges without ever making the caller's thread wait: each call has a thread of its own,
// where the proxy is looked up, the connection made and the answer read. At most one call for an
// entry goes on at a time, and only so many of all.
class ForgeCalls : public QObject
{
    Q_OBJECT

public:
    explicit ForgeCalls(const ForgeLimits &limits = {}, QObject *parent = nullptr);
    // Stops.
    ~ForgeCalls() override;

    // `key` names the entry. Does nothing when a call for it goes on, or after stop().
    void ask(int key, const ForgeEntry &entry, const QList<ForgeItem> &items);
    // Checks whether the forge accepts the token, without asking about any repository.
    void check(int key, const ForgeEntry &entry);
    bool isAsking(int key) const;

    // Drops every call, with no more answered(). Waits for their threads, which end at once, but
    // never longer than half a second: one that hangs in the system is left behind. Gives those,
    // which delete themselves when they end.
    QList<QPointer<QThread>> stop();

signals:
    void answered(int key, const highraven::ForgeAnswer &answer);

private:
    class Call;

    void begin(int key, const ForgeEntry &entry, const QList<ForgeItem> &items, bool isCheck);
    void startNext();
    void finish(Call *call);

    const ForgeLimits m_limits;
    std::vector<std::unique_ptr<Call>> m_calls; // the oldest first
    int m_running = 0;
    bool m_stopped = false;
};

} // namespace highraven
