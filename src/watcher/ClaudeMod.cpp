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
// what each subagent was started for, and, once the user typed "/highraven-progress every ...", how
// far the work is. For that it asks the session's model beside the conversation, so nothing shows in
// the chat. It hands over no other text than the few words of a subagent's task and that one line,
// and sends nothing into the session. All that it adds is the row "Open in High Raven", in the menu
// of a right click in the desktop app.
import type { EngineInterface, Register } from 'claude-code'

import type { Reports } from '../types'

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

)"
            R"(// The reports of the progress. The schedule is kept with the conversation, so it goes on when the
// session is opened again.
const SKILL = 'highraven-progress'
const kept = { plugin: 'highraven', key: 'reports' } as const

type Job = { what: string; since: number; output?: string }

let reports: Reports | null = null
let timer: { cancel: () => void } | undefined
let isAsking = false
let isBusy = false // a turn or a subagent runs
let hasWorked = false // since the last report
let isPaused = false
let wasDone = false // the last report said so
let report = { line: '', at: 0 }
let effort: 'low' | undefined = 'low'
const calls = new Map<string, Job>() // of the session itself, that run now
const jobs = new Map<string, Job>() // its commands in the background

// "10 minutes", "1h 30m", "hour". Undefined for anything else.
function secondsIn(text: string): number | undefined {
  const units: Record<string, number> = { s: 1, m: 60, h: 3600, d: 86400 }
  const part = /(\d+)?\s*(s|secs?|seconds?|m|mins?|minutes?|h|hrs?|hours?|d|days?)(?![a-z])[\s,]*/iy
  let sum = 0
  while (part.lastIndex < text.length) {
    const found = part.exec(text)
    if (!found) return undefined
    sum += Number(found[1] ?? 1) * (units[(found[2] ?? '').charAt(0).toLowerCase()] ?? 0)
  }
  return sum > 0 ? sum : undefined
}

// "every 10 minutes for 2 hours". Undefined for what is left to the skill itself.
function reportsIn(args: string, now: number): Reports | undefined {
  const found = /^every\s+(.+?)(?:\s+(for\s*ever)|\s+for\s+(.+))?$/i.exec(args.trim())
  const words = found?.[1] ?? ''
  const every = secondsIn(words)
  const lasts = found?.[3] ? secondsIn(found[3]) : 0
  if (!found || !every || lasts === undefined || every > 86400) return undefined
  return {
    every: Math.max(every, 60),
    until: lasts > 0 ? now + lasts * 1000 : 0,
    isForever: found[2] !== undefined,
    words: words.replace(/\s+/g, ' '),
  }
}

function startTimer($: EngineInterface) {
  timer?.cancel()
  timer = reports ? $.clock.every(reports.every * 1000, () => ask($)) : undefined
}

async function keep($: EngineInterface, next: Reports | null) {
  reports = next
  isPaused = false
  wasDone = false
  startTimer($)
  await $.state.set(kept, next, { lasts: 'transcript' })
}

async function begin($: EngineInterface, next: Reports): Promise<string> {
  await keep($, next)
  hasWorked = true
  $.clock.after(1000, () => ask($))
  const end = next.until > 0
    ? `, until ${new Date(next.until).toLocaleString(undefined, { dateStyle: 'medium', timeStyle: 'short' })}`
    : ''
  return `High Raven gets this session's progress every ${next.words}${end}. Nothing of it shows here.`
}

async function stop($: EngineInterface): Promise<string> {
  await keep($, null)
  tell($, '%PROGRESS%', { ended: true })
  return 'High Raven gets no more reports of the progress at an interval.'
}

function minutesSince(time: number, now: number): string {
  const minutes = Math.round((now - time) / 60000)
  return minutes < 1 ? 'less than a minute' : `${minutes} min`
}

// The end of what a command wrote, where a count can be.
async function endOf($: EngineInterface, path: string): Promise<string> {
  try {
    const { size } = await $.fs.stat(path)
    const text = await $.fs.read(path, { offset: Math.max(0, size - 300), length: 300 })
    return text.trim().split(/[\r\n]+/).slice(-3).join(' / ')
  } catch {
    return ''
  }
}

