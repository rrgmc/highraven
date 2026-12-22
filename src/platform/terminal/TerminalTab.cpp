#include "platform/terminal/TerminalTab.h"

#include <algorithm>

namespace highraven
{

namespace
{

// Without the signs in front, unless there is nothing else.
QString textOf(const QString &title)
{
    const auto start = std::ranges::find_if(title, [](QChar c) { return c.isLetterOrNumber(); });
    return start == title.end() ? title.trimmed() : title.mid(start - title.begin()).trimmed();
}

} // namespace

std::optional<qsizetype> tabOfTitle(const QString &title, const QStringList &otherTitles,
                                    const QStringList &tabs)
{
    const QString text = textOf(title);
    const auto isSame = [&text](const QString &other) { return textOf(other) == text; };
    if (text.isEmpty() || std::ranges::any_of(otherTitles, isSame) ||
        std::ranges::count_if(tabs, isSame) != 1)
        return std::nullopt;
    return std::ranges::find_if(tabs, isSame) - tabs.begin();
}

} // namespace highraven
