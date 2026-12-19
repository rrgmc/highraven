#include "notify.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QHash>

// org.freedesktop.Notifications: the server names the notice that was clicked by the number it gave it.
class LinuxNotifier : public QObject, public Notifier {
    Q_OBJECT
    QDBusInterface bus_{"org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications"};
    QHash<uint, QString> shown_;

public:
    LinuxNotifier() {
        auto c = QDBusConnection::sessionBus();
        c.connect(bus_.service(), bus_.path(), bus_.interface(), "ActionInvoked", this, SLOT(invoked(uint, QString)));
        c.connect(bus_.service(), bus_.path(), bus_.interface(), "ActivationToken", this, SLOT(token(uint, QString)));
    }
    void show(const QString &session, const QString &title, const QString &body) override {
        const QDBusReply<uint> r = bus_.call("Notify", "High Raven M0", uint(0), "", title, body,
                                             QStringList{"default", "Open"}, QVariantMap{}, -1);
        if (r.isValid())
            shown_[r.value()] = session;
        else
            log("Notify failed: " + r.error().message());
    }
    QString status() override {
        const QDBusReply<QStringList> r = bus_.call("GetCapabilities");
        return r.isValid() ? "server with " + r.value().join(", ") : "no server: " + r.error().message();
    }
private slots:
    void invoked(uint id, const QString &) {
        if (shown_.contains(id))
            clicked(shown_[id]);
    }
    void token(uint, const QString &t) { // lets the window take the focus on Wayland
        qputenv("XDG_ACTIVATION_TOKEN", t.toUtf8());
        log("activation token received");
    }
};

std::unique_ptr<Notifier> makeNotifier() { return std::make_unique<LinuxNotifier>(); }
void allowForeground(qint64) {}
#include "notify_linux.moc"
