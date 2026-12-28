#include "watcher/ClaudeMod.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// How a file of ours is known.
constexpr QByteArrayView kMark("Written by highraven-collector install");

// The session goes on while the program runs, but its end waits for it, so its time is short. One
// after the other, as two that run at once could arrive in the wrong order.
constexpr QByteArrayView
    kModule(R"(// %MARK%. Running that again replaces this file, and edits here are lost then.
//
// Tells High Raven whether this session works, waits or is idle, when its prompt cache goes cold,
// and what each subagent was started for. The few words that describe a subagent's task are the only
// text it hands over. It answers nothing and sends nothing into the session. All that it adds is the
// row "Open in High Raven", in the menu of a right click in the desktop app.
import type { EngineInterface, Register } from 'claude-code'

%COMMANDS%

let last: Promise<unknown> = Promise.resolve()

async function run($: EngineInterface, name: string, news: object) {
  const event = { hook_event_name: name, session_id: await $.session.id(), ...news }
  await $.process.run(HOOK, { stdin: JSON.stringify(event), timeoutMs: 500 })
}

function tell($: EngineInterface, name: string, news: object) {
  last = last.then(() => run($, name, news)).catch(() => {})
}

async function open($: EngineInterface) {
  try {
    const { exitCode, stderr } = await $.process.run([...OPEN, '--session', await $.session.id()])
    if (exitCode !== 0) $.ui.toast(stderr.trim() || 'High Raven did not open')
  } catch {
    $.ui.toast('High Raven did not open')
  }
}

export const register: Register = on => {
  on('session.state', ($, e, next) => {
    tell($, '%STATE%', { status: e.status })
    return next(e)
  })
  on('session.measure', ($, e, next) => {
    const cache = e.promptCache
    if (e.changed.includes('promptCache') && cache?.expiresAt !== undefined)
      tell($, '%DETAILS%', { cache: { until: cache.expiresAt, tokens: cache.recacheTokens } })
    return next(e)
  })
  on('agent.spawn', async ($, e, next) => {
    const started = await next(e)
    if (started.agentId !== undefined)
      tell($, '%DETAILS%', { agent_id: started.agentId, task: e.description, parent_id: e.parentAgentId })
    return started
  })
  on('ui.render', { component: 'ContextMenu' }, ($, e) => {
    const { Button } = $.ui.resolve(e)
    return Button({ key: 'open', label: 'Open in High Raven', onPress: () => open($) })
  })
}
)");

constexpr QByteArrayView kManifest(R"({
  "name": "highraven",
  "version": "1.0.0",
  "description": "Tells High Raven when an approval was given, when the prompt cache goes cold, and what subagents do, and opens a session there. %MARK%."
}
)");

constexpr QByteArrayView kHooks(R"({ "modules": ["./register.ts"] }
)");

enum class Owner { Nobody, Us, Other };

Owner ownerOf(const QList<ClaudeModFile> &files)
{
    Owner owner = Owner::Nobody;
    for (const ClaudeModFile &one : files) {
        if (!one.text.contains(kMark))
            continue; // the same for everybody
        QFile file(one.path);
        if (!file.exists())
            continue;
        if (!file.open(QIODevice::ReadOnly) || !file.readAll().contains(kMark))
            return Owner::Other;
        owner = Owner::Us;
    }
    return owner;
}

QString native(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

} // namespace

QList<ClaudeModFile> claudeModFiles(const QString &configFolder, const AgentHooks::Setup &setup)
{
    const QStringList hook =
        QStringList{native(setup.hook), u"--agent"_s, u"claude"_s, u"--live-only"_s} +
        setup.dataOption;
    // The data option belongs to the program and stands before the command.
    const QStringList open = QStringList{native(setup.collector)} + setup.dataOption +
                             QStringList{u"open"_s, u"--agent"_s, u"claude"_s};
    const QByteArray commands =
        "const HOOK = " + jsonTexts(hook) + "\nconst OPEN = " + jsonTexts(open);
    const auto filled = [&commands](QByteArrayView text) {
        QByteArray result = text.toByteArray();
        result.replace("%MARK%", kMark);
        result.replace("%STATE%", kModState.toUtf8());
        result.replace("%DETAILS%", kModDetails.toUtf8());
        result.replace("%COMMANDS%", commands); // last: a path can hold anything
        return result;
    };
    const QString folder =
        QDir::cleanPath(QDir::fromNativeSeparators(configFolder)) + u"/skills/highraven"_s;
    return {{folder + u"/hooks/register.ts"_s, filled(kModule)},
            {folder + u"/hooks/hooks.json"_s, filled(kHooks)},
            {folder + u"/.claude-plugin/plugin.json"_s, filled(kManifest)}};
}

AgentHooks::State claudeModState(const QString &configFolder, const AgentHooks::Setup &setup)
{
    const QList<ClaudeModFile> files = claudeModFiles(configFolder, setup);
    switch (ownerOf(files)) {
    case Owner::Nobody:
        return AgentHooks::State::Absent;
    case Owner::Other:
        return AgentHooks::State::Unreadable;
    case Owner::Us:
        break;
    }
    for (const ClaudeModFile &one : files) {
        QFile file(one.path);
        if (!file.open(QIODevice::ReadOnly) || file.readAll() != one.text)
            return AgentHooks::State::Outdated;
    }
    return AgentHooks::State::Installed;
}

FileChange installClaudeMod(const QString &configFolder, const AgentHooks::Setup &setup)
{
    switch (claudeModState(configFolder, setup)) {
    case AgentHooks::State::Installed:
        return {};
    case AgentHooks::State::Unreadable:
        return {.changed = false,
                .error = u"%1 was written by someone else"_s.arg(
                    native(QFileInfo(claudeModFiles(configFolder, setup).last().path).path())),
                .backup = {}};
    default:
        break;
    }
    const QList<ClaudeModFile> files = claudeModFiles(configFolder, setup);
    for (const ClaudeModFile &one : files) {
        QSaveFile file(one.path);
        if (!QDir().mkpath(QFileInfo(one.path).path()) || !file.open(QIODevice::WriteOnly) ||
            file.write(one.text) != one.text.size() || !file.commit())
            return {.changed = true,
                    .error = u"%1: %2"_s.arg(native(one.path), file.errorString()),
                    .backup = {}};
    }
    return {.changed = true, .error = {}, .backup = {}};
}

FileChange uninstallClaudeMod(const QString &configFolder, const AgentHooks::Setup &setup)
{
    const QList<ClaudeModFile> files = claudeModFiles(configFolder, setup);
    if (ownerOf(files) != Owner::Us)
        return {};
    FileChange result{.changed = true, .error = {}, .backup = {}};
    // The manifest first: without it nothing is loaded.
    for (qsizetype i = files.size() - 1; i >= 0; --i) {
        QFile file(files[i].path);
        if (file.exists() && !file.remove())
            result.error = u"%1: %2"_s.arg(native(files[i].path), file.errorString());
        QDir().rmdir(QFileInfo(files[i].path).path()); // only when nothing else is in it
    }
    QDir().rmdir(QFileInfo(QFileInfo(files.last().path).path()).path());
    return result;
}

} // namespace highraven
