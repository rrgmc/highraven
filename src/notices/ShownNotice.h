#pragma once

#include <QJsonObject>
#include <QString>

namespace highraven
{

struct Notice;
struct Session;

// A notification that this computer shows, as far as it has to be known again to take it away.
struct ShownNotice {
    QString name;      // for the system: Notifier::show()
    qint64 id = 0;     // the collector's; 0 for one of before 1.5, which did not keep it
    QString collector; // the fingerprint of the one that told of it
    QString sessionId;
    QString kind;
    // The collector has said of the session what the notice says. Only looked at for failed checks.
    bool wasTrue = false;

    static ShownNotice of(const Notice &notice, const QString &collector, const QString &name);

    // Whether it is about the same matter, so that a newer one makes it old.
    bool isAboutSameAs(const ShownNotice &other) const;
    // Whether its matter is over, by what the collector says of its session now: null for one that
    // is archived or gone. What only tells of something that happened is never over by itself.
    bool isSettled(const Session *session) const;

    QJsonObject toJson() const;
    static ShownNotice fromJson(const QJsonObject &json);
    bool operator==(const ShownNotice &) const = default;
};

} // namespace highraven
