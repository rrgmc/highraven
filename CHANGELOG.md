# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

## [1.23.0] - 2027-01-01

### Added

- android, ios: sessions can be renamed in the phone apps too: **Rename…** and **Restore original title** in the menu of a session, and a small pencil beside such a title. The collector needs the same version.
- Sessions can be renamed, only inside High Raven: **Rename…** in the menu of a session. A small pencil marks such a title, and **Restore Original Title** brings the agent's own back. Two paired collectors both need this version, or they exchange no marks after a rename.
- **Open … on GitHub** (or GitLab) in the menu of a session and of a project's group opens the home page of the project.
- A session can be dropped on a details panel, which pins it there.

### Changed

- The page of a session in the Android and iOS apps begins as on the desktop: the title in bold, the
  state with since when and what it waits for in one line, and the pills of the project, the account,
  the agent and the machine. What a level or a switch such as Favorite does is now under "About".
- A pinned details panel says so in a colored bar at its top, with a button to unpin it.
- The values in all filters have the icons of their pills.
- A session can be dragged only where something takes it: with a details panel in the dashboard, or groups by category.

## [1.22.0] - 2027-01-01

### Changed

- In the session lists of the desktop, the percentage, the count of steps and the time left each line up from row to row. A row that lacks one of them has an empty place there. Where a list has no room for that, the numbers follow each other as before.
- In the lists of the Android and iOS apps, the time left is as short as on the desktop: "~34 min" in place of "~34 min left". It so fits beside the progress bar more often.
- With the project as a picture at the left, the lines below the picture now begin under it, at the left edge, on the phones and in a narrow list of the desktop. They have more room there.

### Fixed

- A session whose list of tasks changed after its last progress report no longer shows the same count twice, such as "1/5" in a badge and again beside the bar, in the desktop, Android and iOS apps.
- In the Android and iOS apps, a progress bar is as wide as the others also where its numbers go on the line below. It filled the row there, even with "Wide progress bars" off.

## [1.21.0] - 2027-01-01

### Added

- A pull request in a merge queue shows how long it may still take: "queue 2, ~8 min". On GitHub it is GitHub's own estimate. For a merge train of GitLab it goes by how long the last ones took. "Finishes soonest" counts this time too.
- A session that works on a list of tasks now shows in its row how long the rest may take, such as "~20–60 min", when its agent reported no time. It goes by how long your earlier lists took, and needs about 15 finished ones. The desktop, Android and iOS apps show it.
- Once a time left has run out, the row says by how much, such as "+5 min", in a color of its own. The tooltip and the details have it in words: "Overdue by 5 min".

### Changed

- The time left of CI now counts the whole run, with the jobs that have not started yet. It goes by how long earlier runs of the same repository took, so a release no longer looks almost done while its later jobs still wait. The collector learns this from the next runs that pass.
- A CI job that was never seen before no longer hides the time left of the others.
- The order "Finishes soonest" now goes by the time left that the row shows, with overdue sessions first. Before, it only went by the pace of a list's finished steps, which was mostly far too short.

### Fixed

- A session with a list of tasks or a progress report now shows the time left of its CI also when that runs for a tag, such as a release, or for a branch without a pull request. Before, only open pull requests counted. The desktop, Android and iOS apps show it.

## [1.20.0] - 2027-01-01

### Changed

- On the phones, the star of a favorite and the icons of the other switches and levels are after the title of a session, and no longer take a line of their own.
- Under a session's list of tasks, "Updated 2 h ago, confirmed 20 min ago" says when the agent last sent the same list again. So a long step no longer looks like a list that nobody keeps. The desktop and phone apps show it.

### Removed

- Dashboards that version 1.15 or earlier saved or exported are no longer converted. They open, but without their filters and groups by "Agent state" (up to version 1.14), so lists can show more sessions, and without the details beside a list (up to version 1.15). To keep these, open each such dashboard with version 1.19, change something in it, and export it again if you need the file.

### Fixed

- A list of tasks no longer stays marked "out of date?" after the agent sent the same list again since its context was compacted.

## [1.19.0] - 2026-12-31

### Added

- Android app: **Collectors > Text size** sets a text size for High Raven alone, so that more fits on the screen when the system's text is large. By default the app follows the system's size, as before.
- iPhone and iPad app: **Collectors > Text size** sets a text size for High Raven alone, so that more fits on the screen when the system's text is large. By default the app follows the system's size, as before.
- On Android and iOS, the lists of sessions and the **Session counts** can show the icons of their groups: **Show the icons of the groups**, under **View** in the settings of a view.
- A session with no list of tasks and no progress report shows how far its CI is: a bar with a piece for each job, which fills up while the job runs, and how many jobs are done. It is in the desktop app and in the Android and iOS apps, for GitHub and GitLab, and also for the checks of a tag. With more than 12 jobs, GitLab has a piece for each stage and GitHub one whole bar.

### Changed

- On Android and iOS, a session that stopped before its list was done has a gray bar with its count and the time left of its checks, as on the desktop, in layouts that show the progress without text.
- The Computers panel shows the CPU and memory use of each computer as charts of the last hour. **Show as > Bars** in the panel's settings brings back the bars with only the newest reading. The collector must be updated too for the charts to be filled right after the window connects.

### Fixed

- The time left of a session no longer goes away just before it ends. It says "<1 min" in the last minute, and "overdue" when the checks of a pull request or the work that the session reported take longer than expected, on the computer and on the phones. For the checks, the collector has to be updated too.
- On Android, the heading of a group by attention has the icon of its level, as on iOS and the desktop.

## [1.18.0] - 2026-12-31

### Added

- Android and iOS: a session layout can show the project beside the title, with **Project's place** under **Pills**: as a picture at the left of each session, or by name right after the title.
- Android and iOS: a session layout with a colored circle for the status can have the title beside it, with **Title** under **Status and title**, so that more sessions fit on the screen.

### Changed

- In Claude Code, the reports of `/highraven-progress every 10 minutes` and `/highraven-summary every 10 minutes` no longer show in the chat. They also come while Claude works, and none comes while nothing happens. For this, choose **Update Hooks** in the collector's settings, and start a new session.

## [1.17.0] - 2026-12-30

### Added

- A finished session now says when its work landed without a pull request: "v1.4.0 passed" once all checks of the tag that it pushed last have passed, and "pushed to main" after a push to the default branch. A passed tag also notifies. You can turn that off, and turn on notifications for pushes, in the settings of the collector's app, under **Tags and pushes**.
- A session layout can show the project beside the title, with **Project's place** under **Pills**: as a picture at the left of each session, or by name right after the title. It stays with the other pills until you choose one of them.

### Changed

- The badge **New** goes away by itself after a minute, on the computer and on the phones. Choose another time, or never, in **Collector Settings > Time Limits**.
- On macOS a click on the Dock icon and Cmd+Tab go to the desktop that the main window is on, as for other apps. The icon in the menu bar, the hotkey and notifications still bring the window to the desktop you are on.
- Android and iOS: a session that needs you stands out as on the desktop, with a solid amber badge, a pale amber row and a solid count in the heading of its group. **Session layouts > Color sessions that need you** turns off the bar and the background.
- A session that needs you stands out more in the session lists: its status is a solid amber badge, its row has a pale amber background, and the count in the heading of its group is solid too. A guess, "May need you", stays as it was. **Settings > Appearance > Color sessions that need you** turns off the bar and the background.

### Fixed

- `/highraven-progress` and `/highraven-summary` no longer make Claude's desktop app hide the session's list of tasks while its subagents work. Write the commands again for it, with **Update Hooks** in **Coding Agents** or `highraven-collector skill`.

## [1.16.0] - 2026-12-30

### Added

- **Activity** tells what your sessions asked, which steps they finished, and their pull requests and tags. The collector has to be updated too.
- **The quick filters** in the toolbar have their names on macOS too, where there is room.
- **About High Raven** has a link to the website.

### Changed

- **New lists of sessions** start with "Needs input first", "Favorites first" and "Muted and on hold last" on, and without the ended sessions. Lists that you have stay as they are.
- **The timeline** of a session is one list of what happened: questions and how long they waited, failures, finished steps, summaries, pull requests and tags. It no longer repeats "Working" and "Background", and there are no turns to open.
- **Activity** leaves out plain changes of state, such as "Background" and "Waiting".
- **Projects** show as pills in Activity, Notifications and Hours, and so do machines and accounts where you show them.
- **Notifications** say how long ago they came, for the first 6 hours.
- **Hide** is only in the menu of a session in the lists, no longer in its details. A hidden session has **Unhide** there.
- **The progress** in the first line of a session becomes a small ring beside a long title, and no longer moves to a second line. A title that is still too long is cut.
- **The preview** in the settings of a session list and of Session counts always shows.
- **The dashboard's filter** is a colored line in the settings of a panel, with a switch that turns it off for that panel.
- **Dashboard tabs** have thin lines between them.
- **Usage** is the first button of the toolbar's second part, and no longer in the View menu.
- **Quit Collector** is the new name of Stop Collector. It is only in the menu of the collector's icon.
- **Android and iOS:** every other session is shaded at first.
- **Android:** the entries in the menu of a session have icons, and an arrow where more choices follow.

### Removed

- **The details beside a list** are gone, as the panel Session details does it better. A dashboard that had them gets that panel.
- **Settings > Appearance** no longer has Session Layouts and Customize Pills. Both are in the toolbar and in the View menu.
- **Android:** the button "Attention…" is no longer on a session's page. The page's ⋮ menu has it.
- **The menu of the collector button** no longer has Name Accounts, Customize Pills and Pause Updates, which are in the toolbar and in the View menu.

### Fixed

- **Open in the Built-in Browser** can sign in with any Google account. Google's sign-in pages no longer refuse it with "This browser or app may not be secure". On macOS, choose "Try another way" when Google asks for a passkey.

## [1.15.0] - 2026-12-29

### Added

- A filter for the sessions that are active now: a turn or a subagent runs, or a task in the background was heard of in the last 10 minutes. It is a button in the toolbar, and "Right now" in the filters of panels, dashboards and the phone apps.
- The settings of the **Session counts** panel show a preview below **Show as**. It follows the groups, the view and the centering as you choose them.
- A click on a box in the **Session counts** panel makes its sessions flash for a moment in the session lists.
- A button beside **Layout**, while you edit a dashboard, shows or hides the title bars that are hidden outside of editing. High Raven remembers your choice. With them hidden, rest the mouse at the top edge of a panel to drag it.
- `/highraven-progress` says which test run or build goes on, and how far it is when its output has a count, such as "desktop tests 120/250". At an interval, a session also reports when a long one starts and ends.
- A new panel, **Session counts**, shows how many sessions each group has, as colored boxes. It has the filter and the groups of a session list, and four views: large boxes, compact lines, cards and a table. The text in the boxes can be centered.
- A panel can use the filter of another panel on its dashboard, and follow its changes. Choose it under **Filter** in **Edit Panel…**. The panel's own filter is kept, and is used again when you delete the other panel.
- The settings of a panel show the dashboard's filter, and whether it counts there.
- A session that finished with all its pull requests merged has a "merged" badge beside its title. So it can be told from one that finished only for now. The Android and iOS apps have it beside the status.
- The phone and tablet apps have a view of the **Account usage**: how much of each account's plan is used, and when each limit starts again. It has the settings of the desktop's panel.
- The phone and tablet apps have a view of the **Session counts**: how many sessions each group has, as colored boxes. It has the desktop's four looks. A tap on a box shows its sessions.
- The details of a session in the phone and tablet apps list its subagents: what each does, its type, its effort and how long it works. They also say how hard the model thinks, and until when the cache of the context stays warm.
- The phone and tablet apps say when a token of the collector for GitHub or GitLab does not work, so that pull requests and checks are out of date.
- A session list can put the sessions that are muted or on hold after all others, also after ended ones: **Muted and on hold last**, below **Favorites first** in its settings, on the desktop and in the phone apps. One on hold goes back to its usual place when it asks something new.
- A session that waits for a permission to use a tool says **Needs approval**, with a padlock, in place of "Needs you". So do its notifications. Your settings for notifications count as before.
- The filters have **Needs approval** too, right after "Needs you": show only the approvals, or leave them out.
- Every panel can have a background color of its own, under **Background** in **Edit Panel…**. **Window** gives it the window color of the settings, and follows it.
- The progress can go without its text: **Without text** in a session layout leaves the bar, the count or the percentage, and the time left. The summary of the session shows again. On the phones it is the choice **Progress > On its own line, without text**.
- **Progress > Bar and numbers in the first line** in a session layout puts them in a column at the right of the first line, in a wide list of the desktop. The text has a line under the title, or none with **Without text**, so that a session needs no second line. A narrow list has all of it on one line.
- **Wide progress bars** in a session layout makes the bars of a list longer, all with the same width. On the desktop and the phones. On the desktop no bar is wider than 400 pixels.
- The panel **Session details** can be pinned to its session, with the pin in its header or **Pin This Session** in its menu. It then keeps the session until you unpin it, also after a restart. A second panel can follow the selection beside it.
- A finished session with a pull request that only has to be merged has a "ready to merge" badge beside its title, a minute after it stopped. The Android and iOS apps have it beside the status.
- The colored bar at the left of sessions that need you can be turned off, for all lists: **File > Settings… > Appearance > Colored bar on sessions that need you**. The phone apps have the same switch at the top of **Session layouts**. The colors of groups stay.
- **Same height for all sessions**, a choice of each session layout, makes every session in a list as high as the highest one. The lines of branches do not count, so a session with many of them can still be higher.
- The **Session counts** panel can show the icons of its groups: **Show the icons of the groups** in its settings. A group without an icon has only its name.
- A panel can hide its title bar, from its menu or in **Edit Panel…**. It comes back while the mouse rests at the top edge of the panel, while you edit the layout, and in a maximized panel.
- **Hide Title Bars**, in the toolbar and in the **View** menu, hides the title bars of all panels at once, and shows them again.

