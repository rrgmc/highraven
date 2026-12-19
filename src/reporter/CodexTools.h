#pragma once

#include "reporter/ToolCall.h"

namespace highraven
{

// OpenAI Codex's tools, by the names that its hooks give them (docs/codex.md, "Tools").

// Asks me and goes on working: its end is no answer.
inline const QString kCodexAsks = QStringLiteral("request_user_input_async");
// Asks me and waits: its end is the answer.
inline const QString kCodexAsksAndWaits = QStringLiteral("request_user_input");

// A call with what its tool's name says of it.
ToolCall codexCall(const QString &tool, const QJsonObject &input, const QJsonValue &response);

// The first question that one of the two above puts to me, as one line without local paths, or
// empty.
QString codexQuestion(const ToolCall &call);

} // namespace highraven