// What the model cannot look up, as it has no tools here.
async function facts($: EngineInterface, now: number): Promise<string> {
  const lines = [`It is ${new Date(now).toISOString()} now.`]
  if (report.at > 0)
    lines.push(`Your last report was ${minutesSince(report.at, now)} ago: ${report.line}`)
  for (const call of calls.values())
    lines.push(`Runs now, for ${minutesSince(call.since, now)}: ${call.what}`)
  for (const job of jobs.values()) {
    const end = job.output ? await endOf($, job.output) : ''
    lines.push(`Runs in the background, for ${minutesSince(job.since, now)}: ${job.what}` +
      (end ? `. Its output ends with: ${end}` : ''))
  }
  return lines.join('\n')
}

)"
            R"(const QUESTION = `This is a question of the High Raven dashboard, beside the conversation. It does not show in the chat, and your answer changes nothing there. The work goes on meanwhile without this: what the user asked for last is being done right now, by you in the conversation itself, also when it does not look begun here. So do none of it here. Call no tool: each call fails, and says nothing of the work.

Say how far this session's work is, in one line of this form and nothing else:

65% · 13/20 · 45m left · Accounts page

Do not think it over for long: roughly right is good enough. Leave out a part that you do not know.

- 65%: how much of the work that the user asked for is done, by time and not by steps: the time that it took so far, as a share of that and the time left together. Do not count pauses. 100% only when nothing is left to do, nothing runs, and no question of yours that the work needs is open.
- 13/20: how many steps are done, only of the list of tasks that you keep in this session. Leave it out when you keep none. Never count anything else.
- 45m left: how long until all of it is done, as a plain figure such as 5m or 1h 30m. It matters most to the reader, so give at least a rough figure whenever work is left. Work it out anew from the steps that are still to come, by how long such steps took before. A wait whose end can be known counts, such as a CI run. One whose end nobody can know does not, such as a review or an answer of the user: then give only the time of the work after it and name the wait, as 45m left after !123 merges.
- Accounts page: what you work on now, in a few words, and what comes after it when the time left covers much more. For a test run or a build that goes on, say how far it is when that is known: desktop tests 120/250, then iOS.

Plain text only: no secrets, no file contents, no local folder paths.

When all that is left waits for something whose end nobody can know, and nothing that runs moves the work on, add one more line with only the word WAITING. A server that was left running, or a command that only watches for that thing, moves nothing on.

