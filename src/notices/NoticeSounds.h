#pragma once

#include "platform/notify/SystemSounds.h"

#include <QJsonObject>
#include <QString>

namespace highraven
{

// The sounds of this computer's notifications, by what they tell of. Each is a name of
// SystemSounds.h, and empty for none.
struct NoticeSounds {
    QString questions = kDefaultSound; // also what may be one
    QString failures = kDefaultSound;  // a failed turn, or a session that may be stuck
    QString others;

    // The one for a notice of this kind (Notice::kind).
    const QString &of(const QString &kind) const;

    QJsonObject toJson() const;
    static NoticeSounds fromJson(const QJsonObject &json); // what is missing is as at first
    bool operator==(const NoticeSounds &) const = default;
};

} // namespace highraven
