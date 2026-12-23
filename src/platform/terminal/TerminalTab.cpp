#include "platform/terminal/TerminalTab.h"

#include "platform/core/PrivateFiles.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace highraven
{

namespace
{

using namespace Qt::StringLiterals;

// More than anybody has open. Those that are closed are never asked for again.
constexpr qsizetype kMostTabs = 100;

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

TabMemory TabMemory::load(const QString &file)
{
    TabMemory memory;
    QFile input(file);
    if (!input.open(QIODevice::ReadOnly))
        return memory;
    const QJsonArray seen = QJsonDocument::fromJson(input.readAll()).array();
    for (const QJsonValue &one : seen) {
        const Seen entry{one["console"_L1].toString(), one["tab"_L1].toString()};
        if (!entry.console.isEmpty() && !entry.tab.isEmpty())
            memory.m_seen.append(entry);
    }
    return memory;
}

bool TabMemory::save(const QString &file) const
{
    if (!m_isNew)
        return true;
    if (!ensurePrivateFolder(QFileInfo(file).path()))
        return false;
    QJsonArray seen;
    for (const Seen &one : m_seen.last(std::min(m_seen.size(), kMostTabs)))
        seen.append(QJsonObject{{"console"_L1, one.console}, {"tab"_L1, one.tab}});
    const QByteArray data = QJsonDocument(seen).toJson(QJsonDocument::Compact);
    QSaveFile output(file);
    return output.open(QIODevice::WriteOnly) && output.write(data) == data.size() &&
           output.commit();
}

QString TabMemory::tabOf(const QString &console) const
{
    const auto seen = std::ranges::find(m_seen, console, &Seen::console);
    return seen == m_seen.end() ? QString() : seen->tab;
}

void TabMemory::remember(const QString &console, const QString &tab)
{
    if (console.isEmpty() || tab.isEmpty() || tabOf(console) == tab)
        return;
    m_seen.removeIf([&console](const Seen &seen) { return seen.console == console; });
    m_seen.append({console, tab});
    m_isNew = true;
}

std::optional<qsizetype> findTab(const TitledConsole &console,
                                 const std::optional<QList<TitledConsole>> &others,
                                 const QList<NamedTab> &tabs, TabMemory &memory)
{
    std::optional<qsizetype> found;
    if (others) {
        const QList<TitledConsole> all = QList<TitledConsole>{console} + *others;
        QStringList names;
        for (const NamedTab &tab : tabs)
            names.append(tab.name);
        for (qsizetype i = 0; i < all.size(); ++i) {
            QStringList otherTitles;
            for (qsizetype other = 0; other < all.size(); ++other) {
                if (other != i)
                    otherTitles.append(all.at(other).title);
            }
            const auto tab = tabOfTitle(all.at(i).title, otherTitles, names);
            if (tab)
                memory.remember(all.at(i).id, tabs.at(*tab).id);
            if (i == 0)
                found = tab;
        }
    }
    if (found)
        return found;
    const QString known = memory.tabOf(console.id);
    const auto tab = std::ranges::find(tabs, known, &NamedTab::id);
    if (known.isEmpty() || tab == tabs.end())
        return std::nullopt;
    return tab - tabs.begin();
}

} // namespace highraven
