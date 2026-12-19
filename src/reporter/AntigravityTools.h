#pragma once

#include "reporter/ToolCall.h"

#include <chrono>

namespace highraven
{

// The tools that ask me something, and that write files.
inline const QString kAntigravityAsks = QStringLiteral("ask_question");

// A tool's call, as the hooks have it in `toolCall` and, once it is over, `result`.
ToolCall antigravityCall(const QJsonObject &toolCall, const QJsonValue &result);

// The question of a call of kAntigravityAsks, on one line.
QString antigravityQuestion(const ToolCall &call);

// What a call that writes a plan asks me, which is to review it. Empty for any other call.
QString antigravityReview(const ToolCall &call);

// For how long silence after the call says nothing, or 0 when the agent does not say.
std::chrono::milliseconds antigravityPatience(const ToolCall &call);

} // namespace highraven
