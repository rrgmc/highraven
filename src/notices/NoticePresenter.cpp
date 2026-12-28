#include "notices/NoticePresenter.h"

namespace highraven
{

NoticePresenter::NoticePresenter(std::unique_ptr<Notifier> notifier, QObject *parent)
    : QObject(parent), m_notifier(std::move(notifier))
{
    m_notifier->setClicked([this](const QString &session) { emit clicked(session); });
    m_notifier->setActed(
        [this](const QString &session, const QString &link) { emit acted(session, link); });
    m_notifier->setDismissed([this](const QString &name) { emit dismissed(name); });
    m_worker.moveToThread(&m_thread);
    m_thread.start();
    look();
}

NoticePresenter::~NoticePresenter()
{
    m_ending = true;
    m_thread.quit();
    m_thread.wait();
}

void NoticePresenter::show(const Notice &notice, const NoticeAction &action, const QString &name,
                           const QString &sound)
{
    if (m_waiting >= kMaxWaiting) {
        emit failed(QStringLiteral("too many notices wait for the system"));
        return;
    }
    ++m_waiting;
    QMetaObject::invokeMethod(&m_worker, [this, notice, action, name, sound] {
        if (m_ending)
            return;
        QString error;
        const bool done = m_notifier->show(notice, action, name, sound, &error);
        m_setting = m_notifier->setting();
        --m_waiting;
        if (done)
            emit shown(notice);
        else
            emit failed(error);
    });
}

void NoticePresenter::withdraw(const QStringList &names)
{
    if (names.isEmpty())
        return;
    QMetaObject::invokeMethod(&m_worker, [this, names] {
        if (!m_ending)
            m_notifier->withdraw(names);
    });
}

void NoticePresenter::look()
{
    QMetaObject::invokeMethod(&m_worker, [this] {
        if (!m_ending)
            m_setting = m_notifier->setting();
    });
}

} // namespace highraven
