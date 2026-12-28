#pragma once

#include "platform/notify/Notifier.h"

#include <QObject>
#include <QThread>

#include <atomic>
#include <memory>

namespace highraven
{

// Hands the notices to the system's Notifier in a thread of its own, one after the other, so that a
// slow system holds up nothing else. With too many waiting, the newest are dropped.
class NoticePresenter : public QObject
{
    Q_OBJECT

public:
    static constexpr int kMaxWaiting = 20;

    explicit NoticePresenter(std::unique_ptr<Notifier> notifier, QObject *parent = nullptr);
    // Waits for the one that it is showing.
    ~NoticePresenter() override;

    // `name` and `sound` as in Notifier::show().
    void show(const Notice &notice, const NoticeAction &action, const QString &name,
              const QString &sound);
    // After those that wait to be shown.
    void withdraw(const QStringList &names);
    // What the user told the system, as of the last look. look() asks again.
    Notifier::Setting setting() const { return m_setting; }
    void look();

signals:
    void shown(const highraven::Notice &notice);
    void failed(const QString &error);
    // A notification was clicked.
    void clicked(const QString &sessionId);
    // The action of one was chosen.
    void acted(const QString &sessionId, const QString &link);
    // The user closed one, by the name that show() gave it.
    void dismissed(const QString &name);

private:
    const std::unique_ptr<Notifier> m_notifier;
    std::atomic<Notifier::Setting> m_setting = Notifier::Setting::Unknown;
    std::atomic<int> m_waiting = 0;
    std::atomic<bool> m_ending = false;
    QThread m_thread;
    QObject m_worker; // lives in m_thread
};

} // namespace highraven