### Changed

- The filters "Agent state" and "Work status" are now one, "Status", and so are the groups of those names, on the desktop and the phones. In Activity, Notifications and Hours the filter goes by the status that a session had at that time.
- A session layout has one choice for the status in place of two: a label, a colored circle, or, on the desktop, a circle and a label.
- A session that stopped before its list of tasks was done, such as one that follows CI in the background, has the time left of the checks of its pull request beside its gray bar, such as ">28 min". This is in the session layouts that show the progress as **Bar and numbers in the first line**.
- A session with neither a list of tasks nor a progress report has the time left of the checks of its pull request in the column of the progress, such as ">28 min", where the row has room for it. This is in the session layouts that show the progress as **Bar and numbers in the first line**.
- The phone and iPad apps: the details of a session show a bar over its tasks when there is no report of `/highraven-progress`, as the desktop app does.
- **Show groups**, in the settings of a session list, shows its three choices side by side in place of a menu.
- The status of a session now says only what the session is doing: Needs you, Failed, Working, Background, Waiting, Finished, Idle, Set aside or Ended. How its pull request stands is on the pull request's own label. "PR blocked", "Ready to merge", "Draft PR", "PR has no checks", "Not landed", "Merged" and "Ready to archive" are no longer statuses, and the second badge beside the status is gone. Notifications stay as they were.
- A turn that ended without a question now reads "Finished", in green. "Idle" is only for a session with no prompt yet. Filters and groups tell the two apart.
- Filters by a status that is gone no longer apply. The left number on the Dock icon, when it is on, counts the finished sessions unless you chose another filter.
- Ongoing now only keeps a session on the board, as there is no status "Merged" any more that it could take away.
- The apps and the collector have to be updated together.
- Projects show their short names, such as "shop" for "example/shop", in pills, group headings, counts, filters and menus. The full name is in the tooltip, and on the page of a pill in the phone apps. To see it in a pill, write it as the short text in **Customize Pills…**, which now takes up to 64 characters.
- The heading of a project's group shows the short text that you chose for the project's pill.
- The boxes of the **Session counts** stay in one line for as long as about 8 letters of each name show. Longer names are cut, and the tooltip has them in full.
- "Ready to merge" and "All merged" now notify 15 seconds after the pull request got there, not a minute. **When the answer can wait** in the collector's settings is only for questions now.
- The status in the picture of a notification is smaller, so that it hides less of the project's icon, on computers and on phones.
- A draft pull request with a conflict no longer makes its session "PR blocked", and notifies of nothing. The pull request still has its "conflict" label. A failed check or requested changes on a draft still block it.
- A panel with a name shows it in place of its type, with the icon and the color of the type. The tooltip still says the type.
- The progress bars in the column of a session list no longer cut the titles. They get shorter first, and a session whose title still has no room has its bar on the next line. With **Same height for all sessions**, all bars go to the next line together. A session without a bar uses the empty column for its title.
- The details of a session show the bar of its tasks as the list does, also without a report of `/highraven-progress`.
- The title in a session layout has two places in place of three: beside the status, or on its own line. The first line is no longer empty at the left. With a circle and a label, the circle stays before the title and the label is above it.
- While a session waits for something that nobody knows the end of, such as a review, its time left reads "∞ + 45 min": the wait, then the work that follows. This is in the desktop, Android and iOS apps.
- The reports of `/highraven-progress` and `/highraven-summary` at an interval pause while the work can only wait for such a thing. They go on when the session has work to do again, and no longer at any answer, such as "I will let you know". Press **Update Hooks** in **Coding Agents** to get the new commands, for new sessions.
- With **Same height for all sessions**, the line of a question makes only its own session higher, and leaves no empty line in the others.

### Fixed

- On the phone, with large text, the time left of a session's progress is no longer split between two lines beside the bar: where it does not fit there, it goes below the bar.
- A Claude Code session that published an artifact no longer shows "Background" after every turn. Its questions show as "Needs input" at once, and not only after 20 minutes.
- A Claude Code session of the desktop app shows the app's short title soon after its first prompt. Until now it showed the prompt itself, cut to 80 characters, until the second prompt.
- Filters and groups by "Agent state" that version 1.14 or earlier saved apply again, as "Status": in the dashboards, for the number on the Dock icon, and in the views of the Android and iOS apps. Without this they let in every session, and the Dock icon counted them all. A filter that you have chosen again since then stays as it is.
- Session layouts that version 1.14 or earlier saved keep the colored circle beside the status label. If you have chosen "Label" for such a layout since then, choose it once more.
- The wide preview of a session layout shows the progress in its column at the right, as a wide list does.

## [1.14.0] - 2026-12-28

### Added

- **Favorites first**, a new switch in the settings of a session list, puts your favorites before the other sessions. With **Needs input first** on, they come right after the sessions that need input. The Android and iOS apps have it too.
- **Open in High Raven** in Claude's desktop app: a right click in a conversation opens the dashboard with that session selected. Press **Update Hooks** in **Coding Agents** to get it, for new sessions.
- An approval of Claude Code or Codex says what it is for, such as "Run git push?" or "Edit main.cpp?", in the lists, the notifications and the phone apps. Only the names of programs, files and web sites leave the computer, never the whole command.
- **Fold Summaries**, a new button in the toolbar and in the **View** menu, hides the summaries in every session list, and shows them again.
- A session list can show each group of its first level in a tab, with the name, the counts and the color of the group on the tab. The other levels stay as headings in it. Choose **Each in a tab** at **Show groups** in **Edit Panel…**, under **View**.
- The notifications of a computer have sounds that I can choose: **Sounds**, under **Notifications** in **File > Settings…**, has one for questions, one for failed turns and stuck sessions, and one for everything else. **Try** shows an example. On macOS notifications were always silent before.
- A tab in a dashboard can show how many sessions its session list has: **Show Session Count** in the menu of the tab.
- The details of a session say "unpushed commits" beside a pull request when the session has commits for it that are not pushed yet. Its checks are of an older commit then. The apps for phones and tablets say it too.

### Changed

- In the details of a session, the bar of the progress and the bar of its steps are higher and further apart. Steps that are done are green there, as in the checklist, so the two bars no longer look like one.
- **Show the groups side by side** in **Edit Panel…** is now a choice of three, **Show groups**. A list that had its groups side by side shows them one under the other again: choose **Side by side** there once more.
- On Windows, only the notifications of questions, failed turns and stuck sessions make a sound at first, no longer all of them.
- On Android and iOS, the page of a session has its two progress bars higher and further apart too, with the steps that are done in green.
- The line that sums up all pull requests of a session has an icon of its own, two lines that join into an arrow, in the desktop, Android and iOS apps. It had the icon of a branch, so the branches below it looked like more pull requests.
- The toolbar always has the button that clears all quick filters, with an icon of its own. Before, it was a cross that showed only while a filter was chosen.
- The bar of a pull request's checks moves while one of them runs, as the bar of a session's progress does. **Animate sessions at work** in the settings turns off both.
- A session's repositories whose checks run are above the others, in the list, the details and the apps for phones and tablets.
- The title of every session is bold again, in the desktop app and on phones, so that it is easy to find in compact layouts. A session with news that you have not seen has a blue "New" badge after its title.

### Fixed

- When a session's progress reports or summaries at an interval go on after they paused for a question, its details say again when the next one is due. Before, they said nothing until it came, which a long turn can hold back for a long time.
- Titles, questions and summaries no longer keep hidden characters, such as those that turn the order of a text around. With them a text could read differently from what it holds.
- **One click shows the details beside the list** now works in a dashboard whose **Session details** panel is out of sight, such as in a tab at the back. Before, a click then showed the details nowhere.
- GitLab jobs that wait behind a manual job no longer count as queued once the rest of the pipeline is done. They count as skipped, so the checks reach 100%.
- The pills of a session stay at the right in a narrow list too, when the layout has them there. Below a width of 600 pixels they went to the left.

## [1.13.0] - 2026-12-28

### Added

- The Android and iOS apps can sum up all pull requests of a session in one line too: choose "Summary in one line" under "Pull requests" in a session layout. Where the line has no room for all of it, problems stay before drafts and merged ones.
- A session list sorted by work status or by what finishes soonest has a second order, such as the oldest start first. It is beside "Sort by", on the desktop and in the phone apps.
- A session list sorted by work status can put the finished sessions (merged, idle or ended) first or last.
- A panel **Session details** can leave out the timeline, or keep it under the other sections when there is room beside them. Both are in **Edit Panel…**.
- A session layout can sum up all pull requests of a session in one line: how many are open, have a problem or are merged, and one bar with a percentage for the checks of all. Choose "Summary in one line" under "Pull requests".
- **Animate sessions at work**, in **Settings > Appearance**, turns off the fading dots and the moving bars.

### Changed

- The bar of a pull request's checks shows when CI is done: checks that passed are blue while others still run or wait, and green once all have ended. So are the bars of tags and branches, on the desktop and in the phone apps.
- A project that nobody worked on for 14 days, and whose sessions are all hidden, is no longer in the filters and in **Customize Pills…**, where a search still finds it. One with an icon or a short text of its own stays. On Android and iOS the filters do the same.
- The progress that a session reported goes away sooner once you ask the session something else. A report of 100% leaves the details at once, as it already did in the lists. Any other goes three intervals after it, such as 30 minutes for `/highraven-progress every 10 minutes`, or after an hour when it names no interval.
- Reports of `/highraven-progress` and `/highraven-summary` at an interval pause while a question of the session waits for you in Claude Code's desktop app, so that they do not take it out of the chat again and again. They go on once you answered. It does so once what High Raven installed for the agent is up to date: where the list of coding agents says "out of date", install it again.
- The layout Compact of the Android and iOS apps shows the pull requests of a session in one line, with one bar for all their checks, and no longer only one with a problem. A Compact that you changed stays as it is.
- The line of a session shows its progress report and its list of tasks together in two more cases, where one hid the other. After a prompt of yours, a report at an interval stays while the next one is about to come. After the context was compacted, the list stays beside the report, with its count and its pieces grayed. On the desktop, Android and iOS.
- When the steps of a session may end, and the order **Finishes soonest**, now go by the time that the session worked. The time between two turns, or while it waited for your answer, no longer makes its steps look slow.
- A session of the Claude app that is done and shows the "Archive session" button now has the status "Ready to archive", in place of "Needs input". It is not counted as one that needs you, and sends no notification for it.
- A click on a notification stays in the dashboard that you see. It selects the session in a list there, or in a dashboard with a window of its own. When none of these lists has the session, its details window opens, and no other tab comes to the front. The same goes for the list under the bell.
- A double click in the panels **Activity** and **Notifications** selects the session in a list in the same way. Until now it always opened the details window.
- The session layout **Full**, which every session list has at first, looks different: the title is on a line of its own, after a colored circle for the agent's state, and the project, account, agent and machine are at the left, after the status. To have it as before, edit it in **View > Session Layouts…**. Layouts that you changed or made stay as they are.
- The percentage and the time left of a session's progress stand out, in the desktop app and on phones: they are semibold in the list, and large numbers in the details.
- The time left of a session no longer counts a wait that nobody knows the end of, such as one for a review. It is only of the work that follows, stands still during the wait, and says what it waits for: "~45 min after !123 merges". `/highraven-progress` also asks for a better estimate: from how long the same kind of step took before, worked out anew for each report, with a wait that can be looked up, such as a merge queue, counted by how long it usually takes. This needs what High Raven installed for the agent to be up to date: where the list of coding agents says "out of date", install it again.
- `/highraven-progress` also says what comes after the current step when the time left covers much more than that step, such as "Accounts page, then 6 more pages". It does so once what High Raven installed for the agent is up to date: where the list of coding agents says "out of date", install it again.
- The layout Compact shows the pull requests of a session in one line, with one bar for all their checks, and no longer has lines for the branches. A Compact that you changed stays as it is.
- The window needs far less of the processor while sessions work. The fading dots and the moving bars, in the lists and in the details, now move once and then rest for five seconds.
- Pages in the built-in browser are unloaded sooner: one stays loaded, and only until no page was looked at for a minute. Both numbers start anew, in **Settings > Opening Sessions > More options**.
- The Android and iOS apps open on the view that showed last, also after they were closed or not used for a while. Until now they went back to the first view after 10 minutes. The way back from a notification leads to that view too.
- The dashboard of the first start, and each one that **New Standard Dashboard** makes, has a tab **Session details** on the right, before Activity and Hours. It shows the session that you select in the list. Dashboards that you have already stay as they are.
- The summary of a session can have a few short lines and bullets, in place of one long paragraph. The details show them as they are, and the lists keep one line. `/highraven-summary` writes them once what High Raven installed for the agent is up to date: where the list of coding agents says "out of date", install it again.

