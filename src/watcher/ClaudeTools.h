#pragma once

#include "watcher/ToolCall.h"

namespace highraven
{

// Claude Code's tools, its desktop app's among them, whose names begin with mcp__ccd_.

// A call with what its tool's name says of it.
ToolCall claudeCall(const QString &tool, const QJsonObject &input, const QJsonValue &response);

// The question that a call puts to the user, as one line without local paths, or empty: the first
// one of AskUserQuestion, or the "ask" of the desktop app's tool for the end of a turn.
QString askedQuestion(const ToolCall &call);

// The names of the answers to that question.
QStringList askedOptions(const ToolCall &call);
// How many questions the call puts at once.
int askedCount(const ToolCall &call);

// Whether the session goes on without the answer, as far as it can: the app's tool says when not.
bool questionCanWait(const ToolCall &call);
// Whether all that it asks is whether to archive the session, with the app's own button. False for
// anything that does not look just like that, which is then a question like any other.
bool offersArchive(const ToolCall &call);

} // namespace highraven
