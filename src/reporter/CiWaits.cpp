#include "reporter/CiWaits.h"

#include "reporter/PullRequests.h"
#include "reporter/ShellCommand.h"
#include "reporter/ToolCall.h"

#include <algorithm>

using namespace Qt::StringLiterals;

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

QList<CiWaitChange> shellChanges(const ToolCall &call)
{
    using Kind = CiWait::Kind;
    QList<CiWaitChange> changes;
    for (const QStringList &words : splitCommand(call.command)) {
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

bool isLoop(const QString &name)
{
    static const QStringList loops{u"while"_s, u"until"_s, u"for"_s, u"sleep"_s, u"start-sleep"_s};
    return loops.contains(name);
}

} // namespace

QString firstPullRequest(const QStringList &texts)
{
    for (const QString &text : texts) {
        if (const QStringList links = pullRequestsIn(text); !links.isEmpty())
            return links.first();
    }
    return kUnknownPullRequest;
}

QList<CiWaitChange> ciWaitChanges(const ToolCall &call)
{
    return call.waits + shellChanges(call);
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
        if (wait->pullRequest != kUnknownPullRequest && wait->pullRequest != kRunOnly)
            return wait->pullRequest;
    }
    if (waits.isEmpty())
        return {};
    const bool unknown = std::any_of(waits.begin(), waits.end(), [](const CiWait &wait) {
        return wait.pullRequest == kUnknownPullRequest;
    });
    return unknown ? kUnknownPullRequest : kRunOnly;
}

std::optional<CiWait> ciWatchOf(const QString &command)
{
    bool watches = false;
    bool loops = false;
    bool asks = false;
    QString pullRequest;
    for (const QStringList &words : splitCommand(command)) {
        for (qsizetype i = 0; i < words.size(); ++i) {
            const QString name = commandName(words[i]);
            if (i == 0 && isLoop(name))
                loops = true;
            if ((name != u"gh" && name != u"glab") || i + 1 >= words.size())
                continue;
            const QStringList arguments = words.sliced(i + 1);
            const QString &group = arguments[0];
            const QString action = arguments.size() > 1 ? arguments[1] : QString();
            if (name == u"gh") {
                if (group == u"run" && action == u"watch") {
                    watches = true;
                } else if (group == u"pr" && action == u"checks" &&
                           isOn(arguments, u"--watch"_s)) {
                    watches = true;
                    if (pullRequest.isEmpty())
                        pullRequest = firstPullRequest(arguments.sliced(2));
                }
                asks = asks || group == u"run" || group == u"pr" || group == u"api";
            } else {
                if (group == u"ci" &&
                    (action == u"trace" ||
                     (action == u"status" &&
                      (isOn(arguments, u"--live"_s) || arguments.contains(u"-l"_s)))))
                    watches = true;
                asks = asks || group == u"ci" || group == u"mr" || group == u"api";
            }
            if (pullRequest.isEmpty() || pullRequest == kUnknownPullRequest) {
                if (const QString named = firstPullRequest(arguments);
                    named != kUnknownPullRequest)
                    pullRequest = named;
            }
            break;
        }
    }
    if (!watches && !(loops && asks))
        return std::nullopt;
    return CiWait{CiWait::Kind::Watch, pullRequest.isEmpty() ? kRunOnly : pullRequest};
}

} // namespace highraven
