#pragma once

#include "reporter/HandOver.h"

#include <QString>

// Invented hooks of Claude Code for Reporter's tests.
namespace highraven::testing
{

inline const QDateTime kMorning =
    QDateTime::fromString(QStringLiteral("2026-12-18T09:00:00.000Z"), Qt::ISODateWithMs);

// One hook's event, with an ID made from `number`.
inline HandOver hook(int number, const QString &name, QJsonObject input = {},
                     const QString &session = QStringLiteral("s1"), const QDateTime &at = kMorning)
{
    HandOver event;
    event.id = QStringLiteral("%1").arg(number, 32, 16, QChar(u'0'));
    event.at = at;
    event.arrived = at;
    event.agent = QStringLiteral("claude");
    event.account = QStringLiteral("work");
    event.input = std::move(input);
    event.input.insert(QStringLiteral("hook_event_name"), name);
    event.input.insert(QStringLiteral("session_id"), session);
    return event;
}

} // namespace highraven::testing
