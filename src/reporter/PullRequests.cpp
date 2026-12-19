#include "reporter/PullRequests.h"

#include "reporter/ShellCommand.h"
#include "reporter/ToolCall.h"

#include <QRegularExpression>

#include <algorithm>
#include <array>

namespace highraven
{

namespace
{

// The longest link that a collector keeps.
constexpr int kMaxLength = 500;

const QRegularExpression &linkPattern()
{
    static const QRegularExpression pattern(QStringLiteral(
        R"((https?)://([A-Za-z0-9.-]+(?::[0-9]+)?)/)"
        R"((?:([A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+/pull/)|((?:[A-Za-z0-9_.-]+/)*[A-Za-z0-9_.-]+/-/merge_requests/))([0-9]+))"));
    return pattern;
}

QString linkOf(const QRegularExpressionMatch &match)
{
    return match.captured(1) + QStringLiteral("://") + match.captured(2).toLower() + u'/' +
           match.captured(3) + match.captured(4) + match.captured(5);
}

bool isWordCharacter(QChar c)
{
    return c == u'_' || (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'z') ||
           (c >= u'A' && c <= u'Z');
}

// git, any number of -C <folder> and -c <name=value>, push. A push to GitLab prints a link.
bool pushes(const QStringList &words)
{
    for (qsizetype i = 0; i < words.size(); ++i) {
        if (commandName(words[i]) != u"git")
            continue;
        qsizetype next = i + 1;
        while (next + 1 < words.size() &&
               (words[next] == QLatin1StringView("-C") || words[next] == QLatin1StringView("-c")))
            next += 2;
        if (next < words.size() && words[next] == u"push")
            return true;
    }
    return false;
}

bool namesPullRequests(const QString &command)
{
    static constexpr std::array commands{"gh pr create", "gh pr view",     "gh pr checks",
                                         "gh pr merge",  "glab mr create", "glab mr view"};
    const QString plain = command.simplified();
    if (std::any_of(commands.begin(), commands.end(),
                    [&](const char *name) { return plain.contains(QLatin1StringView(name)); }))
        return true;
    const QList<QStringList> parts = splitCommand(command);
    return std::any_of(parts.begin(), parts.end(), pushes);
}

void addLinks(const QString &text, QStringList &links)
{
    QString plain = text;
    plain.replace(QLatin1StringView("\\/"), QLatin1StringView("/")); // JSON may escape it
    for (const QRegularExpressionMatch &match : linkPattern().globalMatch(plain)) {
        if (links.size() >= kMaxPullRequests)
            return;
        const qsizetype end = match.capturedEnd();
        if (end < plain.size() && isWordCharacter(plain[end]))
            continue; // pull/12abc
        if (const QString link = linkOf(match); !links.contains(link))
            links.append(link);
    }
}

} // namespace

QStringList pullRequestsOf(const ToolCall &call)
{
    if (call.tool == u"mcp__ccd_pr__bind_pr") // its answer names it in words only
        return pullRequestsIn(call.input[u"url"].toString());
    // Not update_pull_request: to edit one does not make it the session's.
    const bool server = call.tool.startsWith(QLatin1StringView("mcp__")) &&
                        (call.tool.endsWith(QLatin1StringView("create_pull_request")) ||
                         call.tool.endsWith(QLatin1StringView("create_merge_request")) ||
                         call.tool.endsWith(QLatin1StringView("pull_request_read")));
    if (!server && !namesPullRequests(call.shellCommand()))
        return {};
    QStringList links;
    for (const QString &text : call.responseTexts())
        addLinks(text, links);
    return links;
}

QStringList pullRequestsIn(const QString &text)
{
    QStringList links;
    addLinks(text, links);
    return links;
}

QString pullRequestFrom(const QString &text)
{
    const QString trimmed = text.trimmed();
    const QRegularExpressionMatch match = linkPattern().match(
        trimmed, 0, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
    if (!match.hasMatch())
        return {};
    const qsizetype end = match.capturedEnd();
    if (end < trimmed.size() && !QStringLiteral("/?#").contains(trimmed[end]))
        return {};
    const QStringView number = match.capturedView(5);
    const QString link = linkOf(match);
    if (number.startsWith(u'0') || number.size() > 9 || link.size() > kMaxLength)
        return {};
    return link;
}

} // namespace highraven
