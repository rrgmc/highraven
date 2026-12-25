# Running sessions in High Raven

Status: research, written 2026-12-25. **Not planned, and not to be built in the short term.** Nothing here was tried: it comes from the documentation, the terms and the source code of others, read on that day.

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

A smaller step, without running any session: a question or an approval is answered in High Raven, through the hook that already tells of it. Claude Code [lets a hook](https://code.claude.com/docs/en/hooks) allow or deny a request, and answer `AskUserQuestion`.

- **It breaks two rules of the hook.** Today it never writes to stdout, and it never holds a session up. Here it would have to wait for me: Claude Code gives a command hook 600 s by default, and then goes on without its answer.
- **To check:** whether the terminal shows its own dialog while the hook waits. If not, a question could not be answered in the terminal until the hook ends.
- **To keep in mind:** a wrong or forged answer would run a command. So it needs the same care as [below](#what-it-would-take).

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