### Fixed

- A report of `/highraven-progress` or `/highraven-summary` no longer makes a question of the session go away. In Claude Code's desktop app the box with the question comes back after the report, and High Raven goes on showing that the session waits for your answer. The box comes back once what High Raven installed for the agent is up to date: where the list of coding agents says "out of date", install it again.
- The bell in a session's line no longer goes missing when a notification is sent while High Raven loads its sessions, such as right after it connects.
- The details of a session no longer show two counts that contradict each other, such as "Progress: 5 of 5 done" above "Tasks: 5 of 10 done". A reported count that differs from the list of tasks is only in the note below, and the heading of a list that may be old says "out of date?". On the desktop, Android and iOS.
- `/highraven-progress` counts only the steps of the session's own list of tasks, and no longer branches or pull requests. Run the agent setup again on each computer to get it.
- The list of tasks of a session that was closed and opened again no longer stays on the board, half done, after the session went on or finished its work.
- With the groups side by side, a column no longer moves when one of its sessions needs input. Columns of projects, machines, accounts and agents stay in the order of their names, after the pinned ones.
- A session in a folder whose `.git` was deleted no longer keeps the old repository's name as its project. It gets the folder's name within 10 minutes, the next time that the session does something.
- Canceled GitLab jobs no longer show as failed checks while their pipeline goes on without them, such
  as one that waits for a manual job. They are red only when the pipeline failed or was canceled.
- On the desktop, a notification no longer disappears right after it shows when the windows hear of its session a moment later than of the notification.
- On macOS, the arrow beside "Open in Claude" in the session details is no longer cut off at the edge of the button, and the part that opens the menu is wider.
- The checks of a pull request no longer say "<1 min" for as long as a check runs past its usual time. They then show no time left, since nobody knows it.

### Security

