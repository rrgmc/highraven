#pragma once

#include <QString>

namespace highraven
{

struct ToolCall;

// The question that a call puts to the user, as one line without local paths, or empty: the first
// one of AskUserQuestion, or the "ask" of the desktop app's tool for the end of a turn.
QString askedQuestion(const ToolCall &call);

// The question that a reply ends with, the same way, or empty: the last sentence of its last line,
// when that ends in "?". A reply that ends with code asks nothing.
QString replyQuestion(const QString &reply);

} // namespace highraven
