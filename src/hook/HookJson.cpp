#include "hook/HookJson.h"

#include <vector>

namespace highraven
{

namespace
{

constexpr std::string_view kSpace = " \t\r\n";

std::string_view trimmed(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(kSpace);
    if (first == std::string_view::npos)
        return {};
    return text.substr(first, text.find_last_not_of(kSpace) - first + 1);
}

// The position after the string that starts at `start`, or npos when it does not end.
std::size_t afterString(std::string_view text, std::size_t start)
{
    std::size_t i = text.find_first_of("\"\\", start + 1);
    while (i != std::string_view::npos && text[i] == '\\')
        i = text.find_first_of("\"\\", i + 2); // after what the backslash escapes
    return i == std::string_view::npos ? i : i + 1;
}

} // namespace

std::string jsonString(std::string_view text)
{
    constexpr char kHex[] = "0123456789abcdef";
    std::string result = "\"";
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            result += '\\';
            result += c;
        } else if (byte < 0x20) {
            result += "\\u00";
            result += kHex[byte >> 4];
            result += kHex[byte & 15];
        } else {
            result += c;
        }
    }
    return result + '"';
}

std::string_view jsonObject(std::string_view text)
{
    text = trimmed(text);
    if (text.empty() || text.front() != '{')
        return {};
    std::vector<char> open;
    for (std::size_t i = text.find_first_of("\"{}[]"); i != std::string_view::npos;
         i = text.find_first_of("\"{}[]", i)) {
        switch (text[i]) {
        case '"':
            i = afterString(text, i);
            if (i == std::string_view::npos)
                return {};
            continue;
        case '{':
            open.push_back('}');
            break;
        case '[':
            open.push_back(']');
            break;
        default:
            if (open.empty() || open.back() != text[i])
                return {};
            open.pop_back();
            if (open.empty())
                return i + 1 == text.size() ? text : std::string_view();
        }
        ++i;
    }
    return {};
}

std::optional<std::string_view> jsonField(std::string_view object, std::string_view name)
{
    int depth = 0;
    bool expectName = false;
    bool found = false; // the name was just read
    for (std::size_t i = 0; i < object.size();) {
        const char c = object[i];
        if (c == '"') {
            const std::size_t end = afterString(object, i);
            if (end == std::string_view::npos)
                return std::nullopt;
            if (depth == 1 && expectName) {
                found = object.substr(i + 1, end - i - 2) == name;
                expectName = false;
            }
            i = end;
            continue;
        }
        if (c == '{' || c == '[') {
            ++depth;
            expectName = depth == 1;
        } else if (c == '}' || c == ']') {
            --depth;
        } else if (c == ',' && depth == 1) {
            expectName = true;
        } else if (c == ':' && depth == 1 && found) {
            // The value runs to the next comma or the end of this object.
            std::size_t end = i + 1;
            for (int inner = 0; end < object.size();) {
                const char d = object[end];
                if (d == '"') {
                    end = afterString(object, end);
                    if (end == std::string_view::npos)
                        return std::nullopt;
                    continue;
                }
                if (inner == 0 && (d == ',' || d == '}'))
                    break;
                inner += d == '{' || d == '[' ? 1 : d == '}' || d == ']' ? -1 : 0;
                ++end;
            }
            return trimmed(object.substr(i + 1, end - i - 1));
        }
        ++i;
    }
    return std::nullopt;
}

std::optional<std::string> jsonText(std::string_view value)
{
    if (value.size() < 2 || value.front() != '"' || value.back() != '"')
        return std::nullopt;
    value = value.substr(1, value.size() - 2);
    std::string text;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '\\') {
            ++i;
            if (i == value.size() || (value[i] != '"' && value[i] != '\\' && value[i] != '/'))
                return std::nullopt;
        }
        text += value[i];
    }
    return text;
}

} // namespace highraven