Answer now, with the line alone.`

async function ask($: EngineInterface) {
  const now = Date.now()
  if (!reports || isAsking) return
  if (reports.until > 0 && now >= reports.until) return keep($, null)
  if (isPaused || !(isBusy || hasWorked || jobs.size > 0)) return
  isAsking = true
  hasWorked = false
  try {
    const prompt = `${QUESTION}\n\n${await facts($, now)}`
    const reply = await $.model.fork(effort ? { prompt, effort } : { prompt })
    if (!reports) return // ended meanwhile
    if (!reply.isAnswered) {
      hasWorked = true // so the next one tries again
      return
    }
    // A model that takes no effort for a single message read the whole conversation anew for it.
    if (reply.usage.cache_creation_input_tokens > reply.usage.cache_read_input_tokens)
      effort = undefined
    const lines = reply.text.split('\n').map(line => line.trim()).filter(line => line !== '')
    const isWaiting = lines.includes('WAITING')
    const line = lines.find(one => /^\W*\d/.test(one)) ?? '' // none when there is no work yet
    const goesOn = isBusy || hasWorked || (jobs.size > 0 && !isWaiting)
    // Said once, it can be wrong, and then the reports would be over in the middle of the work.
    const saysDone = /^100\s*%/.test(line) && !goesOn
    const isDone = saysDone && wasDone && !reports.isForever
    wasDone = saysDone
    if (line !== '') report = { line, at: now }
    isPaused = !goesOn
    tell($, '%PROGRESS%', {
      text: line,
      every_seconds: reports.every,
      until: reports.until,
      paused: isPaused,
      ended: isDone,
    })
    if (isDone) await keep($, null)
  } catch {
    hasWorked = true
  } finally {
    isAsking = false
  }
}

// The session works again, so the reports go on, the first one after an interval.
function wake($: EngineInterface) {
  hasWorked = true
  if (isPaused) {
    isPaused = false
    startTimer($)
  }
}

)"
            R"(export const register: Register = on => {
  on('session.start', async ($, e, next) => {
    const started = await next(e)
    reports = (await $.state.get(kept)).value ?? null
    startTimer($)
    return started
  })
  on('session.state', ($, e, next) => {
    tell($, '%STATE%', { status: e.status })
    isBusy = e.status === 'busy'
    if (isBusy) wake($)
    return next(e)
  })
  on('command.run', { command: 'highraven-progress' }, async ($, e, next) => {
    const wanted = reportsIn(e.args, Date.now())
    if (wanted) return { text: await begin($, wanted), isTextDisplayOnly: true }
    if (reports && /^stop$/i.test(e.args.trim()))
      return { text: await stop($), isTextDisplayOnly: true }
    return next(e)
  })
  on('tool.call', async ($, e, next) => {
    if (e.agentId !== undefined) return next(e)
    wake($)
    // The model took the skill by itself, as the user asked in other words.
    if (e.tool === 'Skill' && e.skill === SKILL) {
      const wanted = reportsIn(e.args ?? '', Date.now())
      const isStop = reports && /^stop$/i.test((e.args ?? '').trim())
      if (wanted || isStop) {
        const text = wanted ? await begin($, wanted) : await stop($)
        return {
          result: { success: true, commandName: SKILL },
          context: [`Done, with nothing left to do for it. Tell the user in one sentence: ${text}`],
        }
      }
    }
    const input = e as { description?: unknown; command?: unknown }
    const what = `${e.tool} ${String(input.description ?? input.command ?? '').slice(0, 200)}`.trim()
    const job: Job = { what, since: Date.now() }
    calls.set(e.tool_use_id, job)
    try {
      const done = await next(e)
      const its = done.result as { backgroundTaskId?: string; backgroundOutputPath?: string } | undefined
      if (its?.backgroundTaskId)
        jobs.set(its.backgroundTaskId, { ...job, output: its.backgroundOutputPath })
      return done
    } finally {
      calls.delete(e.tool_use_id)
    }
  })
  on('classic.Stop', ($, e, next) => {
    // Only this says which commands have ended.
    const running = new Set((e.background_tasks ?? []).map(task => task.id))
    for (const id of jobs.keys()) if (!running.has(id)) jobs.delete(id)
    calls.clear()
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

// What the module keeps with the conversation.
constexpr QByteArrayView kTypes(R"(// %MARK%.
export type Reports = {
  every: number // seconds
  until: number // milliseconds since 1970, or 0 for no end
  isForever: boolean // also when nothing is left to do
  words: string // the interval, as the user wrote it
}

declare module 'claude-code' {
  interface PluginState {
    highraven: { reports: Reports | null }
  }
}
)");

constexpr QByteArrayView kManifest(R"({
  "name": "highraven",
  "version": "1.1.0",
  "description": "Tells High Raven when an approval was given, when the prompt cache goes cold, what subagents do, and how far the work is when asked to, and opens a session there. %MARK%.",
  "types": "./types/index.d.ts"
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
        result.replace("%PROGRESS%", kModProgress.toUtf8());
        result.replace("%COMMANDS%", commands); // last: a path can hold anything
        return result;
    };
    const QString folder =
        QDir::cleanPath(QDir::fromNativeSeparators(configFolder)) + u"/skills/highraven"_s;
    return {{folder + u"/hooks/register.ts"_s, filled(kModule)},
            {folder + u"/types/index.d.ts"_s, filled(kTypes)},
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
