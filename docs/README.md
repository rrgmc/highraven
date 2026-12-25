# Documents

Start with the design, then the milestones. The rest is detail to read when working on that part.

| Document | What |
|---|---|
| [install.md](install.md) | installing, upgrading and removing it, the hooks, pairing more computers, a secondary for a laptop or a second home, moving to a new primary |
| [building.md](building.md) | building and testing it, the Android and iOS apps, making the installers, the pictures in the README |
| [design.md](design.md) | the decisions, the apps, several collectors, the UI, security, open questions |
| [milestones.md](milestones.md) | the order of work, and when each step is done |
| [ideas.md](ideas.md) | what could be built one day, and is not planned |
| [protocol.md](protocol.md) | events, session states and their rules, the collector's API and live stream, pairing and tokens |
| [watcher.md](watcher.md) | the hook, the spool, the watcher's queues, repositories, tokens, summaries, commands |
| [collector.md](collector.md) | storage, clocks, categories, feed, working time, digest, notification rules, GitHub and GitLab, discovery |
| [pills.md](pills.md) | the icons and short texts that I choose for agents, projects, machines and accounts |
| [claude-code.md](claude-code.md) | how Claude Code's hooks, transcript and `claude -p` behave |
| [platforms.md](platforms.md) | how Windows and macOS behave: processes, notifications, starting at logon, TLS |
| [other-agents.md](other-agents.md) | the plan for Codex, Gemini CLI, Antigravity, Cursor and Grok |
| [codex.md](codex.md) | how Codex's hooks behave, as seen |
| [antigravity.md](antigravity.md) | how Antigravity's hooks behave, as seen |
| [mobile.md](mobile.md) | the plan for the Android and iOS apps |
| [one-app.md](one-app.md) | The watcher and the collector as one app, and secondary collectors, as built |
| [running-sessions.md](running-sessions.md) | research: what it would take to run full sessions in High Raven, and whether it is allowed. Not planned |
| [flaky-tests.md](flaky-tests.md) | review of our tests against Qt's advice on flaky tests, what failed in CI, and what to do |
| [security-review.md](security-review.md) | source-code security review, findings, what became of each, and the decisions |

Where documents disagree, the design wins, and the other one is corrected. When a build shows something different from what is written, correct the document in the same change.
