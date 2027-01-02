# Running sessions in High Raven

Status: research, written 2026-12-25, with [answering from the board](#answering-from-the-board) extended on 2026-12-26 and 2027-01-02. **Not planned, and not to be built in the short term.** Nothing here was tried: it comes from the documentation, the terms and the source code of others, read on those days.

The question: what would it take for High Raven to run full sessions, with all their output, my prompts, the approvals and the answers to questions, and without a terminal window? Would it need private interfaces, and is it allowed?

## In short

- **It can be done with public interfaces.** Several programs [do it already](#programs-that-do-it).
- **It covers only the sessions that High Raven starts.** A session that runs in a terminal or in an agent's own app [cannot be taken over](#sessions-that-already-run) in general.
- **The terms leave a way** for a program that starts the user's own, unmodified agent and never touches its sign-in. [Both vendors set limits](#is-it-allowed), to read again before any work.
- **Most of the work is not the connection to the agents.** It is the view of a conversation, the process that keeps sessions alive, and [the security](#what-it-would-take).
- **It would be a second product.** High Raven watches sessions wherever they run. That is of use beside any of these programs.

## What there is today

- [The page in a tab](design.md#the-page-in-a-tab) shows a session's own page in the main window. With [Remote Control](claude-code.md#remote-control) on, a Claude session can be read there in full, prompted and answered. This needs no work on a conversation view.
- [Open in Claude](design.md#opening-a-session-in-its-own-app) goes to the session in the agent's own app.

## The interfaces

| Interface | What it gives | For a C++ program |
|---|---|---|
| [Claude Agent SDK](https://code.claude.com/docs/en/agent-sdk/overview) | messages as they come, several prompts in one session, approvals, questions, resuming | Python and TypeScript only: a helper process |
| `claude -p` with JSON streams ([documentation](https://code.claude.com/docs/en/headless)) | the same program, which the SDK runs | possible, but the page does not describe the format of the input |
| [Codex app-server](https://learn.chatgpt.com/docs/app-server) | conversations, history, approvals, questions, sign-in | JSON-RPC over stdin and stdout, or a Unix socket |
| [Agent Client Protocol](https://agentclientprotocol.com) (ACP) | one protocol for many agents: messages, tool calls, approvals, questions | JSON-RPC over stdin and stdout |

- **Claude Agent SDK.** One callback, `canUseTool`, gets [the approvals and the questions](https://code.claude.com/docs/en/agent-sdk/user-input). A question comes as the tool `AskUserQuestion`, and the program returns the chosen answers. Subagents cannot ask questions this way.
- **Codex app-server.** The Codex extension for VS Code uses it, and it is offered for "a deep integration inside your own product". Approvals come as `item/commandExecution/requestApproval` and `item/fileChange/requestApproval`. Questions (`tool/requestUserInput`) are experimental, and so is the WebSocket transport.
- **ACP.** [Its list of agents](https://agentclientprotocol.com/get-started/agents) has Claude and Codex through adapters, and Gemini CLI, Cursor, OpenCode and Grok through a command of their own. Approvals come as `session/request_permission`. Questions (`elicitation/create`) are stable since July 2026. Loading an earlier session is optional for an agent.
- **C++ and ACP.** There is no official C++ library. Two small ones are on [the community's list](https://agentclientprotocol.com/libraries/community): [acpp](https://github.com/dunkbing/acpp) (MIT) and [buraq](https://github.com/khubaibumer/buraq) (Apache 2.0). Neither was opened.

**ACP would be the first choice,** since one client covers every agent, and the watcher already keeps what is particular to one agent in an adapter. It may show less than an agent's own interface does. That was not compared.

## Sessions that already run

- **Claude.** Remote Control is made for claude.ai and the Claude app. Its [documentation](https://code.claude.com/docs/en/remote-control) names no interface for other programs, and using it from one would be a private interface.
- **Codex.** Sessions in the terminal run in [a shared background process](codex.md#processes), which is an app-server. `thread/resume` can rejoin a running conversation. Whether two programs can control one at the same time is not documented.
- **A session that has ended** can be resumed by its ID, on the same computer. Nothing was found on what happens when the first program still has it open.

### Answering from the board

A smaller step, without running any session: I answer a question or an approval in High Raven, send the session a message, or stop its turn. For Claude Code there are two ways into a session that already runs:

| | Our [hook](claude-code.md#events-used) | A [mod](claude-code.md#mods) |
|---|---|---|
| Allow or deny an approval | [yes](https://code.claude.com/docs/en/hooks) | yes |
| Answer `AskUserQuestion` | yes | yes |
| Send a message | yes, [in two ways](#with-a-hook-as-kith-does-it) | yes, at any time |
| Stop a turn | no | yes |
| Needs | nothing new, and a second hook for messages to an idle session | a mod in each config folder, Claude Code 2.1.287 or newer |

**With the hook** this breaks two of its rules. Today it never writes to stdout, and it never holds a session up. Here it would have to wait for me: Claude Code gives a command hook 600 s by default, and then goes on without its answer. The hook's entry in the settings can name a longer time.

**With a mod** it is done today by [agent-supervisor](https://github.com/mkh01/agent-supervisor) (MIT), whose [module](https://github.com/mkh01/agent-supervisor/blob/c910490a4127cd0c757766f412985e26f6f31c2d/mod/hooks/register.ts) was read on 2026-12-26 and not run. The calls are in [Mods](claude-code.md#acting-on-a-session).

- **An approval or a question** is held open. The mod asks its server for the answer, which replies "wait" after 20 s, and the mod asks again. The answer goes back to Claude Code as if a hook had decided.
- **Nobody answers:** the server gives the request back after 35 s, and a question after 3 minutes, so that it can be answered in the terminal. It holds one only while its page is open on that session. A session without a window is held for as long as the page is open.
- **It leaves some out:** plans to approve, and any request with more than 16,000 characters.
- **A message or a stop** goes the other way. The mod asks its server every 1.2 s whether there is something to do. A stop names the turn that I saw, so it cannot end a later one.

#### With a hook, as kith does it

[kith](https://github.com/connorhriley/kith) (MIT) answers Claude Code and Codex with hooks alone. Its [code](https://github.com/connorhriley/kith/blob/1fbfb7733463d25b593af5f638a7b3cf0ea8c371/internal/hook/ask.go) and its [documentation](https://github.com/connorhriley/kith/blob/1fbfb7733463d25b593af5f638a7b3cf0ea8c371/docs/integrations.md) were read on 2027-01-02, and nothing was run.

- **An approval, a question or a plan of Claude Code:** the hook for `PermissionRequest` waits for up to a day. By its changelog, Claude Code shows its own dialog meanwhile, and the first answer wins. No hook tells that I answered in Claude Code, so kith looks for the tool's result in the transcript and then lets go.
- **An approval of Codex:** Codex shows nothing until the hook ends. So kith holds it only while another app is in front, and for two minutes at most. It gives it back at once when I go to Codex. The answer may have no field but `behavior`, or Codex refuses it.
- **A message to a session that works** goes in with the `PostToolUse` of the next edit or command, as `additionalContext`, or with `Stop`, as the reason to go on.
- **A message to an idle session** of Claude Code comes from a second hook for `Stop`, with [`asyncRewake`](claude-code.md#writing-the-hook-into-the-settings). It waits in the background, and ends with exit code 2 and the message on stderr when there is one.
- **Each waiting hook is a process** that stays for as long as the session is idle or asks. kith ends it when the agent's process is gone.
- **Nobody there:** it holds nothing for `claude -p` and `codex exec`, which would hang.
- **An agent cannot answer for me:** kith looks at the programs above the one that sends an answer or a message. It refuses one that runs under an agent, and one without a terminal unless it is kith's own app. It says itself that a program written to get around this still could.

#### What High Raven would need

- **A way back.** Today what a session does goes one way, from the watcher to the collector. An answer would go from the UI to the collector, to the right watcher, and into the session.
- **An answer for one request only.** It names the session and the request, counts once, and is refused when the request is over, such as when it was answered in the terminal.
- **The whole request on the screen.** Today only [a few words on an approval](watcher.md#what-an-approval-is-for), one line of a question and the names of its answers leave the machine. Nobody can approve a command that they do not see, so the command or the change would have to leave it too. That changes the list in [Security and privacy](design.md#security-and-privacy). Answering only on the computer that runs the session would avoid it.
- **A safe end for every failure.** With no answer, no network or a stopped watcher, Claude Code asks in its own window, as it does now. Nothing is ever allowed by itself.
- **A time limit** for holding a request, since [a session is never slowed down by being watched](design.md). It should be held only when I asked for that, such as by a switch for the session.

#### What has to be decided first

- **Who may answer.** A forged answer or message runs a command on the computer. Today a paired device can only see the board and change marks and settings, so this needs a permission of its own for each device, off at first, and the [security review](security-review.md) again.
- **An agent's own programs.** They run as the same user and can read the tokens of this computer. So an agent could approve its own request, unless the sender is checked, as [kith does](#with-a-hook-as-kith-does-it). That makes it harder and not impossible.
- **What to begin with.** To deny, to stop a turn and to choose one of the answers that a question offers risk the least. To allow a command and to send free text risk the most.
- **The other agents.** Codex can be answered through its [app-server](#the-interfaces), and an approval also [with a hook](#with-a-hook-as-kith-does-it). For Antigravity nothing was looked up.

#### To check

- Whether the terminal, the desktop app and VS Code show their own dialog while a hook or a mod holds the request. For a hook kith says that Claude Code does. For a mod, that agent-supervisor gives it back "to the terminal" suggests that they do not. The [documentation](https://code.claude.com/docs/en/hooks) was not seen to say it.
- What the session shows when it is answered from outside, and whether `session.state` still says `waiting`.
- Whether a message that a mod sends as mine counts as mine for auto mode. By the API's description only one that answers my own press or command in that session does.

## Is it allowed?

This is a reading of the vendors' pages, not legal advice.

### Anthropic

From [Legal and compliance](https://code.claude.com/docs/en/legal-and-compliance) and the [SDK's overview](https://code.claude.com/docs/en/agent-sdk/overview):

- **An API key** is the way that is meant for programs of other developers.
- **Not allowed without approval:** to offer the sign-in of claude.ai in one's own program, to route requests through a user's plan, or to collect, store or pass on the sign-in's tokens.
- **A product may run Claude Code itself,** under the Commercial Terms. The program must be unmodified, with all its ways to sign in, and each user signs in to it with their own key or plan.
- **The plan's limits.** Use through the Agent SDK, `claude -p` and other programs [counts against the plan](https://support.claude.com/en/articles/15036540-use-the-claude-agent-sdk-with-your-claude-plan). A change to this was announced and then paused in June 2026, so it may come back.
- **The name.** A program can say in plain text that it runs Claude Code. The name and the logo cannot be part of its own.

So the way that fits best is to start the `claude` that the user installed and signed in to, and never to touch its sign-in. **Not clear:** whether the SDK, used by a free program with the user's plan, counts as running Claude Code or as routing requests through the plan. Ask Anthropic before giving such a program to others.

### OpenAI

From the page of the [app-server](https://learn.chatgpt.com/docs/app-server):

- It is offered for use in other products, with an API key or a ChatGPT sign-in that Codex handles itself.
- **A local or open-source program may go on using the app-server's sign-in,** though OpenAI recommends to move to [Sign in with ChatGPT](https://developers.openai.com/siwc). The sentence speaks of programs that exist already, so it does not clearly cover a new one. High Raven is both local and open source.
- **Commercial or hosted services** were never allowed to use that sign-in.
- A program names itself in `clientInfo.name`. One that is meant for companies should ask OpenAI to be added to a list.

The terms of the other agents were not read.

## Programs that do it

| Program | Systems | Agents | License |
|---|---|---|---|
| [T3 Code](https://github.com/pingdotgg/t3code) | macOS, Windows, Linux, web, iOS, Android | Claude, Codex, OpenCode, Grok, Antigravity, any with ACP | MIT |
| [Happy](https://github.com/slopus/happy) | iOS, Android, web, and a desktop app | Claude, Codex, Grok | MIT |
| Conductor ([a comparison](https://continuumcode.ai/guides/best-claude-code-gui/)) | macOS, iOS | Claude, Codex, Cursor, OpenCode | proprietary |
| Zed, an editor | not looked up | those with ACP | not looked up |

The vendors' own desktop apps do it for their own agent.

T3 Code is the nearest to the question, and the first to read before any work. Its [server](https://github.com/pingdotgg/t3code/blob/main/apps/server/package.json) depends on the Claude Agent SDK and has clients for the Codex app-server and for ACP. It uses the sign-in that each agent already has.

## What it would take

- **A view of the conversation.** Markdown that grows while it is written, code, differences between files, the output of tools, images, plans, tasks, subagents, and histories of many hours. This is the largest part.
- **A process that owns the sessions,** so that they go on when the window closes, and can be resumed after a crash or a restart. The collector runs all the time, but its rule is that a session is never broken by being watched. So this would be a process of its own.
- **What a session needs at its start:** the folder, a worktree, the model, the permissions, the account.
- **Security.** [Prompts, replies and tool output never leave the machine](design.md#security-and-privacy). To run a session from another computer or a phone ends that rule. It also lets each paired device run commands on the computer, while today it can only see the board and change marks and settings. Pairing, tokens and the [security review](security-review.md) would have to be done again for that.
- **Keeping up.** The agents change often, and a fault here would stop work, where today it costs a line on the board.

## If it is taken up

1. Read [the terms](#is-it-allowed) again, and ask Anthropic about the plan's sign-in.
2. Decide whether prompts and output may leave the machine. If not, a session can be run only from the computer that it is on.
3. Try [answering from the board](#answering-from-the-board) first. It is the smallest step, and gives the most of what the dashboard lacks.
4. Try ACP with Claude and Codex in a small program, and note what is missing beside their own interfaces.
