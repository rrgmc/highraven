#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace highraven
{

// The little JSON that the hook needs, without a library: it puts the agent's input inside its own
// object unchanged, and reads two or three fields that Reporter wrote.

// `text` as a JSON string, with its quotes.
std::string jsonString(std::string_view text);

// The object that `text` holds, without the white space around it, or an empty view when `text` is
// anything else, or is cut short. Looks at the brackets and the strings only: enough to know that
// the rest of the request stays what it is, whatever the input holds.
std::string_view jsonObject(std::string_view text);

// The value of a field of `object`, as written there: a string still has its quotes. Nothing when
// there is none. `object` must be one that jsonObject() took.
std::optional<std::string_view> jsonField(std::string_view object, std::string_view name);

// The text of a JSON string that jsonField() gave. Nothing when it is no string, or has an escape
// that a path never needs.
std::optional<std::string> jsonText(std::string_view value);

} // namespace highraven
