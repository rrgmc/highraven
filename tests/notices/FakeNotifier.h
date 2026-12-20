#pragma once

#include "platform/notify/Notifier.h"

#include <QMutex>
#include <QStringList>

#include <atomic>

namespace highraven::testing
{

// What a FakeNotifier was asked to show. It outlives the notifier, which the notices own.
struct Shown {
    // A list of its own: one that shares its data would be read here without the lock, while
    // show() changes that data in its own thread.
    QList<Notice> notices() const
    {
        const QMutexLocker lock(&mutex);
        return QList<Notice>(list.begin(), list.end());
    }
    QStringList titles() const
    {
        QStringList titles;
        const QList<Notice> all = notices();
        for (const Notice &notice : all)
            titles << notice.title;
        return titles;
    }

    mutable QMutex mutex;
    QList<Notice> list;
    std::atomic<Notifier::Setting> setting = Notifier::Setting::On;
    std::atomic<bool> fails = false;
    std::function<void(const QString &)> click;
};

// Takes the place of the system's notifications.
class FakeNotifier : public Notifier
{
public:
    explicit FakeNotifier(Shown &shown) : m_shown(shown)
    {
        shown.click = [this](const QString &session) { clicked(session); };
    }
    ~FakeNotifier() override { m_shown.click = nullptr; }

    bool show(const Notice &notice, QString *error) override
    {
        if (m_shown.fails) {
            *error = QStringLiteral("the system said no");
            return false;
        }
        const QMutexLocker lock(&m_shown.mutex);
        m_shown.list << notice;
        return true;
    }
    Setting setting() override { return m_shown.setting; }

private:
    Shown &m_shown;
};

} // namespace highraven::testing
