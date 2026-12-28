#include "platform/notify/Notifier.h"
#include "platform/notify/SystemSounds.h"

#include "protocol/NoticeText.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <QUrl>

#include <optional>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

const QString kService = u"org.freedesktop.Notifications"_s;
const QString kPath = u"/org/freedesktop/Notifications"_s;
// Of what the notification can do: its click, which has this name in the specification, and ours.
const QString kDefault = u"default"_s;
const QString kOpen = u"open"_s;
const QString kPicture = u"image-path"_s;     // a hint: the picture beside the text
const QString kSound = u"sound-name"_s;       // a hint: one of the desktop's own sounds
const QString kNoSound = u"suppress-sound"_s; // a hint, for a desktop that would make one by itself
constexpr int kAnswerMs = 5000;
// Why NotificationClosed came: the user did it. 1 is that its time was over, and 3 our own call.
constexpr uint kDismissed = 2;

// freedesktop.org's Desktop Notifications. The server gives each notice a number, and names the one
// that was clicked by it.
class DesktopNotifications : public QObject, public Notifier
{
    Q_OBJECT

public:
    DesktopNotifications()
    {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.connect(kService, kPath, kService, u"ActionInvoked"_s, this,
                    SLOT(invoked(uint, QString)));
        bus.connect(kService, kPath, kService, u"NotificationClosed"_s, this,
                    SLOT(closed(uint, uint)));
    }

    bool show(const Notice &notice, const NoticeAction &action, const QString &name,
              const QString &sound, QString *error) override
    {
        QStringList actions{kDefault, u"Open"_s};
        if (!action.isEmpty())
            actions << kOpen << action.text;
        const QString file = picture(notice);
        const NoticeLines lines = noticeLines(notice, !file.isEmpty());
        QStringList body{lines.subtitle, lines.text};
        body.removeAll(QString());
        QVariantMap hints;
        if (!file.isEmpty())
            hints.insert(kPicture, QUrl::fromLocalFile(file).toString(QUrl::FullyEncoded));
        const QString known = knownSound(sound);
        if (known.isEmpty())
            hints.insert(kNoSound, true);
        else
            hints.insert(kSound, known == kDefaultSound ? u"message-new-instant"_s : known);
        QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kService, u"Notify"_s);
        // The body may hold markup, so what looks like it is escaped.
        call << u"High Raven"_s << 0U << u""_s << lines.title << body.join(u'\n').toHtmlEscaped()
             << actions << hints << -1;
        const QDBusMessage answer =
            QDBusConnection::sessionBus().call(call, QDBus::Block, kAnswerMs);
        const bool shown =
            answer.type() == QDBusMessage::ReplyMessage && !answer.arguments().isEmpty();
        m_reached = shown;
        if (!shown) {
            if (error)
                *error = answer.errorMessage();
            return false;
        }
        const QMutexLocker lock(&m_mutex);
        m_showing.insert(answer.arguments().constFirst().toUInt(),
                         {name, notice.sessionId, action.link});
        return true;
    }

    // The server's numbers are not kept, so not those of an earlier run. It answers with
    // NotificationClosed.
    void withdraw(const QStringList &names) override
    {
        QList<uint> numbers;
        {
            const QMutexLocker lock(&m_mutex);
            for (auto it = m_showing.cbegin(); it != m_showing.cend(); ++it) {
                if (names.contains(it->name))
                    numbers.append(it.key());
            }
        }
        for (const uint number : std::as_const(numbers)) {
            QDBusMessage call =
                QDBusMessage::createMethodCall(kService, kPath, kService, u"CloseNotification"_s);
            call << number;
            QDBusConnection::sessionBus().call(call, QDBus::NoBlock);
        }
    }

    // It has no such setting to ask for.
    Setting setting() override { return m_reached ? Setting::On : Setting::Unknown; }

private slots:
    void invoked(uint number, const QString &action)
    {
        std::optional<Showing> chosen; // whose session is empty for a notice without one
        {
            const QMutexLocker lock(&m_mutex);
            if (const auto it = m_showing.constFind(number); it != m_showing.constEnd())
                chosen = *it;
        }
        if (!chosen)
            return;
        if (action == kOpen)
            acted(chosen->session, chosen->link);
        else
            clicked(chosen->session);
    }
    void closed(uint number, uint reason)
    {
        QString name;
        {
            const QMutexLocker lock(&m_mutex);
            name = m_showing.take(number).name;
        }
        if (reason == kDismissed && !name.isEmpty())
            dismissed(name);
    }

private:
    struct Showing {
        QString name;
        QString session;
        QString link; // of its action
    };

    QMutex m_mutex;
    QHash<uint, Showing> m_showing; // the notices that still show
    bool m_reached = false;         // only used in the thread that shows
};

} // namespace

std::unique_ptr<Notifier> makeNotifier()
{
    return std::make_unique<DesktopNotifications>();
}

} // namespace highraven

#include "Notifier_linux.moc"
