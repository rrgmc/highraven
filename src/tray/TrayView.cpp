#include "tray/TrayView.h"

#include <QCoreApplication>
#include <QJsonArray>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMaxToolTip = 127;

struct Tr {
    Q_DECLARE_TR_FUNCTIONS(highraven::TrayView)
};

void worsen(TrayView &view, TrayView::Health health)
{
    view.health = std::max(view.health, health);
}

void addCollector(TrayView &view, const QJsonObject &collector)
{
    using Health = TrayView::Health;
    const QString name = collector.value("name"_L1).toString();
    const qint64 queued = collector.value("queued"_L1).toInteger();
    if (collector.value("reached"_L1).toBool()) {
        view.lines << (queued > 0 ? Tr::tr("%1: connected, %2 events to send").arg(name).arg(queued)
                                  : Tr::tr("%1: connected").arg(name));
    } else if (collector.value("last_error"_L1).toString().isEmpty()) {
        view.lines << Tr::tr("%1: connecting...").arg(name);
        worsen(view, Health::Starting);
    } else {
        view.lines << (queued > 0 ? Tr::tr("%1: not reached, %2 events wait").arg(name).arg(queued)
                                  : Tr::tr("%1: not reached").arg(name));
        worsen(view, Health::Waiting);
    }
    if (const qint64 dropped = collector.value("dropped"_L1).toInteger(); dropped > 0) {
        view.lines << Tr::tr("%1: %2 events were too many, and are lost").arg(name).arg(dropped);
        worsen(view, Health::Trouble);
    }
}

} // namespace

TrayView reporterView(const QJsonObject &status)
{
    TrayView view{.health = TrayView::Health::Good, .lines = {}};
    const QJsonArray collectors = status.value("collectors"_L1).toArray();
    for (const QJsonValue &collector : collectors)
        addCollector(view, collector.toObject());
    if (status.value("paused"_L1).toBool()) {
        view.lines << Tr::tr("Tracking is paused");
        worsen(view, TrayView::Health::Waiting);
    }
    if (const QString offered = status.value("offered"_L1).toString(); !offered.isEmpty())
        view.lines << Tr::tr("%1 could be used meanwhile").arg(offered);
    if (collectors.isEmpty()) {
        view.lines << Tr::tr("No collector is paired");
        worsen(view, TrayView::Health::Waiting);
    }
    // What depends on it is left out, and all else goes on, so the icon stays as it is.
    const QJsonArray unreadable = status.value("unreadable"_L1).toArray();
    if (!unreadable.isEmpty()) {
        const QJsonValue first = unreadable.first();
        QString line = Tr::tr("Cannot read %1 of %2")
                           .arg(first["what"_L1].toString(), first["agent"_L1].toString());
        if (unreadable.size() > 1)
            line += Tr::tr(", and %1 more").arg(unreadable.size() - 1);
        view.lines << line;
    }
    const QJsonObject notices = status.value("notifications"_L1).toObject();
    if (notices.value("why_none"_L1).toString().isEmpty() && notices.value("on"_L1).toBool() &&
        notices.value("system"_L1) == "off"_L1)
        view.lines << Tr::tr("Notifications are off in the system's settings");
    return view;
}

TrayView collectorView(const QJsonObject &status)
{
    TrayView view{.health = TrayView::Health::Good, .lines = {}};
    view.lines << Tr::tr("Listening at %1").arg(status.value("place"_L1).toString());
    const qint64 sessions = status.value("sessions"_L1).toInteger();
    const qint64 waiting = status.value("waiting"_L1).toInteger();
    view.lines << (sessions == 1 ? Tr::tr("1 session") : Tr::tr("%1 sessions").arg(sessions)) +
                      (waiting > 0 ? Tr::tr(", %1 waiting for you").arg(waiting) : QString());
    const qint64 machines = status.value("machines"_L1).toInteger();
    view.lines << (machines == 0   ? Tr::tr("No machine is paired")
                   : machines == 1 ? Tr::tr("1 paired machine")
                                   : Tr::tr("%1 paired machines").arg(machines));
    if (status.value("pairing"_L1).toBool())
        view.lines << Tr::tr("Open for pairing");
    if (!status.value("ntfy_error"_L1).toString().isEmpty()) {
        view.lines << Tr::tr("The last notice did not reach ntfy");
        worsen(view, TrayView::Health::Waiting);
    }
    if (const QString error = status.value("last_error"_L1).toString(); !error.isEmpty()) {
        view.lines << error;
        worsen(view, TrayView::Health::Trouble);
    }
    return view;
}

QString trayToolTip(const QString &name, const TrayView &view)
{
    QString text = (QStringList(name) + view.lines).join(u'\n');
    if (text.size() > kMaxToolTip) {
        text.truncate(kMaxToolTip - 3);
        if (text.back().isHighSurrogate())
            text.chop(1);
        text += "..."_L1;
    }
    return text;
}

} // namespace highraven
