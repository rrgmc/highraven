#pragma once

#include <QString>

namespace highraven
{

struct ToolCall;

// What an approval of `call` is about, in a few words that may leave the machine: "Run git push?",
// "Run git add, git commit?", "Edit main.cpp?", "Open github.com?", "Use WebSearch?". Of a command
// line only the names of its programs, and for some known ones what they are told to do, such as
// "push": never an option, a path, or anything in quotes. "…" stands for what is not named, so that
// a command is not taken for all that would run. Only a change of the folder goes unsaid. Empty for
// a call without a tool.
QString approvalText(const ToolCall &call);

} // namespace highraven
