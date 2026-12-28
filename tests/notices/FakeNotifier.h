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

    // Those that nobody has taken away, by their titles.
    QStringList stillThere() const
    {
        const QMutexLocker lock(&mutex);
        QStringList titles;
        for (qsizetype i = 0; i < list.size(); ++i) {
            if (!withdrawn.contains(names[i]))
                titles << list[i].title;
        }
        return titles;
    }

    mutable QMutex mutex;
    QList<Notice> list;
    QStringList names;           // of those in `list`
    QList<NoticeAction> actions; // the same
    QStringList sounds;          // the same
    QStringList withdrawn;
    std::atomic<Notifier::Setting> setting = Notifier::Setting::On;
    std::atomic<bool> fails = false;
    std::function<void(const QString &)> click;
    std::function<void(const QString &session, const QString &link)> act;
    // The user closes the one with this title.
    void close(const QString &title) const
    {
        QString name;
        {
            const QMutexLocker lock(&mutex);
            for (qsizetype i = 0; i < list.size(); ++i) {
                if (list[i].title == title)
                    name = names[i];
            }
        }
        dismiss(name);
    }
    std::function<void(const QString &name)> dismiss;
};

// Takes the place of the system's notifications.
class FakeNotifier : public Notifier
{
public:
    explicit FakeNotifier(Shown &shown) : m_shown(shown)
    {
        shown.click = [this](const QString &session) { clicked(session); };
        shown.act = [this](const QString &session, const QString &link) { acted(session, link); };
        shown.dismiss = [this](const QString &name) { dismissed(name); };
    }
    ~FakeNotifier() override
    {
        m_shown.click = nullptr;
        m_shown.act = nullptr;
        m_shown.dismiss = nullptr;
    }

    bool show(const Notice &notice, const NoticeAction &action, const QString &name,
              const QString &sound, QString *error) override
    {
        if (m_shown.fails) {
            *error = QStringLiteral("the system said no");
            return false;
        }
        const QMutexLocker lock(&m_shown.mutex);
        m_shown.list << notice;
        m_shown.names << name;
        m_shown.actions << action;
        m_shown.sounds << sound;
        return true;
    }
    void withdraw(const QStringList &names) override
    {
        const QMutexLocker lock(&m_shown.mutex);
        m_shown.withdrawn << names;
    }
    Setting setting() override { return m_shown.setting; }

private:
    Shown &m_shown;
};

} // namespace highraven::testing