- A second security review looked at what was added since the first one: the phone apps, the pages of sessions and the newer parts of the collector. It found no serious fault, and all 16 findings are fixed ([the list](https://github.com/rrgmc/highraven/blob/master/docs/security-review.md#the-second-review)). The points below are the ones that you may notice.
- Phones and tablets can no longer get the tokens for GitHub and GitLab. Their apps never used them. If you lost a paired phone earlier, revoke those tokens at GitHub and GitLab.
- A phone or tablet that you remove from **Paired machines…** deletes its copy of the sessions, and what it shows of them, the next time that it connects.
- On Windows, an icon from a cloned project, or a command that names a folder on a server, can no longer make High Raven sign in to that server.
- A file that you download from a session's page is marked as one from the internet, so macOS and Windows check it before it runs.
- The built-in browser shows a web address with foreign letters in its encoded form, so that it cannot pass for another one. The window for signing in always shows the end of the site's name.
- More passwords are hidden in titles and questions, such as those in quotes with spaces in them.

## [1.12.0] - 2026-12-28

### Changed

- Many pull requests in the same state share one pill in a session's row, such as "9 merged".
- The session details give each pull request a line of its own, with its title. A button shows the older ones.
- In a narrow window or panel, the timeline of the session details scrolls with the rest.
- The settings of High Raven and of the collector are simpler: a list of pages at the left, settings that belong together in one place, and what few people change under **More options**, which says how many of them you changed. The collector's pages say whether they are for this computer or for all of them.
- Some settings are now one choice: what keeps High Raven in the menu bar or the notification area, the notifications of blocked and of merged pull requests and of sessions that need input, and how often summaries and progress are written. An interval of its own for progress no longer counts.
- The machines whose sessions show notifications on a computer are chosen from a list, not typed.
- The settings of High Raven lead to the session layouts, the pills, and what the collector tells you of.
- The timeline of a session has a line where you last looked: all above it is new. It replaces the box **Since you last looked** in the details, on the desktop, Android and iOS.

### Removed

- The collector's settings no longer have how often tool calls are sent, how many prompts a summary reads, and how often an account's usage is read. They stay in the collector's `config.json`.

### Fixed

- The percentage of `/highraven-progress` goes by the time that the work took and the time left, so it no longer stands still through a long last step. Run the agent setup again on each computer to get it.
- The percentage that a session reports of its own, such as "~70%", shows again when the session also has a list of tasks. It has a bar, with a thin piece for each task under it. On the desktop, Android and iOS.
- A progress report without a list of tasks has one whole bar, and no pieces.

## [1.11.0] - 2026-12-27

### Added

- When a session gives no time left of its own, its progress shows the time that the checks of its pull request still need, as the least: ">28 min". On the desktop, Android and iOS.
- A new panel, **Computers**, shows how much of its processor and memory each computer uses. A computer that stopped telling is dimmed, with the age of its last numbers.
- A switch in the watcher's settings, **Send the CPU and memory use of this computer**, on at first. The two percentages go to the collector every 30 seconds, which keeps only the last ones.
- **Favorite sessions:** mark a session with **Favorite**, in its menu or its details, on the desktop and on both phone apps. A small star shows beside its title. A favorite stays on the board until you hide it or turn it off, and every computer and phone shows the same. It changes no notification, no count and no status.
- The toolbar has a new quick filter, **Marked as**, which shows only your favorites or leaves them out. The filters of panels and dashboards, and the views on phones, can do the same.
- A session list can show its groups side by side, each in a column that scrolls by itself: **Show the groups side by side** in **Edit Panel…**, under **View**. Any first level of the groups makes the columns, such as the state or the category. A session can be dragged to the column of another category, and a column that is collapsed becomes a narrow strip.
- The details of a session begin with what happened since you last looked: finished steps, pull requests, questions and the newest summary.
- Summaries and progress reports at an interval say when the next one is due and when they end.
- While `/highraven-progress` runs at an interval, Claude Code also reports at milestones, in the middle of a long turn too.

### Changed

- The progress of a session shows a piece for each step, and one line has both its list of tasks and what it reported. The context size is a small pie with its percentage. On the desktop, Android and iOS.
- `/highraven-progress` replies with one short line, without a list of the steps. Run the agent setup again on each computer to get it.
- A session layout has 15 choices in place of 22, all on one page with the preview beside them. Choices that belong together are one now: the title and the place of the state, the branches and how many show, and the pull requests and their checks.
- The highlight of the last active session, the space between sessions and the shade of every other one are now one setting for all lists, in **File > Settings… > Session Lists**. On a phone or tablet it is at the top of **Session layouts**.
- The pill of a project, account, agent or machine is always left out when the list is grouped by it, because the heading already says it.
- Layouts of your own that used a choice that changed show that part as in the layout Full. Look at them once, and choose again.

### Removed

- Session layouts can no longer hide the state or the status of a session, show its progress as one whole bar, or show its context size as a number of tokens. The tooltip still has the tokens.

### Fixed

- On macOS, the collector starts again after an upgrade also when the system refuses the new version at first. The installer now looks whether it runs. Until now it could stay stopped until the next sign-in.
- `/highraven-progress` gives a rough time left again whenever work is left. Run the agent setup again on each computer to get it.
- The account usage shows again when a limit of Claude Code starts again, also when that is in the next year.

## [1.10.0] - 2026-12-27

### Added

- The menu bar of High Raven has the menu **Collector**, with what the menu of the collector's icon has: connect to a collector, pair a machine, open its settings, pause tracking, and stop it.
- **Customize Pills** is now a button of the toolbar, and in the **View** menu.
- A session list can show the icon of each project, machine, account or agent in the headings of its groups: **Edit Panel…**, **View**, **Show the icons of the groups**.
- The list of notifications shows the picture that each notification had: the project's icon with the status at its corner.

### Changed

- A progress report goes away an hour after it went out of date, from the session's line and from its details, in the desktop app and on phones. Before, the report of `/highraven-progress` stayed for good once you had asked the session something else.
- The tooltips of the toolbar's buttons are now their plain names, such as "Session Layouts".
- The percentage of a progress report is now the session's own figure, such as "~77%", also when the session sends a count of its steps. Before, a session halfway through a long step stood still at the count, such as 50% for 3 of 6. Without a figure of its own, the checklist counts, and then the count.
- A session's row puts what CI runs now, such as a release, before its other pull requests and tags. The phone apps do the same.

## [1.9.0] - 2026-12-26

### Added

- **Help > Changelog…** in the desktop app shows what changed in each version, and marks the one you have.
- The details of a session list its subagents: those that run and those that ended in the last minutes, with their type, effort and how long they worked. For Claude Code also what each was started for, and which one started it.
- The details and the tooltip of the context size say with which effort Claude Code's model works, and until when the prompt cache is warm, or how many tokens the next prompt writes again.
- A small plugin for Claude Code, installed with the hooks: when you approve something, the dashboards show within a second that the session works again. It counts for new sessions, with Claude Code 2.1.333 or newer.
- Android: the title of a session is bold when something is new since you last looked: it needs you, failed or finished a turn. TalkBack and the page of the session say so in words. Opening the session on any device makes the title plain again. The titles of all other sessions are lighter than before.
- The title of a session is bold in the session lists when something is new since you last looked: it needs you, failed or finished a turn. The tooltip and the details say so in words. Opening the session on any device, or selecting it for a second with its details beside the list or in the panel **Session details**, makes the title plain again. The titles of all other sessions are no longer semi-bold.
- On iPhone and iPad, the title of a session is bold in the session lists when something is new since you last looked: it needs you, failed or finished a turn. VoiceOver says so too, and the details of the session say since when. Opening the session on any device makes the title plain again. The titles of all other sessions are no longer semi-bold.
- A session that I select in Claude's desktop app, after its turn ended or it asked me something, counts as seen. The watcher learns that from the app's own files on this computer. Only that the session was seen leaves the computer, and not when.
- **Customize Pills…** can take an icon from an image file, such as a project's logo. **Find in Folder…** looks for one in a folder, and lists the images that look like its icon. Every computer shows the image, in the pills and in the notifications. The phone apps show it in the pills too, but it can only be chosen on a computer.
- A panel **Session details** for the dashboards. One click on a session in any session list of the same dashboard shows its details in the panel, and with no session selected the panel is empty. **Edit Panel...** can link it to one list.
- A session layout that has the title on a line of its own can show the agent state on that line, before the title: choose **Before the title** under **Place of the state**. The work status stays on the line above.

### Changed

- A session that only waits for a command in the background shows "Idle" after 45 minutes of silence, no longer after 20, as such work is often still running then. The same time counts before a session with silent subagents is "Possibly stuck". A time that you have set yourself stays: it is in the settings of the collector, **One that works in the background, after**.
- The desktop app's notice of a new version shows what changed in every version since yours, not only in the newest, and no longer hides it behind a button.
- A turn of Claude Code that you stop shows as finished at once, no longer after some seconds. For this, install the hooks again in the window **Coding Agents**, which opens by itself. Claude Code has to be version 2.1.332 or newer.
- **Install Hooks** and `install` put in everything at once: the hooks, the commands such as `/highraven-summary`, the plugin for Claude Code and the task list of Codex. The boxes in **Coding Agents** and the option `--task-list` are gone. Where a part is missing, the hooks show as out of date once.
- Notifications now lead with the project, on every computer and on the phones. Its name is the title, and its icon is beside the text, with the status as a small badge. A project without an icon of its own shows its initials, always in the same color. The computer's name is left out, and so is the row of pills on Windows. What ntfy sends leads with the project too, without a picture.
- A session list whose layout has the agent state as a circle and the work status as a label now always shows the work status, also when it says the same as the state, such as "Idle" or "Working". This includes the built-in layout **Calm**. With both as symbols, there is still one circle where they say the same. The Android and iOS apps follow the same rule.
- In the settings of a session list, **Edit...** beside **Layout** opens the dialog of the chosen layout at once, no longer the window **Session Layouts**. That window is still in the toolbar, in the menu **View**, and in the panel's menu.

### Fixed

- A Claude Code session whose commands fail one after the other no longer shows "Possibly stuck", and an approved command that fails ends "Needs input".
- A session that reports its summary or progress at an interval no longer notifies again of a question that is still open. The first notification stays until you answer. A new question still notifies.

## [1.8.0] - 2026-12-26

### Changed

- In a session layout, the choice "When the sessions differ" of the project, agent and machine is now "Unless grouped by it". The pill shows unless the list is grouped by it, also when all sessions have the same one. This applies to the desktop, Android and iOS apps, and to the built-in layouts too.
- In a session layout, "Always" now shows a pill also in a list that is grouped by it. Before, no choice did.
- In the session lists of the desktop app, the branches of a repository that have no pull request, tag or checks to show share one line, such as "highraven · 6 branches, not pushed". Its tooltip names them, and the details still have a line for each.
- The repositories of a session are in the order of their importance, in the list, in the details and on phones and tablets: first those that it works in, with the one that it changed last at the top, then those with an open pull request, then the rest.
- The list leaves out a repository that the session only looked at while it changed another, unless it has an open pull request. The details still have it, with a faded name, as all that the session is not busy with.

### Removed

- High Raven no longer works together with versions before 1.7.0, on computers and phones, and does not take over their data. Install 1.7.0 or newer on every device, and start it once, before this version.
- `highraven-collector renew` is gone. Only the upgrade from a version before 0.6.0 needed it.
- On phones and tablets, a view that hid the ended sessions with the old switch, and was not changed since, shows them again. Leave them out in its filter.

## [1.7.0] - 2026-12-25

### Added

- `$highraven-summary` and `$highraven-progress` work in Codex, for one report each time you type them. Codex takes them with a `$` in place of the `/`. To add them, open **Coding Agents** in the collector's settings, pick Codex, tick the box for the commands and press **Update Hooks**.
- `/highraven-summary` and `/highraven-progress` work in Antigravity too, for one report each time you type them. To add them, open **Coding Agents** in the collector's settings, pick Antigravity, tick the box for the commands and press **Update Hooks**.
- `/highraven-open`, typed in a session of Claude Code or Antigravity, opens the High Raven window with that session selected. In Codex it is `$highraven-open`. To add it, open **Coding Agents** in the collector's settings and press **Update Hooks**.
- `highraven-collector open` does the same from a session's shell, or for any session with `--session <id>`.
- **File > Settings…** has a **Window color**, for the title bar (macOS and Windows 11), the menu bar on Windows and Linux, the toolbar, the row of the dashboards' tabs and the gaps between the panels.
- The built-in session layouts can be changed, on the desktop, Android and iOS. **Reset…** puts one back as it came.
- A session layout can have its pills at the left, on the desktop. With the title on a line of its own, they start at one place in all rows.
- **Accounts**, **Usage** and **Fold Branches** are also in the **View** menu.

### Changed

- In a session layout, the account's choice "When the sessions differ" is now "With more than one account". The pill shows whenever the collector knows several accounts, also while the sessions of the list all have the same one. This applies to the desktop, Android and iOS apps.
- On macOS the blue number on the Dock icon, which is off at first, no longer counts a pull request that is a draft or has no checks, unless you choose so in **Settings > Dock Icon**. If you have turned the number on before, it keeps the filter that it has.
- An Antigravity session has the title that Antigravity itself shows, once there is one, in place of the first line of your first prompt.
- The timeline of a session has one row for each turn, in place of one for each change of state. It says how long the session worked and waited for you, and what happened: the summary, the question it asked, the steps it finished, its pull requests and tags. A click opens a turn and shows each change with its time. The phone apps have the same timeline, where a tap opens a turn.
- Each day of the timeline has a strip that shows when the session worked, waited for you and was idle.
- The layout **Full**, and every new one, shows a pill only when the sessions differ in it, on the desktop, Android and iOS. The layouts that you made keep their choices.
- **Full** and **Compact** no longer show the working time in the lists of the desktop. It is in the details of a session, and a layout can show it again.
- In the toolbar, **Fold Branches** and **Stay on Top** have a section of their own, before the quick filters.
- The apps write US English: "Color", "Minimize" and "Maximize Panel" in place of "Colour", "Minimise" and "Maximise Panel", and dates such as "Sep 7" and "Monday, December 14" in place of "7 Sept" and "Monday 14 December".

### Fixed

- A failed CI run on GitHub no longer counts once a newer run of the same workflow replaced it on the same commit. Before, the chart of the checks stayed partly red, and the pull request showed as blocked, although the newer run had passed.
- A session that you archive in Antigravity's app now shows as ended within some seconds, and is hidden after an hour, as with Claude. Before, it stayed in the lists as idle until you closed the app. A new prompt brings it back.
- A prompt that you type while an Antigravity session works, or while it waits for work in the background, now counts from when you send it. Before, it could show minutes late, once that work ended.
- **Set Aside** and **Take Back** in the menu of a session now have a tooltip that says what they do, as their button in the details already had.
- A tag that a session pushes in another repository no longer shows on the session's own repository when the command names the folder with a variable, as in `cd $R`.
- A color chosen with a screen reader, for a category, a dashboard or a panel, is now taken.

### Security

- A key, token or password in the first line of a prompt no longer leaves the computer in the session's title. The same goes for a title that you chose, the questions a session asks, the answers it offers and the steps of its task list. Before, only summaries and progress were cleaned. This finds the common kinds, not every secret, and does not change what a collector already has.
- More kinds of secrets are found: those of Stripe, Hugging Face, SendGrid and Google clients, and the value after names such as `PASSWORD=`, `API_KEY=` and `Bearer`.

## [1.6.0] - 2026-12-25

### Added

- **Usage** in the toolbar opens how much of each account's plan is used, in a list under the button, without a panel on a dashboard.
- After you hide a session on the desktop, a line at the top of the main window offers **Undo**, as on phones.
- A session that sent a notification has a yellow bell beside its title for 5 minutes, on the desktop and in the phone apps. It goes earlier when you dismiss the notification, open the session, or answer what it asked.

### Changed

- A session of Antigravity's command line shows "Needs input" as soon as it asks for an approval, and "Working" again once you have given it, no longer a guess after a silence. For this, **Update Hooks** in the collector's settings also puts High Raven into `agy`'s status line, below the built-in one. A status line of your own stays as it is, and then the guess stays too. Antigravity's app still has the guess.
- **Old sessions are now deleted by default.** The collector deletes a hidden session for good 365 days after its last event, with its title, category, level and note. Before, it kept every session for ever. Sessions that are On Hold, Muted or Ongoing stay. To keep all of them, set **Delete a hidden session after** to "never" on the page **Time Limits** of the collector's settings within the first minute after the update, or put `"keep_sessions": "0"` under `rules` in `config.json` before it.
- The progress bar of a session that is working now has a light band that glides along it, and the task icon before it stays still. The fading dot that took the place of that icon looked like a second state.
- A question that Codex asks without stopping for the answer notifies after a minute, not after 5 seconds, unless its turn ends first.
- The tooltip of an idle Codex session says that Codex does not report commands that still run.
- The menu of the shared icon has a part for each app, which starts with the app's name in grey. High Raven's part comes first, then the collector's.
- A question that Claude Code only writes at the end of its reply now shows as "May need you" and notifies after 3 minutes, as for Codex and Antigravity. Questions that it asks with a tool or the app's box still show as "Needs input" and notify as before.
- An Antigravity session whose turn was cut off by a limit of steps or tokens now shows "Error" with the reason, no longer "Idle".
- The tooltip of an idle session says when you stopped its last turn yourself.
- The menu of a session has its links to pull requests and repositories in one submenu, "Open Link in the Browser".
- **Archive** is now called **Hide**, on the desktop and on phones and tablets, as it only takes a session out of High Raven's lists and changes nothing in the agent's app. **Unhide** brings the session back.
- "Hidden" is now one of the work statuses in the filter of a session list, in place of "Archived" among the agent states. It is left out at first, as before. Grouped by status, hidden sessions have a group of their own.
- A session list that showed only archived sessions together with some agent states now narrows the hidden ones by these agent states too.
- iPad: one button, **Board**, turns the board on and off. It keeps its icon, size and place, and is highlighted while the board shows.
- iPad: the gear with **Keep the screen on** is in the list too, not only on the board, and keeps the screen on in both.
- A session that needs you and also has a problem with its pull request now shows both in words, such as "Needs input" and then "PR blocked", in a session list that shows the state as a circle and the status as a label. Before, "PR blocked" was the only label there and looked like the session's status. The same goes for phones and tablets.
- A session that stops with work on a branch without a pull request now shows "Idle" for the first 30 minutes, and "Not landed" only after that. A session that ended shows "Not landed" at once, as before. The notification for it still comes 30 minutes after the stop.
- "Not landed" no longer shows as a second, outlined badge beside another status, such as "Working" or "Needs input".
- A notification comes after 5 seconds when the session is stopped until you answer, and after a minute when the answer can wait, or when its pull requests are ready to merge or merged. It was 15 seconds for all of them. The collector's settings have both times, and a time that you set before stays for the first.
- "All merged" does not come any more for a session that ended after its merges, such as one that you archive. A merge that comes later still notifies.
- `/highraven-progress every 10 minutes` and `/highraven-summary every 10 minutes` now end by themselves when the session's work is done, after a last report. Add `forever` to have one go on until you type it with `stop`. Press **Update Hooks** in the collector's settings to get the new commands.
- Both commands take a duration, as in `/highraven-progress every 10 minutes for 2 hours`. It ends after that time, or before it when the work is done.

### Removed

- iPad: the setting **Session details** under **Collectors**. The details of a session always open from the right, over the list or the board.

### Fixed

- A session of Claude Code no longer shows "Needs input" while a command runs that you have approved already.
- A shaded row in a list of sessions no longer looks like the row of a group: the shade of the groups is stronger, and that of every other row is fainter.

## [1.5.1] - 2026-12-25

### Fixed

- Importing a dashboard that an older version exported gives each of its session lists the right look. Before, only the first list was sure to follow your default session layout.

## [1.5.0] - 2026-12-25

### Added

- **Account usage** is a new panel. It shows how much of each account's plan is used, with a bar for each limit, and when each limit starts again. It works for Claude Code, Codex and Antigravity.
- The collector reads the usage every 10 minutes from the agents' own programs, only for accounts that are at work on that computer. It uses none of the allowance. **Collector Settings > Account Usage** turns it off or sets how often.
- **Attention on Android:** the app can now set how much a session may disturb you, such as **Priority**, **On Hold** or **Muted**, with **Attention…** in the menu of a session or on its page. **Note…** keeps one line on why, which shows in the session's row. A session can be marked as **Ongoing** there too. Each view can filter by both and group by attention, and the search finds the note. The collector needs this version.
- On Android, the notification that a session with the level Priority has finished its turn says "Turn finished".
- **On Hold and Muted:** you can now say how much a session may disturb you, with **Attention** in its menu or its details on the desktop. Put a session **On Hold** when it waits for something outside: only new questions, errors and good news come through. **Muted** notifies nothing, never counts, and moves the session out of your way. Both end at your next prompt, and nothing is sent to the agent. **Note…** keeps one line on why, which shows in the session's line with how long it has been so. You can search for the note, filter a panel by level, and group a list by it. The collector and the desktop app need this version.
- The iOS app has the **levels of attention**, Priority, On Hold and Muted, and the switch **Ongoing**, in the menu of a session. **Note…** keeps one line on why, which shows in the session's row. The details say what the level does and for how long the session has had it. A view can filter by level and by "Marked as", and group by level. The collector needs this version.
- The iOS app names the notification of a finished turn, "Turn finished".
- A session's level of attention, On Hold or Muted, and its note go between a primary collector and its secondary, as the archive and the category do. The later change counts on both.
- **Ongoing sessions:** a session whose work has no end, such as one that coordinates a project, can be marked as "Ongoing". It then stays on the board, and "Merged" shows only until your next prompt. Another merge shows again.
- **Priority:** a session that you wait for can get the level "Priority". Its questions, errors and silences always notify, also when these are off in the settings. High Raven tells you once when its turn has finished, and then the session is "Normal" again.
- High Raven can write how far each session is by itself, with a rough time left where one is known, and nothing shows in the session. It asks a small model in a call of its own, after a turn or when the list of tasks changes. Turn it on with **Write the progress automatically** in the collector's settings, under **Summaries**. It is off by default, as it uses a little of the account's allowance.
- Android: **Open in Claude** can open Claude's own notification of the session, which offers to change to the session's account. Turn it on under **Collectors > Claude's accounts**; it needs Android's notification access. Without such a notification the link opens as before.
- iPad: **Session details**, under **Collectors**, chooses where a session opens in a wide window: over the list, or in a column beside it as before.
- A session layout can hide the state and the status.
- A session list can show only archived sessions: **Archived** is now among the states in **Edit Panel…**, in place of the switch **Show archived sessions**.
- The Android and iOS apps say why a session failed, in its row and in its details: "5-hour limit, resets at 07:00", and "over since 07:00" once it can go on.
- The Android app has session layouts, as the desktop does. A layout says which parts of a session show in a list, and how, and several views can share one. Choose it under **View** in a view's filter and groups, or in the menu of its tab.
- On Android, the page **Session layouts** has four built-in layouts: Full, Compact, Calm and Pull requests. Add your own there, and change them with a preview at the top. It takes the place of **Agent state and work status**.
- On Android, a layout can do more than the switches before it: hide the state or the status, show a pill only when the sessions differ in it, or as an icon, show the agent, show up to five branches with a line each, show only the pull requests with a problem, shade every other row and highlight the last active session.
- After the update, every view of the Android app looks as it did. Your switches became layouts of your own.
- On Android, **Customize pills…** in the menu of a session offers the agent's pill too.
- The iOS app has **session layouts**, as the desktop does: they say how the sessions look in a list, and which parts they have. Choose one in the form of a view or in the menu of its tab. **Full**, **Compact**, **Calm** and **Pull requests** are built in.
- On iOS, make layouts of your own under **Collectors > Session layouts**, with a preview beside every choice. They take the place of the switches in a view's form and of the page "Agent state and work status". What you chose there becomes a layout, so your views look as before.
- On iOS, **Customize Pills** offers the agent's pill too.
- **Pause button on Android and iOS.** One tap in the bar at the top stops updates and notifications, and another resumes them. The pause lasts until you resume, even after the app or the phone restarts.
- A notification on the desktop can open its session in the agent's own app at once, with **Open in Claude**: on macOS it shows while the pointer is on the notification, on Windows it is in the menu of a right click, and on Linux the desktop shows it in its own way. It opens the custom link of an account that has one. A plain click still goes to High Raven.
- `/highraven-progress` can also send a rough time left, and High Raven shows it beside the progress, such as "~45 min". It goes down while the session works. Write the command again for it, with **Update Hooks** in **Coding Agents** or `highraven-collector skill`.
- When a session sends its progress at an interval, High Raven says when the next report is due.
- On Android, High Raven tells you when it has not been connected for 15 minutes, while it is closed. Choose 5, 15, 30 or 60 minutes, or never, under **Collectors > Notifications**.
- Session layouts: how the sessions look in a list has a name, and several lists can share it. Choose one in **Edit Panel…**, under **View**, or in the panel's menu under **Session Layout**. **Edit…** adds, changes and deletes layouts, and a change shows in every list that uses it. An exported dashboard takes its layouts along.
- Three more session layouts are built in. **Compact** shows the most in the fewest lines, **Calm** only a title and one line under it, and **Pull requests** the branches and checks, those with a problem first.
- Session layouts have more choices. You can limit the branches of a session, show pull requests only when they have a problem and checks unless all passed, and show the project, account, agent and machine only when they differ, or as icons. The context size, the progress and the space between rows have choices too, and the working time and the last activity each have a switch.
- The window **Session Layouts** (in the toolbar, and **View > Session Layouts…**) shows a preview of the selected layout, wide or narrow, and says how many panels use it. Adding or editing a layout opens a dialog with the choices in three tabs, and a preview that follows each one before you press **OK**. **Edit Panel…** shows the preview too.
- Clicking, closing or clearing a notification on one computer or phone takes it away on the others, and so does opening its session in High Raven. An open High Raven window never does, so a phone still tells you when you have left the desk. The session still shows as waiting for you until you answer. An iPhone or iPad catches up when its app is opened.
- A session that needs you can be set aside, for a question that you have read and will answer later: **Set Aside** in its menu or its details, on a computer or a phone. It stays in its lists, marked as set aside, but no longer counts in the tray, on the Dock icon or for the key to the next session, and it leaves a panel that lists only what needs input. Nothing is sent to the agent, so you can still answer. When the session asks something new, it counts again, and **Take Back** does the same at once. The collector and the apps need this version.

### Changed

- The small ring that turned on a session that works, and on the step it works on, is now a dot whose colour slowly fades down and up. It keeps its full colour when your system is set to less motion.
- **Open in High Raven** is now called **Open in the Built-in Browser**.
- On Windows, macOS and Linux, a notification goes away once its matter is settled: the question was answered, the error is over, or the pull request can go on. A second question of a session takes the place of its first one.
- The highlight of the last active session in a list is fainter, and fades once the session was not active for 15 seconds. To keep it, turn off **Fade the highlight after 15 seconds** in the session layout.
- iPad: the details of a session now open over the list, from the right, as they do on the board, so the list has the whole width. **Session details > Beside the list** brings the column back.
- **Paired Machines…** no longer removes the collector's own computer, which was easy to do by mistake. The command `highraven-collector machines remove` still can.
- What was called "State" is now **Agent state** (what the agent is doing), and "Status" is **Work status** (where its work stands).
- In a panel's settings, **Ignore the dashboard's filter** takes the place of "Follow the dashboard's filter too". Your panels keep what you chose.
- New session lists shade every other row. Your lists stay as they were. You can change it in their session layout.
- The Android and iOS apps say **Agent state** (what the agent is doing) and **Work status** (where its work stands) in place of "State" and "Status", as the desktop does.
- On Android and iOS, **Archived** is now among the agent states in the filter of a sessions view, in place of the switch "Show archived sessions". Tap it once to show archived sessions with the others, and again to show only them.
- On Android and iOS, the highlight of the last active session in a list is fainter and fades after 15 seconds too, with the same switch in the session layout.
- A progress report is no longer greyed when the session goes on by itself, such as after work in the background. Only a prompt of yours greys it, and not while the next report is about to come.
- A time left of an hour or more is written in hours, such as "~1 h 5 min", also for the checks of a pull request.
- On Android, a question of a session gives one notification. The lasting "Connected" one no longer repeats it as "1 session needs input", and the number on the app's icon counts only the notifications of the sessions.
- On Android, the "Connected" notification stays away once you swipe it away, until High Raven starts again. **Collectors > Notifications > Hide "Connected"…** leads to where you turn it off for good. High Raven goes on listening.
- On Android, the "Connected" notification has a button **Notification settings** in place of **Turn off**, which stopped all notifications while High Raven was closed.
- High Raven's source code is now under the MIT License. The program `highraven-collector` is still distributed under the GPLv3, because it uses Qt HTTP Server.
- The switches for how sessions look have moved from **Edit Panel…** and **File > Settings…** into session layouts. Your lists look as before: what you had chosen was made into layouts, named after your panels.
- High Raven and the collector on the same computer show one icon, the collector's. Its menu has High Raven's settings, notifications, start at sign-in and Quit too. High Raven shows an icon of its own only while the collector's is not there.
- **Phone and tablet apps:** Now is a view like any other, so you can change its filter, groups and order, move it, or delete it. It is the first tab, shows the sessions by status without the merged and ended ones, and takes the place of the page Now with its cards. The bar with Now and Views at the bottom is gone, and the app opens on the first tab. An app that you already use gets the view once.
- **Phone and tablet apps:** a session that waits for your answer shows up to four lines of its question in the lists.

### Fixed

- A session no longer takes its title from a message that another Claude session sent it, or from the Claude desktop app's own message about CI.
- macOS no longer says that High Raven was blocked from other apps' data when a session's page is opened in the built-in browser. It looked for Google Chrome's module for copy-protected video.
- A forked Claude Code session no longer counts the tokens of the session that it was copied from.
- The phone apps tell a secondary collector again that you are looking at it when the first try fails. Before, it could stay quiet until the app connected again, and did not ask GitHub and GitLab for news.
- After you pause High Raven and go on at once, or switch between collectors and back, a secondary collector no longer stays quiet while you look at it. It could miss that you do, and then did not ask GitHub and GitLab for news.

## [1.4.0] - 2026-12-24

### Added

- An app for iPhone and iPad, with iOS 17 or later. It pairs with a collector by scanning its code.
  - **Now** shows what waits for you, and **Views** your own views of the sessions, the activity, the notifications and the hours, with the settings of the desktop's panels.
  - A session's details are beside the list on an iPad. There you can also archive it, set its category and change the look of its pills.
  - On an iPad, up to three views stand side by side on a board, which can keep the screen on.
  - It notifies you while it is open. With an ntfy server of your own, notifications also come while it is closed.
  - It is not in the App Store. The release has it as `highraven-<version>-ios-unsigned.ipa`, which you sign with your own Apple account on a Mac, or you install it from Xcode. With a free account it runs for 7 days at a time, with a paid one for up to a year. The [installation guide](https://github.com/rrgmc/highraven/blob/master/docs/install.md#iphone-and-ipad) has the steps.
- **Open in Claude** can go through another program for each account, such as one that runs several accounts of Claude's app. Set what to open in **Settings > App Links**. A session's menu then has both the custom link and the default one, and you choose which one a middle click opens (Windows and macOS).
- A key that goes to the next session that needs you, from any program, the longest wait first (Windows and macOS). Set it in **File > Settings…**.
- Session lists highlight the session that was active last in each group, unless the list is sorted by last activity. **Edit Panel…** turns it off.
- Groups in a session list can have a colour: one for all, another one for each, or your own from the group's menu.
- A small ring turns on a session that works, and on the step it works on. It stands still when your system is set to less motion.
- Session lists can show the details of a session beside the list, on one click. Turn it on in **Edit Panel…**.
- Session lists can have stripes. Turn them on in **Edit Panel…**.
- Closing a dashboard's tab asks first. The question can be turned off, and on again in **File > Settings…**.
- **Open in High Raven** shows a session's web page in a tab after the dashboards (Windows and macOS). Each account keeps its own sign-in there. At most 5 pages stay loaded, and none while the window has been hidden for 5 minutes; **Settings > Session Pages** changes both. It makes the installed app much larger, as it brings a browser engine.
- **Stay on Top**, a pin in the toolbar, keeps a window above those of the other programs. The main window and each detached dashboard have their own, and remember it.
- On Android, with notifications also while the app is closed, the number on the app's icon is that of the sessions that need input, where the launcher shows a number. The lasting notification says it too. It needs a collector of this version.
- A session that stopped with an error says why, when its agent does: "5-hour limit, resets at 07:00", a sign-in that does not work, or a server that failed. It is in the list, the details window and the notification.
- High Raven tells you when a newer version is out, with a button that downloads it. It asks GitHub once a day and
  sends only its own version. Turn it off under **File > Settings…**, or look at once with **Help > Check for Updates…**.
- The Android app tells you too, when you open it. The switch and **Check now** are under **Collectors > Updates**.

### Changed

- A session that waits for you notifies after 15 seconds instead of a minute. So do the notifications about pull requests, once their state has held for that long. A collector whose `config.json` names a time in `"after"` keeps it. **Tell me when it waits for**, under **Notifications** in the collector's settings, changes it.
- A click on a notification selects the session in a list that has it, on any dashboard. Its details window opens only when no list has it. The same goes for the list under the bell.
- On Android, the notification of a question also goes away while the app is closed, once the question was answered.
- On Android, notifications about pull requests no longer count in the number on the app's icon.

### Fixed

- A Claude session whose turn was stopped with Esc, in the app, or by declining an approval, no longer looks as if it still worked or waited for an answer.
- Windows: **Show the Terminal** finds a session's tab again after it was renamed, or when another tab has the same title, once it has found it by its title.
- Windows: **Show the Terminal** leaves the keyboard in the terminal when the session's tab is the one in front already.

## [1.3.1] - 2026-12-23

### Added

- `/highraven-progress`, typed in a session of Claude Code, has it say how far it is. Its row then shows a bar with a percentage, a count such as 13/20 and what it works on, and its details have the goal, the next step and the checklist. The session sends only what it has at hand. The bar also shows for the list of tasks that an agent keeps itself. The Android app shows both too. To add the command, press **Install Hooks** again under **Coding Agents**, with the commands ticked.
- `/highraven-summary` and `/highraven-progress` take an interval, such as `/highraven-summary every 10 minutes`. They then send a report every 10 minutes while the session is open. `stop` ends it.
- When tabs do not all fit, a button beside their arrows lists all of them.

### Changed

- Only a session that waits for your decision counts as depending on you: a question, an approval, an error, or one that is possibly stuck. A pull request that is blocked or ready to merge, or a branch without one, no longer counts in the tray's line.
- On Now, on Android, those sessions have a section of their own, "Left to finish", between "Working and waiting" and "Idle".
- Tabs are easier to see: those of the Edit panel window, of the Settings windows of High Raven and the collector, and of the tab groups in a dashboard, lie on a tinted bar.
- The mouse wheel and a touchpad scroll tabs that do not all fit, and no longer change the current one.
- The pills of a session are in the order project, account, agent and machine.
- The pill of an agent is grey-blue instead of red, which looked like an error. The logo that you chose for an agent keeps its colour.
- On macOS a click on the Dock icon always brings the main window to the desktop you are on. Until now it did so only after the window had been opened from the tray icon, the hotkey or a notification.
- In a session's line, the state shown as a circle comes first, before the status, and symbols come before labels.

## [1.2.0] - 2026-12-23

### Added

- On macOS the icon in the Dock shows how many sessions need input. In **Settings > Dock Icon** you can turn on a second number at the other corner, and choose which sessions each one counts.
- A session list can show the state and the status as labels or as coloured symbols, whatever **File > Settings…** says for all lists: in the tab **View** of its settings.
- The Android app can show a session's state as a coloured circle and its status as a coloured square in the lists of Views, as the desktop does: in **State and status**, below the collectors, for all views, or in the settings of one view. Both are off at first.
- The session lists can show the title on a line of its own, under the status, so that all titles start in the same place: with **File > Settings…** for all lists, or in the tab **View** of the settings of one list.

### Changed

- **Customize Pills…** is one window for the icons and short texts of all agents, projects, machines and accounts, in place of one window for each. It is in the menu of the collector's button, of a session and of a group.
- In the Android app a session's machine, account and the like are on the first line of its row where they fit, so that more sessions show at once.
- **Needs input first** is now a switch beside **Sort by** in the settings of a session list, on the desktop and in the Android app. The other sessions can then have any order. Saved lists keep the order that they had.
- The session list no longer keeps every pull request of a long session. A merged or closed one leaves it a day after the session last used it, and one whose state is not known after three days. Open ones stay, and the details show them all. The Android app does the same.
- Every line under a session's title has a small icon before it: the question, the step that it works on, the summary and the repository. They are in the Android app too.
- The dashboards' tabs are now under the toolbar, right over the dashboard they show.

### Fixed

- On Windows and Linux, the search stays in the toolbar of a narrow window when the text is large. **Pause Updates**, **Accounts**, **Fold Branches** and **Settings** now show only their icons there, after the quick filters do, and get their names back where there is room.

### Security

- A program without a token can no longer keep its connection to the collector open by asking for next to nothing, and so take the place of others.
- What one paired computer can make the collector hold has limits now, far above what anybody needs: live streams, connections, tokens for GitHub and GitLab, and what an agent adds to a session. No session is ever deleted for it.
- Another computer can no longer remove the collector's own computer from the list of machines.
- A name in `config.json` that the collector does not know, such as a typo, is now told in its log, and no longer stops it in `rules` and `notify`.
- `config.json` is also kept from other users of the computer when only ntfy has a token in it.
- A token for ntfy with a space or an odd character in it is refused, and an answer of ntfy without an end is cut off.
- One odd event could keep the collector from taking anything more of a session until it was started again. It no longer can, and a collector that was left like this recovers.
- An event of a computer whose clock is more than 10 minutes ahead counts with the time it arrived, so its session no longer stays at the top for as long as the clock was wrong. One from a clock that is years behind no longer slows down a session's history.
- A session belongs to the computer that sent it first. Another paired computer can no longer change or end it, nor report under the name of another one. A computer that is removed and paired again goes on with its running sessions.
- Tokens for GitHub and GitLab can still be added from any paired computer, also for a server in your own network. Only for an address of the collector's own computer, such as `localhost`, they have to be added on that computer.
- Names, titles and messages from other computers, GitHub and GitLab always show as the text they are. One written as HTML could make a tooltip or a question load a picture from a server of its author's choice.
- "Create One in the Browser" opens a page only for a plain host name, not for an address such as `github.com@evil.example`.
- Another computer on the network can no longer hide a collector from **Connect to a Collector…**, or show it as not open for pairing, by answering in its place. One computer can also no longer use up all the answers to a search.
- The programs are built with the protections against memory attacks that the compilers of Windows, macOS and Linux offer.
- On Linux, starting at sign-in is refused when the path of the program has a line break, which could have added a command of its own to the entry.
- On macOS and Linux, a command that High Raven ran can no longer make it end another program that got the same process number later.
- On Windows, a title with a control character no longer makes its notification disappear.
- A dashboard file that is far too large or too deep can no longer make the app run out of memory when it is imported.
- On a computer with several users, another user can no longer keep High Raven from starting, or answer in its place, by taking the name that its programs use to talk to each other.
- On Windows, High Raven's data folders count as private only when they also belong to you, and not just when nobody else is on their access list. Folders from a backup or an earlier Windows are made yours, and where Windows does not allow that, the message says which commands do it.
- On macOS and Linux, High Raven's own files are readable by you alone from the moment they are made. Its data folder and settings may still be links, but not ones that another user of the computer made. The collector's key (`identity.pem`) and the list of paired collectors (`collectors.json`) can no longer be links themselves: put the file in the data folder instead.
- A repository or an agent's hook can no longer make the collector look at a file server of its choice, which on Windows gives that server something to guess the password from, or hang on a pipe or an endless file.
- On macOS, the uninstaller asks for the password last, when no program of High Raven runs any more, and says what is left when it is not given. The installer deletes nothing through a link.
- What builds a release is pinned: the program that downloads Qt with its hashes, and every action to its commit.
- `/highraven-summary` has the session reply with its status and runs no command any more, so nothing in that text can reach a shell. Update the skill in **Coding Agents**, or let the installer do it.
- Automatic summaries hide keys and tokens of the common forms, treat prompts and replies as material and not as instructions, and run only with a config folder that was chosen on this computer.
- Local folder paths no longer appear in a session's title.
- Another program on the computer can no longer pass itself off as the collector to an agent's hook after a crash, or fill the collector's memory with connections. A very long prompt no longer keeps it busy.

## [1.1.2] - 2026-12-22

### Added

- The Android app shows the icons and short texts that you gave to projects, machines and accounts, and can change them: "Customize pills…" in the menu of a session. This needs a collector of this version.
- **Fold Branches** in the toolbar hides the lines of the repositories and branches in every session list, and shows them again. The pull requests stay, beside the titles.
- A dashboard can be duplicated, with its layout, filter and panel settings: "Duplicate Dashboard" in the Dashboard menu and in a tab's menu, or "Duplicate" in the list of all dashboards.
- The pill of an agent, project, machine or account can have an icon of your choice, and a short text or none in place of its name, to save space: "Customize Pill" in the menu of a session or a group. It counts on all your computers.
- A session list can show pull requests and checks without the repositories and branches: they then stand beside the session's title. The new switch "Show pull requests and checks" is in the panel's form and menu, and in the Android app.
- **File > Settings…** can show a session's state as a coloured circle and its status as a coloured square in the lists, in place of their labels. The text is then in the tooltip. Both are off at first.
- A session list can hide the context size and the times: "Show the context size" and "Show the working time and the last activity" in its settings. The Android app has the same two for its rows.
- The menu of a dashboard's tab has "Dashboard Filter…".

### Changed

- In the Android app, the project, machine and account of a session are coloured pills with icons, as on the desktop.
- The lines of the repositories and branches in a session list have a faint icon and start a little to the right, to tell them from the summary.
- A panel's menu is much shorter. **Edit Panel…** opens one dialog with the panel's title, colour, filter, groups, order and switches, and the filter button opens the same one.
- A panel without a title of its own shows only its type and its counts, and no longer a text made from its filter. The tooltip of the filter button names the filter.
- **Name Accounts…** is only in the menu of the collector and behind **Accounts** in the toolbar, as the names are for every dashboard.
- While a dashboard's layout is being edited, a bar in the accent colour above it says so. It has the buttons for editing, and **Done**. A pencil takes the place of the padlock.
- Only one dashboard is edited at a time, and going to another one ends it. A panel can be dragged to another dashboard without unlocking that one first.
- On a secondary, the menu of the collector's icon says "Stands in for Home when it cannot be reached", in place of saying that sessions are kept on this computer.
- The menu of the collector's icon shows the version of the app.
- The status "Your turn" is gone, on the desktop and on Android: it sounded as if I had to do something at once. It now says how the pull request stands: "Draft PR" or "PR has no checks". Filters and groups call the two "Draft or no checks".
- A session whose pull request is a draft or has no checks no longer counts as depending on me: not in the tray's line, nor among the cards of Now on Android, where it is under Idle.
- The filter window of a panel has tabs: State, Project and machine, View, and Time for the hours. A tab with a filter is marked. The Android app has the same tabs.
- In filters and narrow lists, a status has a square and a state a circle, so that the two are told apart.
- The agent, project, machine and account of the sessions in a list are in columns at the right, so that they line up from row to row.
- When a session list gets narrower, the context size and the working time are left out before the pills are shortened. A context that is at least 80% full keeps its number.
- On Windows and Linux, the toolbar's buttons have a border and a raised face, so that they are easy to see.

### Removed

- **Save**, **Save Changes** and **Revert to Saved** of a panel. **OK** in its dialog now always saves. For something that should last only for a while there are the quick filters in the toolbar.
- The switch "Show ended sessions" is gone, on the desktop and on Android, as the filter does the same: leave out "Ended" under State. Lists that hid the ended sessions still do.

### Fixed

- A computer that was connected to its own collector with **Connect to a Collector…** was another computer for it. Once that collector was a secondary, it refused the computer's own sessions: the menu said "not reached", and their events waited. Such a computer now pairs with its collector again by itself, and what waited is sent.
- The menu of the collector's icon, and its question before it stops, no longer count computers that a secondary takes nothing from.
- A pull request that was just opened or pushed to is no longer said to have no checks while they are still to come: it reads as waiting on its checks for up to two minutes, and is asked about every minute meanwhile.

## [1.0.0] - 2026-12-22

### Added

- An app for **Android** 14 or newer, `highraven-<version>-android.apk` beside the installers. It pairs with a collector by its QR code or its address, shows what waits for you, what works and what is idle, lists every session in views of your own, each a tab with its filter, groups and order, and has the details and the timeline of each. A view can also show the activity, with a line for each turn, the last notifications with what each session asked, or the hours of a day with the working time of its sessions. It can archive a session and set its category. It notifies you while it is open and, when you turn that on, also while it is closed. A tap on a notification, also on one of ntfy, opens the session.
- Notices can go to ntfy **only when I am away**: **Send it to phones and ntfy** on the page **Notifications** of the collector's settings, or `"phones": "away"` in the `notify` part of its `config.json`. ntfy then gets a notice only when no computer was used in the last 5 minutes, which is a setting too (`"away_after"`). It needs notices to show on the computer I use, and stays off until chosen.
- While a phone or tablet is paired, a notice sent to ntfy has a link to its session, `highraven:session/…`, for the phone apps to come. Without one, ntfy gets what it always got.
- A session that waits on a question shows the names of the answers to choose from, in its row, its tooltip and its details, and says when it asks several questions at once.
- A session with a plan for you to approve says "Plan to approve", in the lists and in the notification.
- Quick filters in the toolbar: choose projects, machines, accounts, categories or statuses to narrow every panel at once. They change nothing in the panels' own filters, and end when High Raven closes.
- A dashboard can have a filter of its own, for all of its panels: the funnel beside the lock. A panel can do without it.
- **Show the Terminal** brings the terminal window of a running session to the front, with its tab, from the details, the menu of its row, or a middle click when the session has no app to open. It works on the computer of the session, on Windows so far, with Windows Terminal and the classic console. When it is not sure which tab is the right one, only the window comes to the front, and High Raven says so.

### Changed

- The pills of a session's agent, project, machine and account have a pale tint and darker text, so they are easier to read.
- Session lists are grouped by project alone, unless you chose other groups. The machine shows on each session's line.
- The standard dashboard has no Notifications panel any more: the bell shows them. Dashboards that you have stay as they are.

### Fixed

- A computer finds a collector that has moved to another address within seconds, also when the first answer to its search is lost. It could take more than a minute.

## [0.6.0] - 2026-12-22

### Changed

- Categories are made, renamed, coloured, ordered and copied in the collector's own settings, on the new page **Categories**, or with `highraven-collector categories` where there is no screen. The window still gives them to sessions and projects.
- The tray icon shows a server under the raven on a computer that runs a collector too.
- The background app is called High Raven Collector everywhere. The name Reporter is gone, with its programs: `highraven-reporter` is now `highraven-collector`, and `highraven-reporter pair` is `highraven-collector connect`. An upgrade moves the folder, the entry at sign-in and the hooks, so computers stay paired. Scripts that call `highraven-reporter` have to be changed.
- The collector's two parts, watching this computer's agents and storing the board, can each run without the other: a server without agents only stores, and a computer whose sessions are kept elsewhere only sends. `highraven-collector role` shows and sets it.
- The settings page Collector is now Role, with Primary, Secondary and Sends only.
- Linux has one archive less: `highraven-collector` is for servers and WSL, with the hook.
- A paired computer now gets the collector's tokens for GitHub and GitLab, so that High Raven can ask them directly. It keeps them in memory alone. This holds for computers that are paired already, too: remove one that should not have them, and if it is lost, revoke the tokens at GitHub and GitLab.

## [0.5.0] - 2026-12-21

### Added

- Reporter's app can run this computer's collector too: its settings window has a page Collector, where it is Primary or Off, with the collector's own settings and, while it runs, its other pages. Its icon shows the worse state of the two, its menu a line for each and Pair a Machine where other computers can reach the collector, and stopping it stops both, after a question when other computers report to this one.
- The collector's settings can be read and changed through its API, `/settings` and `/settings/own`, and its live stream says when they change. Its settings window uses them, so it works with a collector in another process too.
- A collector can be a **secondary**, with `"role": "secondary"` and the `"primary"` that it copies from in its `config.json`. Its categories with their colours and the projects' defaults, the names of the accounts, the time limits, which notifications there are and the tokens for GitHub and GitLab are then read-only there, for every program: the API refuses a change with `409 read_only` and the primary's name, and the UI and the settings window show them greyed out with where they are changed. Archiving a session and giving it a category still work. A secondary listens on this computer only and sends nothing to ntfy.
- **Connect to a Collector…** in Reporter's app offers **Work without it too**: this computer's collector then becomes a secondary of the collector that it pairs with, once that one's owner ticks it beside **Allow**, and copies its settings and tokens for when it cannot be reached. A collector that ran before is told that its own settings are replaced.
- The page **Collector** of the settings offers **Secondary**, with the paired collector to copy from (a secondary is never copied from). **OK** asks that one and waits, with the window open, for its owner's yes in **Paired Machines**, then makes this computer's collector its secondary.
- A secondary collector copies its primary's settings: the categories with the primary's IDs, the projects' defaults, the names of accounts, the time limits, which notifications there are and the tokens for GitHub and GitLab, all at once, at each start and at each change on the primary. It finds the primary with the token that its computer keeps for it, and goes on with the last copy while the primary is away. A set with a mistake in it changes nothing, and a primary too old to be copied from is said to need an upgrade, both in the log and on the page **Collector** of the settings window. When the primary takes the token back, the copied tokens for GitHub and GitLab are deleted. The secondary's own categories go at its first copy: a session keeps its category where the primary has one of the same name.
- Archiving a session and giving it a category by hand now keep the time when it was done, so that a secondary collector can send them to its primary later, and take the primary's: the latest one counts. A category given by hand before the upgrade gets the time of the session's last event. What the clocks archive stays each collector's own.
- A secondary collector sends the sessions archived and given a category on it to its primary, as soon as the primary can be reached, and takes those made on the primary: when the primary's stream opens, a moment after each such change, and every 5 minutes. A change for a session that the primary does not have yet is sent again once it does, for 30 days at most. The latest change counts on both, and when both were made at the same moment the primary's does.
- A collector's owner can let a paired computer work as a **secondary**: a tick beside **Allow** when that computer asks while pairing, **Allow as Secondary…** and **Take Back Secondary…** in **Paired Machines…**, and `highraven-collector machines allow-secondary` and `deny-secondary` where there is no screen. The computer's collector then gets a token of its own, which reads only the settings, with the tokens for GitHub and GitLab, and a stream that says when they change. Taking it back, or removing the computer, stops that token at once and tells the secondary. A secondary that is lost or offline keeps its copy of the tokens, so revoke them at GitHub and GitLab too.
- A secondary collector can take other computers: **Let other computers report to this one** on the page **Collector** of Reporter's settings while the role is Secondary, or `"other_computers": true` in its `config.json`, off at first. On, it listens on the address and port of its settings, answers discovery with the name of its primary, and other computers pair with it as with any collector, with the number. Off again, it is reached from its own computer only: the computers paired with it stay paired, and their events wait until it is on again.
- **Connect to a Collector…** names a secondary that takes other computers as "secondary of" its primary, and does not offer **Work without it too** for it, as a secondary is never copied from. A secondary reached at a typed address pairs as any collector, and the dialog says why this computer's collector is not its secondary. A secondary never lets a computer work as its own secondary, and **Paired Machines…** does not offer it there.
- A secondary that takes other computers keeps their sessions and the marks made on them to itself, also of a computer with the same name as its own. A collector that copied it while it was a primary says that the copy failed, as it is a secondary itself.
- A secondary collector asks GitHub and GitLab only while somebody follows it, so the tokens are not used twice at home. The UI tells the collector that it shows that it follows it (`PUT /following`), for as long as its stream is open, and tells the last one when it moves to another. When the first one follows, the secondary asks at once; what changed meanwhile notifies only as it would after the collector was off.
- **Make This the Primary…** on the page **Collector** of a secondary: for when the primary is gone for good, this computer's collector stops copying, keeps its sessions, settings, categories and tokens for GitHub and GitLab, and becomes the primary, with settings that can be changed again. The other computers pair with it as with any new collector.
- A secondary that its primary took back or removed says so on the page **Collector** and in the menu, with what can be done: turn it Off, or make it the primary.
- A primary now tells each paired computer which of its secondaries could take its place, and gives each secondary that it allowed the names of its computers with the hashes of their tokens, so that the computers can later move to a new primary without pairing again.
- When the primary is gone for good and a secondary was made the primary, each computer that the old primary told of it asks once, on Reporter's icon or with `highraven-reporter move`, whether to use it, and then moves there without pairing again, with what waited for the old primary. The computer of the new primary moves at once, and **Paired Machines…** there shows the computers that have not moved yet.
- **Make This the Primary…** asks the old primary first while it answers, and waits for its owner's yes there: the old collector then becomes the new one's secondary, or is turned off, and tells the computers that report to it where it went. Its owner answers in **Paired Machines…**, which its icon opens when a secondary asks, or with `highraven-collector step-down` where there is no screen. A no leaves the asking collector a secondary; when the old primary stops answering meanwhile, it can be made the primary anyway.
- A new primary tells an old one that comes back later, for 30 days: the old one then takes no changes of its settings, and asks on its own computer whether to be a secondary of the new one, or Off.
- A collector that was a secondary of the old primary moves with its computer: after the computer's yes it copies from the new primary, keeps the sessions' categories, and sends it the archives and categories given while the old one was gone. A computer that has not moved keeps its last copy, read-only, as when the primary is offline.
- A session's list of tasks says how long ago its agent last changed it, and is greyed as possibly out of date when the agent's context was compacted after that, until the agent changes the list again: in the session's line, "out of date?" takes the place of how long the step goes on, and the details window says when the context was compacted.
- An Hours panel chooses what it counts, in its card Time: working, or working and waiting for my answer (a wait for 30 minutes at most), with or without the time while only subagents run, and which sessions an hour lists. Two Hours panels can count differently.
- A session at work that has a pull request in trouble shows the trouble in a quieter badge beside "Working" ("PR blocked", "Ready to merge", "Your turn", "Not landed"), or a ring in a narrow panel, with a tooltip that says why it waits. It does not count as depending on me, and notifies nothing, while the session may still fix it. A minute after the session stops and leaves it (a new setting of the collector), it is the status, in red where blocked, and notifies once.
- A session that pushes a tag, such as a release, shows the tag on its repository's line with the checks it set off, and a failure of them notifies. GitHub and GitLab are asked about it for six hours after the push.
- A session list can be ordered by **Finishes soonest**: the sessions whose list of steps may end first, at the pace of the steps already done. The estimate shows in the steps' tooltip and the details window.
- A group of the session list can be pinned to the top from its menu (**Pin to Top**).
- A session list can leave out the repositories and branches under each session (**Repositories** in its menu, or **Show repositories and branches** in Filter and Groups), so that with the steps and summaries off a session takes one line.
- A toolbar under the tabs, with Pause Updates, Categories, Accounts and Settings, and a search over the sessions. View > Toolbar hides it.
- The search narrows every session list to the sessions with its words, also in repositories, branches and pull requests. `#123` finds a pull or merge request by its number. Ctrl+F goes to it.
- A session's menu opens its repository's home page in the browser, or offers a menu of them when it has several.
- Last activity, start and title can be sorted either way: oldest first, or Z to A.
- A panel can have a colour of its own, to make it stand out: its border and header are drawn in it. Set it with **Title and Colour...** in the panel's menu, which replaces **Rename Panel...**.
- Option-click on a row (Alt+click on Windows and Linux) opens the session in its app, as a middle click does, for a touchpad with no middle button.
- On Windows a notification shows the session's status and its project and computer below its text, as the same coloured badge and pills as in the session list, in the theme of the notifications.
- On Windows every program carries its name and version, so the firewall's question, the Task Manager and the file's properties say "High Raven Collector" and not `highraven-collector.exe`.

### Changed

- At its first start after the upgrade, Reporter's app takes over the collector of this computer. One that started at sign-in, or ran, is now the **Primary**, started by the app, which also starts at sign-in then; its own entry at sign-in goes. One that did not start by itself, one that is a Windows service, or none at all is **Off**. The collector keeps its folder, key and port, so every paired computer stays paired, and the data of one that is Off stays for when it is Primary again.
- The installers always install the collector, and Reporter's settings choose whether it runs: the Windows setup no longer has the choice **Collector**. An upgrade from 0.4.0 where the collector's own app ran, or started at sign-in, starts Reporter's app, which takes the collector over at once.
- A finished turn reads "Idle", not "Your turn": it asked nothing. Its tooltip says for how long and since when, and its time counts as idle, not as waiting for me. "Your turn" is said only of a pull request. The tray's line counts the sessions that depend on me.
- A turn that leaves subagents or a command running in the background reads as at work until they end, also without a question. One that left only a command or a server running reads "Idle" after 20 minutes without a word, not possibly stuck, and the feed says that its work in the background went quiet.
- A wait on CI that the session armed also ends at a conflict or at requested changes, and the collector asks about a session's pull requests as soon as it stops.
- A session that leaves a command running to watch CI, such as `gh run watch` or `gh pr checks --watch`, now shows as waiting on CI instead of ready, and a release's run is not taken to be over because the session's pull request was merged.
- Sessions that end without a prompt, such as a Claude Desktop session left before anything was typed, no longer show in the session lists or the Activity feed.
- A panel whose filter matches nothing now shows its empty list, not a "matches the filter" message: a filter such as "needs you" is often empty, and the header already names it.
- A name you give a panel is shown in bold in its header, so named panels stand out.

### Removed

- The collector's own app, High Raven Collector, with its icon, its menu and its entry at sign-in. Reporter's app runs this computer's collector instead, as **Primary** on the page **Collector** of its settings says. The collector program for servers, containers and the Windows service stays as it is, and its `autostart on` says where the choice is now.
- The choice **Start the collector when I sign in** in the installers: the collector starts with Reporter's app.

### Fixed

- A session that stopped to ask something, and then answered without a word of its list of tasks, no longer shows a step in progress for good: its list is ticked off, as the desktop app shows it.
- On Windows, Reporter finds git, claude and the other programs it runs when they were installed after it started, without a restart.
- Reporter's app no longer can crash as it closes while it waits for an answer from the collector that it keeps.
- The windows hidden to the tray come back on their own monitor after it was switched off or taken by a KVM switch, instead of on another one.

## [0.4.0] - 2026-12-20

### Added

- The session list and the details window show the task list of Antigravity and Codex sessions too, as they do for Claude Code. Codex keeps one only when that is turned on: **Coding Agents** in Reporter's settings offers it, and `install --agent codex --task-list` does it. A step that failed has a red cross.
- Collector, Reporter, and the UI now support sending logs to an ECAppLog viewer via an optional `"ecapplog"` setting in each app's `config.json` (off by default; accepts `true`, `"host:port"`, or `{"enabled": true, "address": "...", "port": 13991, "app": "..."}`).
- A middle click on a session opens it in the agent's own app, in every list: sessions, activity, notifications and hours. It does nothing when the agent has no app for it on this computer. `Shift` and a middle click opens the session's page in the browser.
- A bell in the top bar opens the last notifications in a list under it, in the main window and in every detached dashboard. One click on a notification opens its session.
- A **Notifications** panel lists the last notifications, newest first, with the question that each session asked. A double click opens the session. A new standard dashboard has it as a tab; in a dashboard that you already have, unlock it and add it with **Add panel**.
- Every session has a **status**, made from its state and its pull requests: PR blocked, Ready to merge, Waiting, Merged, Not landed, or Your turn. It stands first in its row, before the state that the agent reported, and the list can be grouped, sorted and filtered by it.
- Notifications when all pull requests of a session are merged, when one is ready to merge, and when a session stopped with a blocked one. Another, for work left on a branch without a pull request, can be turned on.
- The session list shows what each session works on now: the current step of the agent's own task list, how many steps are done, and for how long it has been at it. **Current Steps** in the panel's menu turns it off.
- The details window shows the whole task list of a session.
- When an update of a coding agent changes something that High Raven reads, that part is left out and everything else goes on. The session's details, the menu of Reporter's icon and `highraven-reporter status` say what cannot be read.
- **Settings...** in the menu of the collector's icon: its name, address and port, the paired machines, the tokens for GitHub and GitLab, what notifies and after how long, ntfy, and the time limits. Nobody has to edit `config.json` for them any more, and all but the name, the address and the port count without a restart.
- **Settings...** in the menu of Reporter's icon, also with what was only in `config.json`: the automatic summaries, whose sessions notify here, and how often a working session reports.
- **Pause tracking** in Reporter's menu, or `highraven-reporter pause` and `resume`: the hooks of this computer send nothing and keep nothing until it is turned off.

### Changed

- Accounts are named in the dashboard, for all computers at once: **Name Accounts...** in the menu of the collector. Reporter finds out by itself which account a session belongs to, so the same Claude account is one entry whatever its config folder is called on each computer. Its email address never leaves the computer.
- The account's label is gone from Reporter: from **Coding Agents**, from the `install` and `skill` commands, and `accounts` from its `config.json`. After the update **Coding Agents** in Reporter's settings opens once: press **Update Hooks** for each folder. Update the collector first, then name the accounts again.
- The session list and the details window name each session's agent, such as Antigravity or Claude Code, in a pill beside its machine and account. Before, it was only a small icon.
- Activity has one line for each turn, which says how long the session worked ("Ready after 2 min"), in place of one line when it began and one when it ended.
- Activity and Hours are easier to read: the project is a plain text at the right, and only what needs you stands out in colour. The computer and the account are in the tooltip, or in columns that you turn on in the panel's filter form.
- The filter window has a new look: its choices stand in cards, with round buttons that show the colour of each state and category, and switches for what a list shows.
- The details window has a new look: a header with the session's state and its commands, and cards for the summary, repositories, working time, tokens and facts.
- The timeline in the details window joins its entries with a line, and says how long each state lasted.
- A session that ends its turn with a question while its work goes on, such as a watch over a pull request, now shows as "Background" with the question in grey, and not as "Needs input". Once that work is over, or silent for 20 minutes, it needs input and notifies. A question that the session stops for shows as before.
- A change of a panel's filter, groups, order or switches now lasts until High Raven closes, unless you save it: every start shows the saved ones. **Save** and **Revert to Saved** are in the filter form and in the panel's menu, and the form warns while something is not saved.
- A pull request in a merge queue is asked about every minute, so that its merge shows sooner.
- The menus of both icons are shorter. **Coding Agents...**, **Only when I use this computer** and **Start when I sign in** are now in Reporter's settings, and **Paired Machines...**, **GitHub and GitLab...** and **Start when I sign in** in the collector's.
- The list of sessions no longer shows a repository's main checkout while the session or its
  subagents work in a worktree of the same repository. The session's details still show it.
- High Raven itself shows the notifications now, no longer Reporter, and only while it runs. So a computer without coding agents has them too. After an upgrade, turn on **Start High Raven when I sign in** in its settings; a new installation offers it. What you had set for notifications is kept.
- Closing the window keeps High Raven in the tray, until you choose **Quit** there. It can be turned off in the settings, and stays off where you had turned it off.
- The choices for notifications are in High Raven's settings, under **Notifications**, and no longer in Reporter's. **Pause Updates** pauses the notifications too.

### Fixed

- On Windows, minimising High Raven to the tray no longer risks leaving a picture of its window on the screen, above all other windows.
- The lines of a list no longer lie over each other after its panel was made narrower or wider.
- On Windows, an upgrade opens High Raven's window again only when you press **Finish** with **Start High Raven** ticked, and no longer before the setup is done.
- The pull requests of a session in a worktree no longer show twice, on the line of the worktree and
  on the one of the main checkout.
- A session no longer lists a branch and its pull request because it looked into another worktree of
  the same repository. It lists one that it started in, moved to, edited files in or committed from.

## [0.3.0] - 2026-12-19

### Added

- Each session shows the icon of its agent, and its details say what that agent cannot report, instead of leaving a blank.
- A session whose agent does not announce that it waits shows as **May need you** when it has been silent for too long in the middle of something. It notifies after 3 minutes, as "May need input: …", and the collector's settings can change that time or turn it off.
- Reporter follows Google Antigravity too, its desktop app and its command line: sessions show with their state, questions, plans to review, subagents, repositories, pull requests and tokens. **Coding Agents...** installs its hooks, and so does `highraven-reporter install --agent antigravity`.
- Antigravity does not say when it waits for an approval, so a tool that stays silent shows as "May need you" after a while. A turn that ends while a command goes on shows as working in the background, not as ready.
- High Raven, Reporter and the collector each have an icon of their own, on their programs and their windows.
- Reporter's menu has a window that installs the Claude Code hooks and the command `/highraven-summary` for each account, and puts them right after an update. It opens by itself the first time.
- Reporter follows OpenAI Codex too: its sessions show with their state, approvals, questions, repositories, pull requests, waits on CI and tokens, and notify like Claude Code's.
- **Claude Code...** in Reporter's menu is now **Coding Agents...**, and installs the hooks for the accounts of both agents. `highraven-reporter install --agent codex` does the same, and `status --agent codex` says when Codex still has to be told to trust them.
- High Raven for a Linux desktop, and the collector alone for a server: archives that are unpacked in the home folder and need no administrator.
- The collector as a container image, `ghcr.io/rrgmc/highraven-collector`.
- Reporter for Linux without a window, for WSL and for servers where sessions run: an archive that is unpacked in the home folder and needs no administrator.
- A session whose agent was killed, crashed or closed without a word is now shown as ended, for Claude Code and for Codex's app. Its details say that its process is gone, and when it was last heard of if that happened while Reporter was not running. Resuming the session opens it again.
- Reporter follows Claude Code's sessions through its hooks and reports their state, questions, repositories, pull requests, waits on CI and tokens to a collector, also after it was away for days.
- One-line summaries of sessions: automatic ones, off unless turned on, and the skill `/highraven-summary`.
- `highraven-reporter` has commands to install the hooks and the skill, to start, stop and check Reporter, and to send a summary or link a pull request.
- A computer can be paired with several collectors, by comparing a six-digit number on both sides: in the UI, or with the `pair` commands. Nobody has to copy a token.
- Each collector gets every session of the computer. One of them is the main one, which the window and the notifications follow. While it is away, you are asked before another one is used, and it catches up when it is back.
- The collector can be reached over the network, always over HTTPS, and is found by itself when its address changes.
- The paired machines can be listed and removed, and categories can be copied from another collector.
- Dashboards as tabs along the top of the window, each with panels side by side, stacked or in tabs.
- Editing a layout (`F2`): drag panels and tabs, split cells, start from a ready layout, undo and redo.
- Dashboards can have a colour, be closed and opened again, be detached into windows of their own, and be exported and imported.
- Session lists with a filter, groups in any order, and a line for each session: its state, question, summary, context size, working time, repositories and branches.
- Categories with colours for sessions and projects, set from the menu or by dragging, and an archive.
- An activity feed, and the hours of any day with what was done in each.
- A details window for each session, with its timeline.
- A button in the window says which collector it shows and whether it answers.
- Reporter and the collector have an icon in the notification area or the menu bar, which shows their state, and a menu to open High Raven, start them at sign-in, and stop them.
- A session that waits for you longer than a minute shows a notification, and a click on it opens the session. Errors and sessions that may be stuck can notify too.
- The collector can send the same notices to a phone through an ntfy server of your own.
- `highraven-reporter autostart on` and `highraven-collector autostart on` start the programs at sign-in.
- The pull request, review and checks of each session's repositories, from GitHub and GitLab, with the time left and the failed checks by name. Add read-only tokens under **GitHub and GitLab...**, in the collector's menu in the window or in the menu of the collector's icon. They count at once, and the window says which one does not work.
- A session that waits on CI is ready as soon as its pull request is merged, closed or fails a check.
- Optional notices when a check fails and when a pull request is merged, off by default.
- **Only when I use this computer**, in the menu of Reporter's icon, can be turned off on a computer that is to show every notification, also while you use another one.
- **Open in Claude**, in the menu of a session and in its details, shows the session in Claude's desktop app, where its question can be answered. It is there for sessions of the desktop app on the same computer, and for every session with Remote Control on, also in a terminal or on another computer. Without the app it opens the session's page in the browser.
- A turn of Codex or Antigravity that ends with a question in its reply shows as "May need you", and notifies after a while.
- Installers for Windows and macOS, with the dashboards, Reporter, and the collector as an option. An upgrade keeps your choices and starts again what was running.
- Removing High Raven, on Windows in the settings and on macOS with **Uninstall High Raven**, also takes its hooks out of Claude Code's settings. `highraven-reporter uninstall` does it for every config folder at once.
- `highraven-collector stop` and `highraven quit` stop the collector and the dashboards.
- **New Standard Dashboard**, in the Dashboard menu and in the menu of the tabs, makes a dashboard like the one High Raven starts with: sessions, Activity and Hours.
- **File > Settings...** (and High Raven's tray menu) now has **Start High Raven when I sign in**. When one of the tray options is on, High Raven starts hidden in the notification area or the menu bar until called.
- The window can be paused when you expect no network: **Pause Updates**, in the collector's menu and under View. It keeps what it last showed and tries nothing until you choose **Resume Updates**. The sessions are still recorded meanwhile.
- The dashboards can stay at hand without a place among the open windows. **File > Settings...** has a switch to keep High Raven in the notification area or the menu bar when its window is closed, one for when it is minimised, and a key that shows or hides it from any program. All three are off at first.
- The collector can run as a Windows service, with nobody signed in: `highraven-collector service install`, in an administrator's terminal. `--move-data` moves the collector that you use already into it, and the computers stay paired.

### Changed

- The session list shows only the repositories that a session works in now, and those with an open pull request. Its details window still has them all.
- The Windows setup and the macOS installer start a new collector only when **Start the collector when I sign in** is ticked. An upgrade still starts again what ran.
- The project, machine and account of a session show as pills with an icon each, in the session list, in Activity and in Hours. The session list leaves out those that it is grouped by, and Hours has no account.
- GitHub and GitLab tokens are now tested as soon as they are saved or when the collector starts, even without any active sessions, so **GitHub and GitLab...** shows right away whether a token works, is rejected, or gets no answer.

### Fixed

- A session no longer lists worktrees and repositories that were deleted.
- On Windows, a collector that was just paired or removed could be missed until Reporter or High Raven started again, when another program had the list open at that moment.
- On Windows, a change to the list of collectors was sometimes refused, as if the list was in use, when Reporter and High Raven changed it at the same moment.
