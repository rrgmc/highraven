#include "reporter/CiWaits.h"

#include "reporter/PullRequests.h"
#include "reporter/ShellCommand.h"
#include "reporter/ToolCall.h"

#include <algorithm>

namespace highraven
{

namespace
{

constexpr int kMaxWaits = 5;

// Whether the arguments turn `flag` on: as --flag, --flag=true or --flag=1.
bool isOn(const QStringList &arguments, const QString &flag)
{
    bool on = false;
    for (const QString &argument : arguments) {
        if (argument == flag) {
            on = true;
        } else if (argument.startsWith(flag + u'=')) {
            const QString value = argument.sliced(flag.size() + 1).toLower();
            on = value == u"true" || value == u"1";
        }
    }
    return on;
}

QString firstPullRequest(const QStringList &texts)
{
    for (const QString &text : texts) {
        if (const QStringList links = pullRequestsIn(text); !links.isEmpty())
            return links.first();
    }
    return kUnknownPullRequest;
}

QList<CiWaitChange> shellChanges(const ToolCall &call)
{
    using Kind = CiWait::Kind;
    QList<CiWaitChange> changes;
    for (const QStringList &words : splitCommand(call.shellCommand())) {
        for (qsizetype i = 0; i + 2 < words.size(); ++i) {
            const QString name = commandName(words[i]);
            const bool gh = name == u"gh" && words[i + 1] == u"pr";
            const bool glab = name == u"glab" && words[i + 1] == u"mr";
            if ((!gh && !glab) || words[i + 2] != u"merge")
                continue;
            const QStringList arguments = words.sliced(i + 3);
            const QStringList output = call.responseTexts();
            const QString pullRequest = firstPullRequest(arguments + output);
            if (gh && isOn(arguments, QStringLiteral("--disable-auto"))) {
                changes.append({false, {Kind::AutoMerge, pullRequest}});
            } else if (gh && isOn(arguments, QStringLiteral("--auto"))) {
                changes.append({true, {Kind::AutoMerge, pullRequest}});
            } else if (gh && std::any_of(output.begin(), output.end(), [](const QString &text) {
                           return text.contains(QLatin1StringView("merge queue"),
                                                Qt::CaseInsensitive);
                       })) {
                // The command alone does not tell a queue from a merge at once.
                changes.append({true, {Kind::MergeQueue, pullRequest}});
            } else if (glab && (isOn(arguments, QStringLiteral("--auto-merge")) ||
                                isOn(arguments, QStringLiteral("--when-pipeline-succeeds")))) {
                changes.append({true, {Kind::AutoMerge, pullRequest}});
            }
            break;
        }
    }
    return changes;
}

} // namespace

QList<CiWaitChange> ciWaitChanges(const ToolCall &call)
{
    const bool autoMerge = call.tool == u"mcp__ccd_pr__set_auto_merge";
    if (!autoMerge && call.tool != u"mcp__ccd_pr__set_monitor")
        return shellChanges(call);
    const QJsonValue on = call.input[autoMerge ? u"enabled" : u"auto_fix"];
    if (!on.isBool())
        return {}; // such as a monitor of the comments alone
    return {{on.toBool(),
             {autoMerge ? CiWait::Kind::AutoMerge : CiWait::Kind::Monitor,
              firstPullRequest({call.input[u"url"].toString()})}}};
}

QList<CiWait> withChanges(QList<CiWait> waits, const QList<CiWaitChange> &changes)
{
    for (const CiWaitChange &change : changes) {
        waits.removeIf([&](const CiWait &wait) {
            return wait.kind == change.wait.kind &&
                   (wait.pullRequest == change.wait.pullRequest ||
                    (!change.on && (wait.pullRequest == kUnknownPullRequest ||
                                    change.wait.pullRequest == kUnknownPullRequest)));
        });
        if (change.on)
            waits.append(change.wait);
    }
    return waits.size() > kMaxWaits ? waits.last(kMaxWaits) : waits;
}

QString waitedFor(const QList<CiWait> &waits)
{
    for (auto wait = waits.crbegin(); wait != waits.crend(); ++wait) {
        if (wait->pullRequest != kUnknownPullRequest)
            return wait->pullRequest;
    }
    return waits.isEmpty() ? QString() : kUnknownPullRequest;
}

} // namespace highraven
