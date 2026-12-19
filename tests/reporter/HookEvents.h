#pragma once

#include "reporter/HandOver.h"

#include <QString>

// Invented hooks of the agents for Reporter's tests.
namespace highraven::testing
{

inline const QDateTime kMorning =
    QDateTime::fromString(QStringLiteral("2026-12-18T09:00:00.000Z"), Qt::ISODateWithMs);

// One event of a hook of Claude Code, with an ID made from `number`.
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

// The same of a hook of Codex.
inline HandOver codexHook(int number, const QString &name, const QJsonObject &input = {},
                          const QString &session = QStringLiteral("s1"),
                          const QDateTime &at = kMorning)
{
    HandOver event = hook(number, name, input, session, at);
    event.agent = QStringLiteral("codex");
    return event;
}

// The same of a hook of Antigravity: of the session `session`, unless `input` names a conversation.
inline HandOver antigravityHook(int number, const QString &name, const QJsonObject &input = {},
                                const QString &session = QStringLiteral("s1"),
                                const QDateTime &at = kMorning)
{
    HandOver event;
    event.id = QStringLiteral("%1").arg(number, 32, 16, QChar(u'0'));
    event.at = at;
    event.arrived = at;
    event.agent = QStringLiteral("antigravity");
    event.account = QStringLiteral("work");
    event.input = {{QStringLiteral("hookEventName"), name},
                   {QStringLiteral("conversationId"), session},
                   {QStringLiteral("rootConversationId"), session}};
    for (auto it = input.begin(); it != input.end(); ++it)
        event.input.insert(it.key(), it.value());
    return event;
}

} // namespace highraven::testing
