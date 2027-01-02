# Phone and tablet apps

Status: design, written 2026-12-19 and brought up to date on 2026-12-22, for [M12](milestones.md#m12-phone-and-tablet-apps). The [steps](#steps) say which parts are built. What this changes in the [protocol](protocol.md) and the [collector](collector.md) goes into those documents when it is built.

Two native apps, one for Android and one for iOS, that show the sessions of a primary collector on a phone or a tablet. They are **viewers**: they report nothing, and no session runs on them.

**The words:** every computer runs a **collector**, which is the **primary**, a **secondary**, or only sends. What this document calls the primary is what a phone pairs with. A secondary that [takes other computers](one-app.md#a-secondary-for-other-computers) can be paired with in the same way.

What was seen on real devices is in [platforms.md](platforms.md#phones-and-tablets). The rest comes from the documentation of Android, iOS and ntfy in December 2026, and [V0](#steps) says what is still to be checked.

## Decisions

| Topic | Decision | |
|---|---|---|
| Apps | Two native ones: Kotlin on Android, Swift on iOS | Decided |
| Devices | Phones and tablets, with the same app | Decided |
| Dashboards | None. [Saved views](#views) take their place | Decided |
| Main screen | [Views](#views): tabs of my own with one panel each. The first is [Now](#the-view-now), until I change it. A page Now with cards, which had no filter, was given up in December 2026 | Decided |
| Where views are kept | On each device, with no sync | Decided |
| What a viewer may change | Archive a session, set it aside, set its [level and switches](protocol.md#attention), set its category, [rename it](protocol.md#my-own-titles), and change [the look of a pill](pills.md), nothing else | Decided |
| Notifications | The apps show them by themselves: on Android also when closed, with a background service; on iOS only while open, with ntfy as an option for the rest | Decided |
| Answering a question | In the agent's own app, which [a button](design.md#opening-a-session-in-its-own-app) opens | Decided |
| While I am at a computer | A setting of the collector: [always, or only when away](#only-when-away) | Decided |
| Installing on iOS | On one's own devices, from Xcode or with the unsigned `.ipa` of a release, which one signs oneself. No TestFlight and no App Store | Decided |
| When | V0 soon, as it could change the design. The rest after the first version | Decided |
| Interface toolkit on Android | Jetpack Compose | Decided |
| Interface toolkit on iOS | SwiftUI | Decided |
| First version on iOS | As the first APK, with [browse](#tablet-browse) besides the phone's layout. [Board](#tablet-board) comes last | Decided |
| First APK | Pairing, Now, a first view of the sessions, the details, and the notifications with their service. The rest of the phone app follows in later ones | Decided |
| Wide layouts on Android | After iOS, since the real tablet is an iPad. Until then a wide window has the phone's layout | Decided |
| A [new primary](one-app.md#when-the-primary-is-gone-for-good) | The phone pairs again with it, by its code. It has no events to lose | Decided |
| Tokens for GitHub and GitLab | A phone does not get them (2026-12-28). It could before, but its app never used them, and a phone is lost more easily than a computer | Decided |
| Pairing | A QR code says where the primary is and which key it has; then the same six digits and two yeses as [any machine](design.md#pairing-a-machine) | Decided |
| Collector shown | Chosen by hand, and kept | Decided |
| Oldest Android | Android 14 | Decided |
| Oldest iOS | iOS 17, the last one of the iPad that it is tried on | Decided |
| Place of the Android app | `mobile/android` | Decided |
| Place of the iOS app | `mobile/ios` | Decided |
| Order | Android's phone app, iOS with the wide layouts, then those on Android | Decided |

## Why no dashboards

A desktop dashboard is two things: a **layout** (splits, tabs and cells, changed by dragging) and, in each cell, a **panel** with its settings (filter, grouping, order).

- The layout needs room. On a phone one panel fills the screen, and splitting or dragging cells by finger is slow and easy to get wrong.
- The settings are what makes a dashboard one's own, and they fit any screen.

So the apps take the settings and leave the layout on the desktop.

## Views

A **view** is a tab with one panel: a name, a [panel type](design.md#panel-types) (sessions, session counts, activity, notifications, hours or account usage) and that panel's own settings, in the [format of the desktop's dashboards](design.md#storage):

```jsonc
{
  "version": 1,
  "views": [
    { "id": "…", "name": "By project", "type": "sessions",
      "settings": { "filter": { "status": { "exclude": ["ended"] } }, "group": ["project"], "order": "needs_input" } },
    { "id": "…", "name": "Client work", "type": "activity",
      "settings": { "filter": { "category": { "include": ["Client work"] } } } }
  ]
}
```

- **The first start makes three:** [Now](#the-view-now), "By project", with the settings of a new view, and "Activity".
- Views are added, renamed, reordered, duplicated and deleted. The last one cannot be deleted.
- The filter, grouping and order mean exactly what they do on the [desktop](design.md#panel-settings), with the same form: a tap goes from "any" to "only this" to "not this".
- **A new view** has [the desktop's settings of a new panel](design.md#panel-settings) and its type's name, unless one writes another, and its form opens. One of the sessions begins with "Needs input first", "Favorites first" and "Muted and on hold last" on, and with Ended left out. A view that was there before stays as it was, also when nobody had changed it: until 1.15 the apps wrote the first views only with their first change, so they now look whether the app was used before. Now and "By project" do not come back by themselves after they were deleted.
- **A change counts at once and is kept.** The form says how many sessions it lets through, as the list is behind it.
- **How the sessions look** in a view of the sessions is a [session layout](#session-layouts), which several views can share. The view chooses it under **View** in its form, or in the menu of its tab.
- **The form has the desktop's settings,** in the same tabs, but for these:
  - **What belongs to a dashboard:** the line with its filter, the filter of another panel, and the color, the background and the title bar of a panel. There are no dashboards here, and no [quick filters](design.md#quick-filters) either.
  - **Show groups:** the groups are always one under the other. A phone has no room for columns, and its tabs are the views.
  - **The colors of the groups,** which are not here yet.
- **The groups can have icons** (December 2026): **Show the icons of the groups**, off at first, is below the groups in the form of the sessions and of their counts, and means [what it does on the desktop](design.md#panel-settings). A list has the icon of each pill, and the [counts](design.md#session-counts) only those that were chosen and the logos of the agents. In a table of counts, the icon of a column is above its name. A level of attention always has its icon in the heading of its group.
- **The names are the desktop's:** one [**Status**](design.md#panel-settings), in the form, the groups, the order and the layouts. The form's first tab has that name too.
- **"Hidden" is among the statuses** in the form of a sessions view, and left out at first. It stands for the [archived sessions](design.md#hiding-a-session). A tap shows them with the others, the next only them and those with the other statuses that are asked for, and the next leaves them out. The settings say it as the desktop's do (`archived`, `archived_only`). An app from before `archived_only` shows them with the others.
- **In the form,** a value that was chosen and that nothing has now has a broken outline, and stays until it is let go of. The values are those from when the form opened, so that none moves under the finger.
- **A group** is pinned to the top by a long press, which also folds or unfolds all groups.
- **The archived sessions** are asked for only while a view that shows them is on the screen, and are never on disk. Until they are there, the view says so.
- Keys and types that a version does not know are kept, as on the desktop. Groups and an order that it does not know stay until one changes them.
- **A file that cannot be read** never keeps the app from starting: it begins with Now and "By project". One of a newer version is left as it is, and changes then last until the app ends. A broken one is set aside, as `views.json.broken`, at the first change.
- **Each type has the settings that it has on the desktop:** sessions have a filter, groups and an order, session counts a filter, groups and a look, activity and notifications a filter, hours a filter and what counts as time, and account usage a filter by account and agent, an order and a switch for the limits of single models.
- A type that this version does not know shows as unknown, and keeps its settings.
- **Hours** shows one day, as the [desktop's panel](design.md#panel-types) does: today at each start, with the days before it one by one or from a list. Below its name is the day's sum, and each hour has a line per session. A tap on a session opens it, and one on an hour tells all its times, which the desktop has in tooltips. On iOS they unfold in the list, below each session. The day and its hours are the collector's, told by the phone's own clock, so an hour that is on another date here says which. It asks again as the desktop does, and only while it shows. The search leaves it alone, and it says so.

- **Activity and Notifications** follow [the desktop's rules](design.md#a-line-of-activity-notifications-and-hours) (`tests/cases/feed.json`), also for how long ago a notification came. The project is a text and no pill, as a line has little room.

### Session counts

The desktop's [Session counts](design.md#session-counts), with the same four looks and the same settings. `tests/cases/counts.json` has the shared rules for the groups, their numbers and their order. On a phone, some things differ:

- **A tap on a box or on a heading shows its sessions** in place of the counts, as there is no list beside them. They are in the rows of a view of sessions. Those of a heading are in the groups that are inside it. On the desktop, a click makes them flash in the lists beside the counts.
- **A line at the top names the group,** such as "shop · Working". A tap on it leads back to the counts, as Back does on Android. When the last session leaves the group, the name stays and the view says that no session is here now.
- **The group is not a setting.** What is open or folded there is not stored with the view. Another choice of groups closes it.
- **The colors** of states, statuses and categories are the ones that they have everywhere in the app. A project, a machine, an account and an agent get a color from their name, as the picture of a notification does, as the colors that you chose for groups stay on the desktop.
- **Compact lines** always have the boxes under the name.
- **The boxes of a group stay in one line** [as on the desktop](design.md#session-counts), for as long as about 8 letters of each name show. On a narrow phone, many boxes still need several lines.
- **A table that is too wide** scrolls to the side, and the names of the groups stay.
- **TalkBack and VoiceOver** say each box as one sentence, with the full name of a project, such as "example/shop · Working: 2 sessions", and how many need input or may be stuck, as a phone has no tooltips.

### Account usage

The desktop's [Account usage](design.md#account-usage): for each account its limits, each with a bar, the percentage and when it starts again. `tests/cases/usage.json` has the shared rules for the texts, the order and the filter. On a phone, some things differ:

- **What a limit says stands below its bar,** in full, as a phone has no tooltips.
- **An old copy goes on with the time.** Without a connection, a limit whose time has passed says that it started again, and the age of each reading grows. The lists of sessions stay as they were then.
- **The search leaves it alone,** and it says so.

### Session layouts

A layout says which parts of a session show in a list, and how, as [on the desktop](design.md#session-layouts). It has [the desktop's choices](design.md#the-choices), but for the place of the pills, the working time and the same height for all sessions. [The built-in ones](#what-the-built-in-layouts-show) are below.

- **A view follows the default layout** until it chooses one, and so does a view whose layout is gone. **Default (Full)** names the one that it follows now. Below the choice, the form shows the preview of the layout.
- **The page Session layouts** is below the collectors, and the form of a view leads there too. It adds, duplicates, renames and deletes layouts, resets the built-in ones, and sets the default. Each says how many views use it, and the ones that follow the default count for the default layout. Deleting asks first, and the views of the deleted one follow the default then. When it was the default itself, Full takes its place.
- **The page of a layout** has its name, a preview and the choices, in sections like the groups of the desktop's window. A change counts at once, in every view that uses the layout. A built-in one keeps its name and cannot be deleted. **Reset**, which asks first, puts it back as it came.
- **The preview** stays at the top, in about a third of the height. With large text, or on a phone held sideways, it scrolls with the choices. In a wide window of the iPad it stands beside them. Its rows are those of the real list, with invented sessions, and nothing in them can be tapped. The pill of the account shows, as if the collector had several.
- **The status** is a label or a colored circle. The desktop's "Circle and label" is not offered, as the label is enough, and shows as one.
- **The branches** show as one line, as up to 1, 2, 3 or 5 lines, or not at all. All of them are not offered, as one session could fill the screen.
- **The pull requests** have all of the desktop's choices, also [the summary in one line](design.md#the-choices).
- **The progress** has the desktop's choices too, with the wide bars. The line without text is one of them here, and no switch, as a phone has no place for the bar in the first line. The step is on the session's page. In the line without text, a session that stopped before its list was done has [the desktop's gray bar](design.md#the-choices) with the time left of what goes on, in place of the badge "2/4". The badge stays in the other choices, and beside a question or a failure, which have the place of that line. It goes where the line of a report has the same count. Where the numbers do not fit beside the bar, as with large text, all but the percentage goes below it. The bar keeps its width, as one that is wider than the others could not be compared with them.
- **How the rows look** is one setting for all views, at the top of the page **Session layouts**: the highlight of the last active session, the space between sessions, the shade of every other one, and the color of sessions that need me, which is the bar at the left and the amber background. They are [the desktop's](design.md#the-rows-of-all-lists). At first there is no highlight and small space, and the shade and the bar show.
- **The title** has a line of its own at first. With the status as a circle it can be **Beside the status** (December 2026): the first line is then the circle, the title and the age, and the other badges are on the line below, before the pills. A session with none of those takes a line less. *Why only with a circle:* a label such as "Needs you" takes about a quarter of a phone's width from the title. With a label the choice is off, and comes back with the circle.
- **The project's place** has [the desktop's choices](design.md#the-choices) (December 2026). In a list that is grouped by project it has no effect.
  - **Also a picture at the left:** the picture of its notifications, without the badge, at the left of the status and the title. It is about as high as the two lines of those, or as the title where that is beside the status, so no row is higher for it. The lines below begin under it, at the left edge, and have the whole width, as in a narrow list of the desktop. That is so in all rows of a list. It shows also when the pill is hidden. A session without a project leaves the place empty.
  - **After the title,** before the icons of [the level and the switches](#attention) and the badge "New", the project has no pill, but its icon and name, or the icon alone, without an outline. A long name is cut at about a third of the line.
- **The pills** are at the left, or at the end of the first line where all of them fit there, so there is no choice for their place.
- **TalkBack and VoiceOver** say the full name of a symbol, an icon or a project, as a phone has no tooltips. A session's details have it in words.

**The file** is `layouts.json` beside `views.json`, in [the desktop's format](design.md#the-file), on this device alone. A file that a newer version made is never written over: changes last until the app ends. A broken one is set aside as `layouts.json.broken`, at the first change. Until then the lists look as in Full.

### The view Now

What needs me first, for a quick look. It is an ordinary view of the sessions, which can be changed, moved and deleted. It begins with these settings:

- **The filter** leaves out the ended sessions.
- **The groups** are the statuses, in the [desktop's order](design.md#panel-settings): what needs me is at the top. **Finished** and **Idle** are folded.
- **It is the first tab of a new installation.** Deleted, it stays away.

## Screens

**The width of the window decides, not the device.** A tablet in split screen gets the phone's layout, and an unfolded phone gets the tablet's.

| Window | Layout |
|---|---|
| Narrow (Android: below 600 dp; iOS: compact width) | [Phone](#phone) |
| Wide | [Browse](#tablet-browse), or [Board](#tablet-board) when chosen |

Turning the device or resizing the window keeps the view, the selected session and the place in the list.

### Phone

- **The tabs of the views are the main screen.** The app opens on the one that showed last, however long ago, also after it was closed. It opens on the first one when none has shown yet or that one is deleted. A session that was open is open again only when one comes back within 10 minutes. `look.json`, beside `views.json`, keeps this on the device.
- **The top bar** has the search and the settings, and names the collector when several are paired. A line under it says when the data is old, and why.
- **The search** is for every view, by the same words as on the desktop: what was typed stays from one to the other. A folded group stays folded, with the number that was found.
- **Back** ends the search, then leads to the first view, then out. iOS has no such button.
- **Each view has a tab** along the top, and the tabs scroll when they do not fit. A swipe goes to the next. The filter's button opens the settings of the tab that shows; a long press on a tab renames, moves, duplicates or deletes it, and `+` at the end adds one, by its type first, once there is more than one type. TalkBack has each of these as an action of the tab. Deleting asks first.
- Each tab keeps its place in its list, and one that does not show does no work.
- A tap on a session, in any of them, opens its [details](#a-session) over the whole screen.
- A tap on a notification opens the session's details, and Back leads to the view where one was. So does the link in ntfy's message, `highraven:session/<id>`. When it is of another paired collector, the details say so and offer to show that one: it is never changed without asking.

### Tablet: browse

Two columns, the views and the list. The details of a session open over them from the right, as on the [board](#tablet-board). Built on iOS:

- **The width of the window decides,** never the device: browse from 735 points on, and the phone's layout below that. With the largest text sizes it is always the phone's layout, as a column would hold a word or two.
- **Both layouts show the same state,** so the view, the selected session and the row at the top of the list stay when the device is turned or its window changes. A session that is selected in browse is the one whose details are open in the phone's layout, and Back there selects none.
- **The views fold away** with a button in the bar, and stay so until it shows them again.
- **The views are in the first column,** with **Add a view…** below them. A long press on one has its menu, where it moves up and down in place of left and right. It can be dragged to another place too. The filter's button is in the bar of the list. After it come the gear, the board's switch and the collectors, which the board has at the same place.

### Tablet: board

Up to three columns side by side, each with one view. It is for a tablet that stands beside the desk.

- There are as many columns as fit at about 300 dp each. The others are reached by swiping.
- Each column's header chooses what it shows. That is the whole configuration: no splits, tabs or sizes.
- A tap on a session opens its details over the board.
- A setting keeps the screen on, off at first. An old iPad [lost charge](platforms.md#not-tried-yet) that way even on its charger. What the board costs was not measured.

Built on iOS:

- **A switch in the bar shows the board,** and leads back. It has the same icon, size and place in both, and is highlighted on the board, whose bar is the system's for that. The choice stays, also after a start, until one makes the other. With the largest text sizes, which have the phone's layout in place of browse, the switch is in the bar of that one.
- **A window without room for browse** has the phone's layout here too. The columns, the open session and the place in each list are still there when it is wide again.
- **At first the columns are the first three views.** A header can also add a column, up to three, and remove one. What a header chooses that another column shows changes places with it, so no two columns show the same. A column goes when its view is deleted.
- **A column is at least 300 points wide,** and more with a larger text: then fewer of them fit, and each still holds whole words. The other columns are reached by a swipe or with two buttons in the bar. One that is not seen does no work.
- **The details** are on the right, over the board. A tap beside them closes them. A tap on a notification opens them there too.
- **From afar:** without a connection the words that say why are large, on a colored ground, and the columns lose their colors. The first try of a connection says so in small words only.
- **The search is not on the board,** and what was typed in browse does not count there: a session that it leaves out would be missed.
- **Keep the screen on** is behind the gear, in browse too, with what it costs. It holds only in a wide window and while the app is in front.
- **Nothing moves or ticks without a reason:** the times change once a minute, so an age can be a minute late, and a change draws only the session that it is about.

### A session's row

What the [desktop's row](design.md#a-sessions-line) has, in the order of its narrow form. The third of these is at the end of the first line, before the age, where all of it fits there, which is most often with [symbols](#session-layouts) in place of labels or pills without a text:

1. the [status](protocol.md#status) and the age, and below them the title, which so has the whole width. A layout can have [the title between the two](#session-layouts). A guessed wait has a broken outline;
2. [why it failed](design.md#a-sessions-line), when its agent says so, or the question, when the session waits on one, else [how far it is](protocol.md#progress) with a bar of a piece for each step, the count, the time left ("~45 min", "∞ + 45 min after !123 merges" during [an open wait](protocol.md#progress), "~20–60 min" by [earlier lists](protocol.md#when-a-list-of-tasks-may-end), ">28 min" when only the checks tell, or "+5 min" in [the desktop's color](design.md#a-sessions-line) once it is late by so much. It has no "left", as on the desktop, so that all of it fits beside the bar. The screen reader says "~45 min left" and "overdue by 5 min", and so does the page of the session) and the step, with the percentage and the time left semibold, or [the jobs of its checks](protocol.md#progress) that go on, a piece each, else the summary, at most two lines, but up to four for a question that waits for me. The summary stays under what the session reported. This line and the last ones start with [the desktop's icon](design.md#a-sessions-line) for what they are about, but those of a question and of a failure are rings, not filled. A failure is red. No layout hides a failure or a question;
3. the project, account and machine that the groups don't name, in this order, as pills in the desktop's colors and with its icons, the category, and the context size as a pie with its percentage. The tokens are in the details. A [layout](#what-the-built-in-layouts-show) can add the agent, whose pill says its short name, such as "claude";
4. the [most important](design.md#the-order-of-repositories) repository's pull request and checks, with "+2" for the others, or a line for each branch, up to a number of them. Then those with a problem come first, each with what is wrong ("#21 conflict"), and the last line ends with "+5 more", or in red "+5 more, 2 with a problem". [Old pull requests](design.md#a-sessions-line) are left out as they are there.

- **The summary of the pull requests** is [the desktop's](design.md#the-choices): one line above the branches, with the bar first. Its words are the phone's: "3 open", "2 in conflict", "1 failing", "2 merged", and "#8 closed" for a single one. Nothing in it can be tapped, as in the rest of the row.
  - **What has no room is left out,** as the line never wraps. The bar, the percentage and the open ones stay first, then those in conflict and with requested changes, then the time left, and only then the failed checks, which the bar shows in red, the drafts, the approved and queued ones, the tags, and the merged and closed ones. The order in the line stays the desktop's.
  - **After a gap nothing less important follows.** When a part up to the time left has no room, those after the time left stay out too: "1 approved" alone would look as if that was all.
  - **TalkBack and VoiceOver** say all of it, also what has no room.
- **What a row has comes from a [session layout](#session-layouts),** the one of [its view](#session-layouts). Its list works it out once (`ListLook`), and not each row.
- **What I say of a session,** its level, its note and its switches, has a place in the row too ([Attention](#attention)).
- **The title is bold, and the badge "New" after it** is [news that I have not seen](collector.md#seen-and-unseen), both [as on the desktop](design.md#a-sessions-line). It is so in every view of sessions and every layout, by `unseen_since` alone. TalkBack and VoiceOver say "New since you last looked" after the title, and not the badge. The project can stand [between the two](#session-layouts), and so do the icons of [what I say of a session](#attention). A title that would need one more line beside the badge is cut instead, so the row has the same height with news and without. Only with the largest text sizes of iOS the row grows, as little of the title would be left. The titles in Activity, Notifications and Hours name what an entry is about, and have no badge.
- **The badges "Ready to merge", "Merged", "v1.4.0 passed" and "Pushed to main"** are [the desktop's](design.md#a-sessions-line), beside the status, in every layout and on the session's page.
- **A session that sent a notification** has [the desktop's bell](design.md#a-sessions-line) beside its title for 5 minutes, in every layout, and it goes earlier by the same rules. TalkBack and VoiceOver say what it was and how long ago. When the app connects, it asks for what came meanwhile (`GET /notices`), as the stream tells only of what comes from then on. What the collector [held back from phones](collector.md#phones-only-when-away) has no bell there.
- **The stripes and the highlight** of the last active session go by [the desktop's rules](design.md#a-sessions-line): the stripes start again in each group, and the highlight goes before them.
- **A session that needs me stands out** [as on the desktop](design.md#the-colors-of-the-rows): its status is a solid badge, white on dark amber, its row has a pale amber background in place of the shade and the highlight, and "1 needs input" in the heading of its group is solid. A guess, and what I set aside, has none of these. A row that is selected in browse has the color of the selection instead of the amber.
- **To look at a layout** without a collector: on iOS start the app with `-sample now -layout compact`, or with a layout's choices in place of its ID (`-layout '{"summary": false}'`). It is then the default layout. `-sample layouts`, `layout`, `layoutBuiltIn` and `viewLayout` show the pages, `-scrolled YES` their end, and `-turned YES` an iPhone on its side. Android Studio shows `LayoutPreview`.

Possibly stuck, stale and failing checks show as they do there. There are no tooltips, so what the desktop has in them is in the details.

### What the built-in layouts show

Their values were chosen on pictures of a busy day on a phone and a tablet, and `tests/cases/mobile/layouts.json` has them. What a list leaves out is in the details of the session.

| Layout | For | What it shows |
|---|---|---|
| **Full** | everything | Every part but the agent. The project, the account and the machine show unless the list is grouped by them, and the account only when there are several. |
| **Compact** | as many sessions as fit | The status is a circle alone, and the progress is a count. The pull requests are [summed up in one line](#a-sessions-row), and there are no branches and no summary of the session. Of the pills, the project and the machine show unless the list is grouped by them. The context size shows from 80%. |
| **Calm** | what matters now | The status is in words. The summary stays. There are no branches, pull requests or progress, and the context size shows from 80%. The only pill is the project, unless the list is grouped by it. |
| **Pull requests** | how the branches stand | At most five branches have a line each, those with a problem first, with all their checks. There is no summary, progress or context size. The only pill is the project, unless the list is grouped by it. |

- **Compact has fewer pills than the desktop's.** With all four, most rows needed a line for the pills alone, and Compact was hardly shorter than Full. With two, they fit beside the symbols, so most sessions without a pull request have two lines.
- **Compact sums up the pull requests,** as the desktop's does (December 2026). Before, it showed only one with a problem. On the pictures the list got 7% longer, as sessions with healthy pull requests have a line more. In return each says how far its checks are and when it is approved. A session with a problem in its checks has a line less.
- **Calm leaves the pull requests out,** as it is for what each session is doing. A failed check still has its badge.
- **Pull requests keeps five lines,** as a session with so many branches is what it is for. Most have one.
- **The stripes show at first, and the highlight does not,** as on the desktop. The shade was off before, as it was close to that of the groups' headings, which are never far from it on a phone. So the headings are darker now (10% of the text's color, 13% in the dark) and the shade is fainter (4% and 5%). Who had saved these settings keeps them.

### A session

From the top: the title in bold, the state with since when and what the session waits for, its level and switches, and the pills, as on [the desktop](design.md#session-details). Then its question in full, with the names of [its answers](protocol.md#questions), or [why its turn failed](protocol.md#why-a-turn-failed), as far as it is known, the summary, the progress that it reported, with the percentage and the time left in large numbers, the repositories with their pull requests and checks, working time, tokens, and the timeline. A pull request or a failing check opens in the browser.

- **The pills** are the project, the account, the agent and the machine, all of them, whatever the [layout](#session-layouts) of the lists hides. Each looks as [the collector has it](pills.md).
- **The subagents** have [the desktop's lines](design.md#session-details): what each does, its type, its effort and how long it works, under the one that started it. `tests/cases/subagents.json` has the shared rules.
- **The cache** has its line under the tokens, and the effort stands after the model, as on the desktop.
- **The timeline** tells [what happened](design.md#the-timeline) under a strip of the day, by the desktop's rules (`tests/cases/timeline.json`).
  - **No tooltips on a phone,** so an entry takes up to 12 lines. How long a question waited is below it.
  - **Show older** loads the next page, and up to 10 for as long as they tell nothing.
  - **You last looked here** parts what is new from what I have seen, [as on the desktop](design.md#the-timeline).
- **What makes it seen,** on every device: a tap on its row or on an entry in Activity, Notifications or Hours, a tap on its notification, a link to it, and **Open in Claude**. Each sends [`POST /notices/handled`](protocol.md#handling-a-notice) with the session, once, also when it has no notice. A page that stays open while news comes says nothing, nor does one that shows again after the device was turned or the app was started anew. Without an answer nothing is tried again, and the session stays unseen until the next look.
- **News** is the last line under **About**: "New since you last looked (news from 14:02)". It goes once the collector has heard of the look, which is soon after the page opened. Its place stays empty until the page is closed, so that nothing moves.
- **It follows the session** while it is open. One that ended or was archived stays, and says so. One that the collector does not know any more stays as it was last, with a line that says it.
- **The address of a failing check** comes from GitHub or GitLab, and whoever sends a status to a commit can choose it. So it opens only when it is `https`, has a host, and has no user name or password in it: the same strict rule as for every web page here (`LinkKind.Check`, with its cases in `tests/cases/mobile/check_link.json`). Otherwise the check is a name without a link. The host can be any, since CI runs anywhere, and the desktop, which links to no check, is as it was.
- **Open in Claude** uses only [`open.web`](design.md#opening-a-session-in-its-own-app), as the other two addresses are for computers. It names the account when the agent has several.
- **On Android it can open Claude's own notification** in place of the link (`AgentNotices`), when that is turned on under **Collectors > Claude's accounts**. The Claude app offers to change the account for its notifications, and [for no link](claude-code.md#remote-control).
  - **It needs Android's notification access,** which covers the notifications of all apps. The app reads Claude's alone, when the button is pressed, and keeps and sends nothing of them. The switch shows that access and leads to the system's settings, so there is no setting of the app's own that could differ from it. The system connects the app to the notifications only while it is open.
  - **The session's ID finds the notification,** which has [a hash of it](claude-code.md#remote-control). When there is none, the link opens as before.
  - iOS lets no app see the notifications of another.

The menu has **Set Aside** for a session that needs me, [**Attention** and the switches](#attention), [**Rename…**](#renaming-a-session), **Category** and **Customize Pills**, the [changes a viewer may make](#what-a-viewer-may-do). A long press on a row has them too, and so has the list of actions of TalkBack and VoiceOver. Only there is **Hide** ([the archive](design.md#hiding-a-session)), as it would hide the page's own session. As on the desktop, the row changes when the collector says so, not before.

- **On its way,** the row and the details say "Hiding…", and the session takes no second change until that one ends.
- **Set Aside** takes the session [out of what needs me](design.md#setting-a-session-aside) until it asks something new. **Take Back** then takes its place. If the session waits for something else by now, nothing is changed and a message says so.
- **Hiding offers Undo** in the message after it, as it is quickly done by accident. Undo brings the session back on the collector where it was archived, never on another one that shows by then. Setting aside has it too, as the session may leave the view.
- **A failure is a short message,** and nothing is tried again or kept for later. Without an answer it says that the change *may* not have been made, since the request can have arrived.
- **While the data is old** they are off, and the menu says why.
- **The category is of this session alone,** and the choice says so. A project's default is only named, as what the session has without a category of its own: a viewer [may not change it](#what-a-viewer-may-do).
- **The details of a hidden session** have **Unhide**, at the top and in the menu.

#### Renaming a session

A title of my own works [as on the desktop](design.md#renaming-a-session): only High Raven has it, and every device shows it. What a typed title asks for is a shared rule, with its cases in `tests/cases/mobile/rename.json`.

- **Rename…** opens a page or a dialog with the current title, a count up to 80 characters and a button that clears it. An empty title, or the agent's own, restores the original one. The same title again changes nothing, also when the agent has changed its own meanwhile. A character of Unicode counts as one, as at the collector, and what is too long is cut as one types or pastes.
- **Restore original title** is below it for a session that I renamed, and has the title that comes back as its second line. Neither offers Undo, as the menu has the way back.
- **A small pencil** is the first of the icons after the title of a row, in every layout. The details say "Renamed, was “…”" below the title, and have **Original title** under **About**. TalkBack and VoiceOver say it for a row too, and VoiceOver has both commands as actions of the row.
- **The search finds both titles.**
- **An older collector** does not have the request, and then neither command shows. The apps [find out](protocol.md#my-own-titles) each time they load the board, and the last copy on the device keeps the answer.

#### Attention

The [levels and the switches](design.md#setting-a-session-aside) of a session work as on the desktop, and all of them are [the collector's list](protocol.md#attention): the apps name none of them. A collector that has no list offers none of this.

- **In the menu,** **Attention** has the levels in the collector's order, with a tick at the current one, what each does below its name, and **Note…** under them, which is off for the default level. Each switch, such as **Ongoing** or **Favorite**, is a line of its own with a tick. A choice counts at once and closes the menu. The current level again changes nothing. On Android **Attention…** is a page of the menu, and the switches are on it too. An entry of the menu that leads to a page has an arrow at its end, as it looked like a heading without one (December 2026). On iOS it is a submenu, where the system cuts a long sentence after three lines. The details have all of it.
- **The note** has a page or a dialog of its own, with a count up to 200 characters. An empty note is removed. If the level ends while one writes, it says so and saves nothing.
- **A message after a change of the level offers no Undo,** as the former level would begin anew: it would leave out what the session asks now. iOS offers it when the session had the default level before, which has nothing to begin anew.
- **A row** has the icon of the level, but for the default one, and of each switch that is on, such as the star of a favorite, after the title, in every layout: after the project where that stands there, and before the badge "New", so they stay in place once the session is seen. *Why not with the badges* (December 2026): beside a title next to the circle, the star was often the only one of them, and had a line to itself. The note has the place of the summary, with the age of the level, also below a question or a progress, where the [layout](#session-layouts) shows summaries. A row that the level dims is gray, and what the level leaves out has no edge and no strong color. An icon that the app does not have shows as a flag.
- **The details** say it in words below the title: "On Hold for 12 days: waits for the design team", and the same for the switches, each with its icon. What each does is further down, under **About**. The menu of the page changes it.
- **TalkBack and VoiceOver** say "Attention: On Hold for 12 days" and "Marked as Ongoing" for a row, with the note, also where the layout shows none. VoiceOver has each other level, the note and the switches as actions of the row, such as "Attention: Muted" and "Turn on Ongoing".
- **In the form of a view,** "Attention" and "Marked as" are under **Status**, and "Attention" is among the groups. So a view can show only the favorites, or leave them out.
- **What a level leaves out** counts nowhere: not in the heading of a group, and not in a view of only what needs me. A notification for it goes as if the session was set aside.

**A question cannot be answered here.** The apps only watch, like [the rest](design.md#not-in-the-first-version). **Open in Claude**, next to the question, opens the session where it can be, when it has [an address](design.md#opening-a-session-in-its-own-app).

## Connection

- **Only while the app is open.** Phones end the connections of an app in the background, so none is kept there. The one exception is Android's [service for notifications](#android-the-background-service).
- **On opening,** the last copy shows at once, marked with its time. The [live stream](protocol.md#the-live-stream) begins with `reset`, which loads everything again, so nothing that was missed needs special care.
- With no collector reachable, the last copy stays, and changes are disabled until it answers.
- A change of network connects again at once, instead of waiting for the old connection to fail.
- **One copy of the sessions** serves every view and column, as [on the desktop](design.md#data-in-the-ui).
- **It follows what it shows** ([`PUT /following`](protocol.md#following)) while the app is open, or a secondary would not ask GitHub and GitLab for it. On leaving it says `false`, so that a secondary stops asking at once. The notification service's stream, of the notices alone, does not count as following.
- **Answers that are not "off":** `removed` means that the phone has to be paired again. `moved` names the new primary, and the app asks for its code. `others_off` is a secondary that takes no other computers for now: the app says so and goes on trying.
- **Several collectors** can be paired, and one is shown, chosen by hand. The desktop has [a main one](design.md#the-main-collector) and a stand-in because a laptop has a collector of its own, and a phone does not.
- **Away from home** the way in is Tailscale or a similar private network, as [everywhere](design.md#the-collector-on-a-server).
- **A token for GitHub or GitLab that does not work** has a line at the top of the lists, with the desktop's words, as what shows of its pull requests and checks is old by then. **Dismiss** takes it away until the trouble is another one, or comes back after it was over. A phone [cannot change the token](#what-a-viewer-may-do), so the line says where a computer does.

### Pause

One button in the bar of the first page, and on the board, pauses the app, and the same button resumes it. While it is paused a banner says since when, with **Resume** in it.

- **The app does nothing by itself:** it closes its connection, tries none, shows no notifications and does not look for updates. Android's [background service](#android-the-background-service) ends, and its lasting notification with it. ntfy goes on, as the collector sends that.
- **What showed last stays,** marked with its time. What would change something is disabled.
- **It lasts until the user resumes,** also after a new start of the app or the phone. [On the desktop](design.md#data-in-the-ui) a pause ends with the program, but a phone's system ends an app without asking.
- **Resume loads everything again.** Notices that came meanwhile do not show.
- **What the user does goes on:** pairing, removing a collector, and the one request that tells it that a notification was opened or wiped away.

## Pairing

The desktop finds collectors by [UDP broadcast](collector.md#discovery). On iOS that needs an entitlement that Apple grants on request, so neither app uses it.

1. **Pair a machine…** on the primary also shows a QR code while pairing is open and no machine asks. `highraven-collector pair` draws it in the terminal. Both are built.
2. The app scans it, and now knows the collector's addresses, port, name and fingerprint. It accepts only that key, from the first connection on.
3. Both show the same six digits. **Allow** there and **They match** here finish it, with the [messages of today](protocol.md#the-messages).

- **The code holds no secret.** A photo of it lets nobody in: pairing must be open, and the collector's user must say yes.
- **The digits stay.** The code proves the collector to the phone. The digits prove the phone to the collector's user, or someone else on the network could ask at that moment and be allowed by mistake.
- The code is a link, [`highraven:pair?…`](protocol.md#the-pairing-link), so the phone's own camera can open the app with it.
- **A collector with a new address** is found by scanning its code again: the app knows the fingerprint, and only takes the new address. A fixed address, or a name in the network's DNS, avoids that. A `.local` name does not: an Android phone [did not resolve it](platforms.md#android), so the code carries addresses.
- **Without a camera, or from a container** that does not know its address outside, the address is typed. Then the digits prove both sides, as between two computers.

### What changes in the protocol

Built, and described in [protocol.md](protocol.md#a-viewers-token): `"kind": "viewer"` in `start`, one `viewer_token` from `collect`, and `GET /stream?only=notices`. What the app has to do with it:

- **A lost phone** is taken off with **Remove** under **Paired machines…**, where viewers are marked as such. It shows nothing of the board from its next connection on, and deletes its last copy then.

## What a viewer may do

Built. Decided by its token in `AccessList`, as for the others, with [each request](protocol.md#a-viewers-token) in the table of routes:

| May | May not |
|---|---|
| read sessions, histories, categories, the names of accounts, [the looks of pills](pills.md), the activity, the hours, the usage of the accounts and the forges' troubles | send events |
| follow the live stream, with its notices, or the notices alone | claim notices, so it never counts as [the computer in use](collector.md#the-computer-in-use) |
| say that it [follows](protocol.md#following) this collector | read or change the settings |
| archive a session, set it aside, set its [level and switches](protocol.md#attention), set its category, [rename it](protocol.md#my-own-titles), change [the look of a pill](pills.md) | change the categories themselves, or a project's default |
| remove itself | get, add, change or remove a token for GitHub or GitLab |
| | see, pair or remove other machines |

It is a right of its own in `Access`, never `everything` with exceptions: a new request is then closed to viewers until the table of routes opens it.

**On the device:**

- The token is in the Keychain, or encrypted with a key from the Android Keystore.
- The last copy of the sessions holds titles, questions and summaries. It is in the app's own storage and left out of backups. It is deleted when the collector is removed, and when the collector answers that this device was taken off its list. What shows of the sessions, the activity and the hours goes then too, with the notifications. A phone that never connects again keeps its copy.

## Notifications

On a computer High Raven stays in the tray and keeps a connection to the collector. A phone's system stops an app soon after one leaves it, so each system needs its own answer:

| | App open | App closed |
|---|---|---|
| **Android** | the app | the app, with [its background service](#android-the-background-service) turned on |
| **iOS** | the app | [ntfy](#ntfy), when set up; else nothing |

- **The collector still decides alone** what notifies and when ([the rules](collector.md#notifications)). A viewer gets the notices with the live stream and shows them. It never claims one, so it never counts as a computer in use.
- **A tap opens the session's details,** and takes the notification away. Back leads to the view where one was. When another collector shows by then, the details offer to change to it, and a session that the collector does not know any more says so. The notice shows the question too, as it comes straight from the collector. What the lock screen shows of it is up to the system's settings.
- Only the notices of the shown collector, each once, by its ID. After a lost connection, `Last-Event-ID` brings those of the last hour.
- Every viewer that is connected shows the notice. A device can turn its own off.
- **One for each session,** which a newer one takes the place of, with [the texts and the picture of the desktop](design.md#what-a-notification-looks-like). It goes when the matter is settled, or when I [acted on it at another device](collector.md#handled-on-one-device). While the app is closed only a question goes, as [`waiting`](protocol.md#the-live-stream) says that it was answered; the rest waits until the app is open.
- **A tap, wiping it away, or opening its session in the app** takes the notifications of it away on the other devices too. The app then asks the collector once, on Android and iOS also when it was closed.
- **On Android** what waits for me and what a pull request needs are two kinds in the system's settings, so each can have its own sound. A lock screen that hides private content shows only the first words, such as "Needs input" or "Needs approval", and of several together only the name of the app. A notice that comes late shows when it was made.
- **The permission is asked for after the first pairing,** with the reason first, and once. Later it is under **Collectors > Notifications**. A refusal changes nothing else.
- **What a lost connection missed** waits on iOS until the board is loaded again, and only what is not settled by then shows, one for each session. Android shows each at once, and then takes back what is settled.

### iOS: only while the app is open

- **Nothing comes while the app is closed,** or while another app has taken its place. The question for the permission says so, and so does the page **Notifications**, which names [ntfy](#ntfy) for that time. With ntfy, each notice comes twice while the app is open.
- **What showed before stays** when the app is left, also once it is settled or handled elsewhere. It goes when the app is open again and connected.
- **A locked screen** shows the project, the title and the question, unless **Show Previews** in the system's settings hides them. Then it shows only the first words, such as "Needs input" or "Needs approval", as on Android.
- **The system has no kinds with a sound of their own.** What waits for me and what a pull request needs are two groups in its list. The app has no switches for them either: the system's settings turn all of them off.
- A notice that comes late shows when it came, as the system lets no app set that time.

### Android: the background service

A setting in the app, off at first. A foreground service keeps [a stream of the notices alone](protocol.md#the-live-stream), so no session is sent while nobody looks. With the app open, a notice comes over both streams and shows once.

- **Android wants a lasting notification while it runs,** such as "Connected to Home". It says nothing of the sessions, which have notifications of their own, and has a button to the page **Notifications**. An app cannot run such a service without one, but the user can hide it: wiped away, it stays away until the service starts again (`NoticeService.isWiped`), and the page leads to its category in the system's settings, which turns it off for good. [The service goes on](platforms.md#android) without it.
- **A lost connection is told once,** after 15 minutes without an answer. The page offers 5, 15, 30 and 60 minutes, and never. The notification makes no sound, has a category of its own, so that it still shows when the lasting one is hidden, and goes when the collector answers. The device wakes for that moment (`NoticeWatch.untilTheWarning`).
- It connects again when the network changes, and starts again with the phone, once that was unlocked, and after an update of the app. Without a change it tries after 2 s, then after twice as long each time, up to 15 minutes. It tries at once when the screen turns on and when the app opens.
- **It keeps the phone awake for 20 s at most,** to connect and to show a notice. In between the collector's word wakes it. Every 15 minutes an alarm, which Android may delay, looks whether the connection still lives, since no time limit runs out while a phone sleeps.
- **It does not ask for the battery exemption.** The page of the setting says that some devices end the service, how one sees it, and has a button to the system's settings.
- **It ends** when it is turned off, when no collector is left, and when notifications are not allowed. When Android does not let it start, or the shown collector needs pairing again, a silent notification in the category of the lost connection says that none come. Opening the app starts it again.
- The service's type cannot be `dataSync`, which Android 15 and later stops after 6 hours a day. `specialUse` [kept its connection](platforms.md#android) for 6 minutes with the screen off and without the battery exemption. A whole night in deep sleep is still to be checked, in [V0](#steps), and the page of the setting says so.
- Away from home it needs the private network, as the rest of the app does.

### The number on the icon

On Android, with the background service on. No app can draw on its own icon there: the launcher makes its badge from the app's notifications. Samsung's shows a number when the user chose that in the system's settings, and Android's own shows a dot.

- **It counts the notifications of the sessions:** one for each that needs input, has an error or may be stuck. One that was wiped away or tapped counts no more, also when its session still waits. Nor does one whose session was [set aside](design.md#setting-a-session-aside), since that closes it.
- **Neither a pull request, nor the lasting notification, nor a lost connection counts.** Whether a category counts is fixed when it is made.
- **The lasting notification has no number of its own.** An earlier version gave it that of the sessions without a notification, and moved it between two categories for that. It looked like a second notification of the same question, and with its usual category turned off Android refused the way back and left it on the screen.
- **Samsung's launcher counts like this,** [seen on a phone](platforms.md#android). A question of a collector that the app showed before stays in the number until its notification goes.

### ntfy

The way to notify an iPhone or iPad whose app is closed. It stays [as it is](collector.md#ntfy): sent by the collector, off until an address is set, and never with the question. It has the link `highraven:session/<id>` in `click` (built), so a tap opens the session in our app, but only while a viewer is paired with the collector: without the app, a tap opens ntfy as before. The ID is percent-encoded but for its `:`. When the shown collector does not know the session, the app says so and names the collector.

- **An ntfy server of one's own needs ntfy.sh** to wake an iPhone or iPad at once (`upstream-base-url`). What goes there is a request to look, with the message's ID and no text. Without it, notices can come hours late. The install steps have to say so.
- A phone with both the service and ntfy gets each notice twice. Set up one of them.

### Only when away

Built, and described in [collector.md](collector.md#phones-only-when-away): `"phones"` in the `notify` part of the collector's `config.json`, `"always"` or `"away"`, for the viewers and ntfy together. With `away` they get a notice only when no computer was used in the last 5 minutes. For the app:

- **A notice can come up to 6.5 s later** than on the computers, and the session's change comes before it.
- **It shows what it gets,** and need not know the setting: what was held back never comes, also not after a lost connection.
- `Last-Event-ID` is [safe as it is](protocol.md#the-live-stream), also from the `reset`.

### Push of our own

The collector could ask Apple to wake the app, with no ntfy. That needs a paid developer account and its push key on the collector, and the request would pass through Apple's servers. It is left for later, and would carry no text, only a request to fetch the notice.

## Updates

The apps tell when a newer version is out, from the same `update.json` as [the desktop](design.md#updates).

- **It asks when the app is opened,** once a day at most, and never from the background service, or on iOS while the app is closed. A check that fails counts for that day and is silent. A build without a version (0.0.0) never asks by itself.
- **The notice shows over the board,** with **Download**, which opens the APK in the browser, and **Later**. Either one ends the notice for that version.
- **Collectors > Updates** has the version, the switch and **Check now**. A newer version stays there after Later.

Two things differ on iOS:

- **The button opens the page of the release,** not a file, and is called **Open its page**. A device takes an `.ipa` only once it is signed, so the browser cannot install it.
- **Only a release with the app counts:** one whose `assets` in `update.json` have an entry `ios`. Until there is one, **Check now** says that there is no newer version of this app.

The request has the version of the app and nothing else about the device, the user or the collector. On iOS the app also replaces the list of the device's languages, which the system would send. It follows redirects only to `https`, and gives up after 15 seconds or 1 MB. It needs no exception from App Transport Security, and the app has no privacy manifest to change.

On iOS the rules are in `Release.swift` of `Meaning`, and the check is `Updates` with `ManifestSource` in `Board`. The scheme sets `HIGHRAVEN_NO_SYSTEM` for the app's tests, so that they never ask the network.

## One meaning, three languages

`src/protocol` is C++ with Qt, so the apps cannot use it. Each writes its own version of reading the JSON, filtering, grouping, ordering, the short texts ("252k", "4 min") and the pairing number. Three versions drift apart unless something compares them:

- **Shared cases** in `tests/cases`: JSON files, each with an input and the expected result, such as a list of sessions, a view's settings and the groups that come out.
- The C++ tests, the Android unit tests and the iOS tests all run the same files. A rule changes there first.
- What only the phones do, such as which links of a check open, has its cases in `tests/cases/mobile`. So has why a turn failed, whose words are the desktop's, but which the C++ tests check by themselves. The C++ does not run those, so a change there starts no C++ build.
- Like every fixture, they are invented.

Sharing the code itself was considered. A C++ library without Qt, or one in Kotlin for both phones, would add a second build to each app for about 2,000 lines that seldom change.

## Systems

| | Android | iOS |
|---|---|---|
| Reaching the local network | from Android 17, for apps that target it, `ACCESS_LOCAL_NETWORK` is asked for at run time | the system asks at first use; the app says why in `NSLocalNetworkUsageDescription` |
| Checking the key | a trust manager of our own that accepts only the fingerprint | the server trust challenge of `URLSession`; App Transport Security [let local addresses and `.local` names through](platforms.md#ios), and a name outside the local network is still to be tried |
| Built on | any of the three systems | a Mac only |
| Camera | for the code only, asked for when scanning | the same |

- **The local network on Android:** the app says why before it asks, since the [system's question](platforms.md#android) speaks of nearby devices only. Before each connection it looks whether it has the permission: without it, connecting fails like a collector that is off.
- A refused permission is explained, with a button to the system's settings. After a refusal for good neither system shows its question again, so that is the only way. On an iPad the button [did not open the app's own page](platforms.md#ios), so the text names the way there: Settings > Privacy & Security > Local Network.
- The collector offers TLS 1.2 only [on some systems](platforms.md#tls), so the apps must accept it.
- Both apps follow the system's light or dark look and text size, and work with TalkBack and VoiceOver. Each can have [a text size of its own](#text-size).

### Text size

Large text leaves room for few sessions, so **Collectors > Text size** sets a size for this app alone. By default it is the system's, which the choice names. A size that was chosen stays the same when the system's changes.

- **On Android** the sizes go from 80% to 150%, and `textsize.json` keeps the choice on the device. It is set in the configuration of the activity (`MainActivity.attachBaseContext`), so a change makes the activity again. A size set in Compose would not reach the menus and dialogs, which have windows of their own.
- **On iOS** they are eight of the system's own sizes, with the percentages of the Control Center, from 80% to 160%. `settings.json` keeps the choice on the device. It is set for the whole scene (`UIWindowScene.traitOverrides`, in `TextSizePicker.swift`), as SwiftUI's `dynamicTypeSize` would not reach the sheets.
- Notifications keep the system's size, as the system draws them.

## Steps

Real devices are an Android phone and an iPad of the 6th generation with iPadOS 17. The iPad in split screen also shows the phone's layout. iPhones and Android tablets are only tried in the simulator and the emulator.

Each numbered item is a pull request of its own.

Where a step names Now, or Now and Views, it means the page that the apps had until December 2026. [A view](#the-view-now) took its place.

### V0 Checks

Throwaway apps in `probes/v0`, on the real devices, against a real collector. Most answers are in [platforms.md](platforms.md#phones-and-tablets), with [what is still open](platforms.md#not-tried-yet). One of those could change the service of V2, which is therefore off at first: **a night with the Android service**, unplugged and with the screen off, for each notice's delay, the battery it used and whether the exemption was needed, then a restart of the phone. The others can wait: Tailscale, mobile data, another Claude account, and ntfy on the iPad.

### V1 Primary

1. **The viewer** (built): `kind` in pairing, `viewer_token`, its right in `Access` and in the table of routes, `?only=notices`, the machine's kind in the database and in **Paired machines…**, and its place outside the lists for a new primary. `tst_api` goes through every request with this token too.
2. **The QR code** (built) in the pairing dialog and in the terminal of `pair`, with a small library for it (MIT, its license in `licenses/`). It holds [a link](protocol.md#the-pairing-link) with the addresses at which another device reaches the collector.
3. **[Only when away](#only-when-away)** (built) for viewers and ntfy, and the link in ntfy's `click`.
4. **The shared cases** in `tests/cases`, taken from what the C++ does today: reading a session, filter, groups and order, the status and what depends on me, the short texts, which links may be opened, and the pairing number. The C++ tests run them. **Built:** their format and rules are in [their README](../tests/cases/README.md).

Done when a test client pairs as a viewer and is refused everything in the right column [above](#what-a-viewer-may-do); when a notice reaches it only while no computer is in use; and when a wrong case fails the C++ tests.

### V2 Android, the first APK

1. **The project** in `mobile/android`: Compose, the pinned versions of the probe, the version from the repository's tag, `task android`, and a job in CI that runs only for this folder and `tests/cases`, on Linux. It is in `components` of `.github/personal-rules.yml`, so a change here builds no C++. **Built** (December 2026): it opens on Now and Views, which say that it is not paired yet. Its application ID is `com.rangelreale.highraven`, as on macOS, and cannot change after a release.
2. **The meaning,** in plain Kotlin with no Android: the wire types, filter, groups, order and texts, against the shared cases. **Built** (December 2026): the package `meaning`, whose tests run every shared case.
3. **The connection and pairing:** the client that accepts one key, the live stream, the last copy on disk, the token under a key of the Keystore, the permission for the local network with its explanation, the scanner, the digits, and a typed address. The scanner uses a free library, since Google's own is not free software. **Built** (December 2026): `Board`, in the package `live`, is what the screens of the next step use, with `SampleBoard` for previews and tests. Pairing worked on a real phone, with the question for the local network that Android 17 asks.
4. **Now, the first view and the details:** the cards, the short rows, "By project" with its rows and groups, search, the timeline, the links, and **Open in Claude**. What depends on me and the order of the cards are shared cases too. **Built** (December 2026): the rules are in `meaning`, the first view is kept in `views.json`, outside backups, and `MainActivity.openSession` is how a notification opens a session. The screens have tests that run on the JVM, with Robolectric. Not tried on a real phone yet.
5. **The notifications:** the app's own, then the service with its setting, its start with the phone, and a tap that opens the session. **Built** (December 2026), in the package `notices`, and tried in an emulator only: the night with a real phone is still to come. A tap opens the details by `MainActivity.openSession`. The **Licenses** are in the app too, under **Collectors**.
6. **The release:** a signed APK beside the installers, and the steps in [install.md](install.md). The signing key goes into the environment `release`, by the owner's hand. **Built** (December 2026), and not yet run by a release: `highraven-<version>-android.apk`, not shrunk by R8. A prerelease has the version code of its final version, which installs over it.

Done when Now has exactly the sessions that the tray counts as depending on me, "By project" shows what the desktop shows for the same settings, a question left alone while no computer is in use notifies the phone within seconds, and a day and a night of use needed no restart.

### V3 Android, the rest of the phone

1. **Archive** and **Category**, in the menu and with a long press. **Built** (December 2026): [as described above](#a-session), with the rules in `SessionMarks` and the menu in `ui/SessionMenu.kt`. Not tried on a real phone, nor with TalkBack, yet.
2. **Views of one's own:** adding, renaming, moving, duplicating and deleting tabs, with the form for the sessions' filter, groups and order. **Built** (December 2026): what the form offers and what a tap does are in `meaning` (`FilterForm.kt`), and each kind of view is a `ViewType`: its name, its settings, their form and what it shows. No shared case was missing: `view.json` has every setting that changes the list. Not tried on a real phone, nor with TalkBack, yet.
3. **The other types:** activity, notifications and hours, each with its settings: a `ViewType` for each, added to `viewTypesOf`. `filterTabs`, `ChoiceRow` and `SwitchRow` are the parts of their forms. **Built** (December 2026). Not tried on a real phone, nor with TalkBack, yet.
   - **Activity and notifications** are one list, in `ui/FeedType.kt`, with the rules in `meaning/Feed.kt` and the loading in `live/FeedDesk.kt`. Their rows were compared with the collector's answers for the same filters in an emulator.
     - The collector applies the filter, and gives pages of 100. The next one is asked for before the end of the list is reached, up to 3000 entries. At its top only the newest page is kept.
     - Only the tab that shows asks for anything, and at most every 2 seconds while things happen. The last three lists stay in memory, so that a tab comes back at once and still has its list without a connection. Nothing of it is written to the disk.
     - The search leaves both alone, as on the desktop, and the view says so.
     - How turns become lines is a shared case (`feed.json`).
   - **Hours** are in `HoursType`, `HoursForm` and `HoursDesk`, with the rules in `meaning/Hours.kt`. The shared cases are `hours_settings.json`, `hours.json` and `counted` in `text.json`. Its numbers were compared with the collector's answers in an emulator.

Done when every setting of a desktop panel, of each type, gives the same list on the phone.

### V4 iOS

The same as V2 and V3, on the iPad, with [browse](#tablet-browse) and [board](#tablet-board), which are designed here on a real tablet. On an iPhone it is tried in the simulator only.

What other work leaves for the app is in the bullets `- ios:` of `untested.d/`.

**What the test iPad decides.** It is of the 6th generation, whose last system is iPadOS 17.

- **iOS 17 is the oldest version,** as this iPad gets no newer one. What came with iOS 18 or later needs an `if #available` and a way without it. Among it are `TabView` as a sidebar, `onScrollGeometryChange`, and `Mutex` of Swift's `Synchronization`.
- **The scanner is `AVCaptureMetadataOutput`.** The simpler `DataScannerViewController` needs an A12 processor, and this iPad has an A10. The simulator has no camera, so scanning is tried on the iPad alone.
- **Its window is 1024 × 768 points.** Upright that is still "wide", with room for two columns, not three. In split screen it has the phone's layout.
- **Newer systems are seen only in the simulator,** with iOS 27. It shows how the app looks there. It cannot show the question for the local network, the camera or the energy used.

**How it is made:**

| Topic | Choice |
|---|---|
| Rules and connection | A Swift package, `mobile/ios/Core`, without UIKit and SwiftUI. Its tests run on the Mac with `swift test`, so they need no simulator |
| Its parts | `Meaning`, which needs only Foundation and CryptoKit, and `Board`, with the connection, the live board and what is stored. They follow the Android packages of the same work, name by name, so that a change is easy to carry over |
| Screens | `mobile/ios/HighRaven`, in SwiftUI. The Xcode project is in git and has synchronized folders, so a new file does not change it |
| Libraries of others | None. The system has TLS, the Keychain, the camera and the hashes |
| Language | Swift 6 with its checks for data races. Warnings are errors |
| Bundle ID | `com.rangelreale.highraven`, as on Android and macOS. It cannot change later without losing what is paired |
| Signing team | In `mobile/ios/Local.xcconfig`, which git ignores |
| Version | From the repository's tag, worked out as on Android |

#### The first version for daily use

1. **The project:** an app that opens on Now and Views and says that it is not paired yet, with its icon. `mobile/ios/build.sh` tests `Core` and builds the app for the simulator, unsigned, and `task ios` runs it. CI has a job on macOS that runs only for this folder, `tests/cases` and `resources/icons`, as the component `ios` in `.github/personal-rules.yml` and `ci.yml`. **Built** (December 2026): it says so on Now and on Views. It was installed and started on a real iPad with iPadOS 17. CI's job passed on GitHub's runner on 2026-12-23, in 11 minutes.
   - **Xcode:** the job uses GitHub's runner `xcode-27`, as `macos-26` has no Xcode after 26. So the app is made with one main version everywhere. The project's format and the tools of `Core` are those of Xcode 26, with which nobody has built it.
   - **The app's own tests** are in `HighRavenTests`, and `build.sh` runs them in a simulator that it makes and deletes. The simulator gives the Keychain only to an app with a signature, so `build.sh` signs it without a certificate.
   - **The tests of `Core`** find `tests/cases` with `SharedCases`, in `Core/Tests/Support`. They also fail when `Meaning` imports more than Foundation and CryptoKit, or `Board` a toolkit for screens.
   - **The icon** is `AppIcon.icon`, a file of Icon Composer with the shapes of `AppPicture.cpp` as SVG. The system makes its tinted and clear looks.
   - **The version** comes from `VERSION`, which `version.sh` turns into Xcode's settings. A prerelease has the build number of its version. The whole text, such as 1.2.3-rc.1, is `HighRavenVersion` in the `Info.plist`.
2. **The meaning:** the wire types, filter, groups, order, texts, links, pairing number, tasks, feed and hours. The tests run every file of `tests/cases`, those of `mobile` too, and refuse a key that they do not know. **Built** (December 2026): the module `Meaning`, with the names of the Android package, and its tests in `MeaningTests`. The app with it runs on a real iPad with iPadOS 17.
   - **Three types have other names,** as Swift, SwiftUI or the system's headers use those of Android: `OwnCategory`, `SessionTask` and `SavedView`. `NoticeText` is here too, not with the notifications.
   - **The JSON reader** is its own, in `JSON.swift`. `JSONSerialization` refuses a whole answer for half an emoji in one text, and of two equal keys it keeps the first. Qt and Android keep the last. A view's settings keep what was read in `stored`, and write it back.
   - **Times** are an `Instant`, in whole milliseconds, and days a `LocalDate`. No text comes from a formatter, a calendar or a locale of the system, and a test looks for those. Only the values in a filter's form are in the order of the user's language.
   - **A new file of cases** needs a suite in `MeaningTests/Cases` and a place in the list of `SharedCasesTests`, which fails without it.
3. **The connection and pairing:** the client that accepts one key, the live stream, the last copy on disk, the scanner, the digits, a typed address, and the list of collectors. From the [checks](platforms.md#ios):
   - both forms of the server trust challenge are answered, the session's and the task's, as `bytes(for:)` uses the second;
   - the stream's own time limit is longer than the 25 s between the collector's comments;
   - an address is tried before a name, and once more when the app becomes active, since the first tries fail while the question for the local network is open;
   - the network's path is followed, and may change several times within seconds;
   - the stream ends when the app leaves the screen, and a new one starts when it comes back.

   The token is in the Keychain, for this device alone. The Keychain can outlive the app, so a new installation first deletes what an old one left. The last copy is left out of backups.

   **Built** (December 2026): the module `Board`, and in the app the pages for pairing, scanning and the collectors, with what stands between the board and its collector above Now and Views. Pairing, the stream, a lost connection and removal were tried in the simulator against a real collector. On a real iPad with iPadOS 17, pairing by scanning the code worked, with Allow as the answer to the system's question for the local network. The app also came back after Wi-Fi was off, after the collector was restarted, and after the iPad was locked and unlocked. What was not tried there is a refusal of the local network, pairing by a name, and scanning with the iPad turned, in split screen or without the permission for the camera.
   - **The screens see only `SessionBoard`.** `LiveBoard` is the real one, and `SampleBoard` has invented data. `CollectorList` and `PairingDesk` are the other two that a screen reads. Android's `Board`, `Link` and `KeyLost` are `SessionBoard`, `LinkState` and `tokenLost` here, as SwiftUI and the module have two of those names.
   - **One connection is one queue.** `Following` takes what the stream, the loads and the network say one by one, on the main actor. JSON is read away from it.
   - **A change of the network** gives up the connection and the client with it, and connects at once.
   - **What was not reached is tried once more** when the app becomes active. A pairing that had begun is not, as each start costs the collector one of its few tries.
   - **A list of collectors that cannot be read** is read again when the app becomes active, and is not written over. Only when there is no file are the tokens of an old installation deleted.
   - **The tests** run a TLS server of their own in `BoardTests/Fake`, which counts the bytes of a request that reach it. The tests of the Keychain are with the app's own, as those of `Core` would use the Keychain of the person who runs them.
   - **To look at a page** without a collector, start a debug build with `-sample <name>`. The names are in `Sample.swift`.
4. **Now, the first view and the details,** in the phone's layout and in **browse**. "By project" has its rows and groups, with the pills and their icons. The icons are SVG paths, which SwiftUI cannot read, so `Core` reads them, arcs too. Browse keeps the view, the selected session and the place in the list when the iPad turns or its window changes.

   **Built** (December 2026): the pages are in `HighRaven/UI`, and the rules and what is kept are in `Core`. Now and "By project" showed what a real collector says of 40 invented sessions, in the simulator. On a real iPad with iPadOS 17, a long list in "By project" did not jump back when it was scrolled quickly. The selected session and the place in the list stayed when the iPad was turned upright. A card in Now did not move under a finger while sessions changed. Split screen and a larger text size looked good. **Open in Claude**, without the Claude app, opened claude.ai in the default browser, which was not Safari. VoiceOver, 600 sessions and the menu of a group were not tried there.
   - **What both layouts share** is in `BoardParts`: the board, `BoardLook` (where one is), `SessionDesk` (the open session), `ViewList` (`views.json`), `LayoutDesk` (`layouts.json`) and `AppSettings` (`settings.json`). `Shell` chooses the layout, and `Browse` has the widths.
   - **A notification opens a session** with `AppModel.open`, also one of another paired collector. The details then offer to show that collector.
   - **The menu of a session** has its places: `SessionButton`, which is every card and row, and the toolbar of `SessionPage`.
   - **A list is a `ScrollView`, not a `List`,** as a `List` does not say which row is at its top. `KeptScroll` keeps that row, and `TouchWatch` holds changes back while a finger is on the list.
   - **The icons** come from `resources/icons/icons.tsv`, which the project takes from there. `pathSteps` in `Meaning` reads their paths, and a test reads all of them.
   - **Session layouts** are under **Collectors**, and the form of a view leads there too.
5. **The notifications,** while the app is open: asked for once after the first pairing, one for each session, and gone when the matter is settled. A tap opens the details, and so does the link in ntfy's message. The app says plainly that nothing comes while it is closed, and that ntfy can do that. The licenses are here too.

   **Built** (December 2026): what shows and what is settled is in `Core`, as `NoticeDesk`, `NoticeMemory` (`notices.json`) and `isSettled`. The app has `SystemNotices`, which is all that asks the system, and the pages for the question, the notifications and the licenses. It was tried in the simulator of an iPhone with iOS 27.0, against an invented collector: the question after the first pairing and not after the second, a notice over Now and over another session, one that takes the place of the one before, and one that goes when its matter is settled, also while the app was away. A notice and a link opened the right session with the app open and closed, one of another collector offered to show that one, and bad links did nothing. On a real iPad with iPadOS 17, **Open the settings** led to the app's page. A notice first came there without a banner while the app was open, and a list froze after a touch: [both were faults with that version](platforms.md#ios). With both mended, the banner of a real question showed over the open app, and its row went on once it was answered on the computer. ntfy's own app was not tried.
   - **The desk does one thing after the other:** it shows what came, and then takes back what is settled, at most once a second. So nothing is taken back while a newer notice takes its place.
   - **A failed check that the session's [work](protocol.md#work) does not tell of** stays until a newer notice, the session's end or the next start of the app: one of a tag, or one that is not required. Without that it would go in the moment it comes, as the work is the only sign that a trouble is over.
   - **A tap can come before the app has started,** or just before it is in front. `SystemNotices` keeps it until the app can open the session, and coming back after a long time does not close that session again.
   - **A link is untrusted,** as any app and any web page can open one. It opens the details of a session and does nothing else, and nothing at all while a pairing runs. `OpenedLink` refuses an ID that is too long, or that has control characters in it, and the ID is one part of a path, whatever is in it. The link names no collector, so it means the one that shows.
   - **A device that was paired before this version** is not asked. The permission is under **Collectors > Notifications**.
   - **The licenses** are the repository's `LICENSE` and `licenses/icons.txt`, which the project takes from there. A library of others would need its license in `LicensesPage`.
6. **The release:** `package.sh` makes `highraven-<version>-ios-unsigned.ipa`, and a job without secrets attaches it to each release. [install.md](install.md) says how to sign and install it, how to install from Xcode instead, and how to set up ntfy. An app signed with a free Apple account runs for 7 days, with a paid one for up to a year.

   **Built** (December 2026), and not yet run by a release. A file from `package.sh` was signed by hand on a Mac with the steps of install.md, and got the same entitlements as a build from Xcode. Such a file (1.2.1-rc.1) was then installed on a real iPad with iPadOS 17, over the build from Xcode with the same profile. It opened and was still paired.
   - **`check.sh`** refuses a file for the simulator, of a debug build, of another version, with a signature or a profile, or with a path of the computer that made it.
   - **The job `ios`** of `release.yml` runs `build.sh`, then `package.sh`. It has no secrets and may only read the repository. A release waits for it as for every other system, and is not published when it fails.
   - **A preview** that uses `Sample` stands in `#if DEBUG`, or no release build compiles. CI's job for the iOS app makes the file too, to find that before a release.
   - **The Keychain** belongs to the profile's prefix and the bundle ID together ([seen](platforms.md#signing-for-iphone-and-ipad)), so a release's file stays paired over a build from Xcode when both have the same prefix, as they do with the same profile.

Done when every shared case passes; when Now and "By project" show on the iPad what the Android app shows of the same collector; when a server with another key gets 0 bytes of a request; when a session stays selected from full screen to split screen and back; and when a day of use on the iPad needed no restart.

#### The rest

7. **Changing a session:** Archive with its Undo, Category, and **Customize Pills**, in the menu and with a long press.

   **Built** (December 2026): [as described above](#a-session). The rules are in `Core`: `SessionMarks`, which has the names of Android's, `SessionMenu` and `PillForm`. The menu is in `UI/SessionMenu.swift`, and its pages are in `MenuSheet.swift` and `PillPage.swift`. The rules and the connection were tried on a Mac against a real collector with invented sessions: each change arrived and came back, and with the collector stopped each one failed and said so. The pages were drawn by the app's tests. The user tried the menu on a real iPad with iPadOS 17 and says that it works. Not every part of it was reported on.
   - **The menu is the system's,** for a long press and for the button in the details. VoiceOver has the same lines as actions of the row, while there is a connection.
   - **Category and Customize Pills open a page,** as a menu has no room for what they say. `MenuDesk` has the page that is open, so it stays when the layout changes. It closes when another collector shows or a session is opened.
   - **Customize Pills** goes back to the list of the session's pills after Save, so that several can be changed. A refusal is said on the page, and what was chosen stays.
   - **The message after a change** is the app's own, as iOS has none: 10 seconds at the bottom of the page, and with VoiceOver until it is closed.
   - **A list holds still** while one of its menus is open, as under a finger (`Touch`).
8. **Views of one's own:** adding, renaming, moving, duplicating and deleting them, with the form for the sessions' filter, groups and order. In browse they are in the first column.

   **Built** (December 2026): [as described above](#views), with the names, choices and defaults of the desktop. For every shared case of a view, a test begins with a new view and taps its way through the form's rules to the same list. Left out are the two cases that both ask for a value and leave it out, which the desktop's form cannot make either. The app's tests draw the pages in both layouts, and they were looked at in the simulator. On a real iPad with iPadOS 17, the user found that renaming, moving, duplicating and deleting a view work, and turning the iPad with the form open. So does a swipe to the next view in split screen that begins on a session.
   - **`ViewDesk`,** in `Core`, makes every change of the views and has the page that is open, so it stays when the layout changes. After the view that shows was deleted, the one that takes its place shows, or the one before it.
   - **Session layouts** came later, with [M24](milestones.md#m24-session-layouts-on-phones-and-tablets) (December 2026). `LayoutList` reads and writes `layouts.json`, in the same way as `views.json` (`KeptFile`). `LayoutDesk` makes every change, and the pages are in `UI/LayoutsPage.swift`.
     - **The preview stands beside the choices** when the page has 640 points or more, which it has on an iPad. A sheet is narrower since iPadOS 18, so there the page asks for a wide one.
     - **"All" branches,** which only the desktop offers, shows as "At most" with 5. It is kept until another choice is made.
     - **With VoiceOver** the actions of a view's tab have one **Layout…**, which opens the form at that row.
   - **A type of view** is a case of the enum `ViewType`, in `UI/ViewTypes.swift`: its name, its symbol, its settings, their form and what it shows. A new case does not compile until it has all of them. The page for a new view asks for the type.
   - **`FilterForm`** has the two tabs of the filter that every type has, and takes a third one from the type.
   - **A form changes its settings through a `Binding`** that reads what is stored each time, so two quick taps both count.
   - **What a page does not say:** a change that could not be stored is said once the page is closed, as nothing can be shown over it.
   - **The form and a half-written name do not come back** when the system ended the app meanwhile, as they do on Android. Each change of the form was stored at once.
   - **On a phone** `ViewTabs` has the tabs, and `SwipeWatch` tells of a swipe to the next one. Only the view that shows exists. A menu closes after each step of a move, unlike Android's.
9. **The other types:** activity, notifications and hours, each with its settings.

   **Built** (December 2026): [as described above](#views), with the texts of the Android app. The tests lead each form from a new view to the settings of the shared cases, a tap or a number at a time, and compare what is then asked of the collector. On a real iPad with iPadOS 17 and a real collector, the user found that all three work.
   - **Activity and notifications** are one list, in `UI/FeedView.swift`. `FeedDesk`, in `Core`, loads it, with Android's pages and limits.
   - **Hours** are in `UI/HoursView.swift`, with `HoursDesk` in `Core`. The day is chosen from a menu of the system. The form has one tab of its own, **Time and view**, where Android has two.
   - **A desk works only while something follows it,** which the view does in a `task`. Two columns with the same list, or a form over its view, share one desk and so ask once.
   - **The place in a list** of what happened stays when its top row goes, as the start of a turn does when it ends: the next row that is still there takes its place (`Jump` in `UI/Moment.swift`).
   - **What an entry opens** needs only the session's ID. The details say when the collector does not know the session any more.
10. **Board,** with its setting that keeps the screen on. The plan was to measure the charge that it costs, too. The user decided on 2026-12-24 to finish V4 without that. How to measure it: an hour each with the board open and still, with the board open and sessions changing, and with the screen on without the app.

    **The layout is built** (December 2026): [as described above](#tablet-board), in `UI/BoardLayout.swift`, with its columns in `BoardChoice` in `Core`. The energy that it uses [is not known](platforms.md#not-tried-yet).
    - **How much it draws** was counted in the simulator, with three columns and 600 sessions. In a minute without a change nothing was drawn, but for the times once a minute. With two changes a second, each one drew the row of its session in the columns that show it, and none when it was off the screen. `BoardLayoutTests` keeps it so.
    - **A row compares what it shows** (`Equatable`), or each change would draw every row of every column. [The first seconds of a process are different](platforms.md#ios).
    - **On a real iPad with iPadOS 17** and a real collector, the user found that these work: the board coming back after a restart, the swipe between columns that begins on a session, changing the columns, closing the details, a tap on a notification while the board shows, and a row that changes when its question is answered on the computer. With **Keep the screen on** the screen stayed on past its time, and went dark again in browse, with another app in front and with the setting off.

Done when every setting of a desktop panel, of each type, gives the same list on the iPad.

#### On the iPad

These need the real iPad, unlocked and on the network of a collector. Each belongs to the step that builds it:

| Step | What to try |
|---|---|
| 1 | The app installs and starts on iPadOS 17 |
| 3 | Scanning a code, the question for the local network, and refusing it. A collector that is off, and Wi-Fi off and on |
| 4 | Turning the iPad, split screen, large text and VoiceOver. **Open in Claude** without the Claude app. With it, that needs a device with a newer system, as the app does not support iPadOS 17 (said by the user, not looked up) |
| 5 | A notice while the app is open, a tap on it, and a tap on one of ntfy with the app closed. The iPad locked, and away for longer than 10 minutes |
| 6 | The release's file, signed and installed over the one from Xcode, still paired |
| 10 | The energy, not measured yet |

### V5 Android, wide

Browse, board, and moving between the layouts as the window changes, as V4 settled them, in the emulator.

The two apps were compared on 2026-12-24, from their code. These layouts, with what belongs to them, are all that the iPad has and Android lacks. Suggested order, not decided yet:

1. **Browse.** Today the details of a session replace the whole screen (`Over.Session` in `ui/App.kt`). Here they have to stand beside the list, which the board needs too. Views can then be dragged to another place in the first column, as on the iPad. Until then their menu moves them.
2. **Board,** with **Keep the screen on**. `KeepScreenOn` in `ui/Parts.kt` already does this while pairing and scanning.

Still open:

- **The width from which browse shows.** [Screens](#screens) says 600 dp, but on iOS two columns needed 735 points. Try a phone held sideways, which can be wider than either and has little height.
- **Whether the phone's layout gets Keep the screen on too,** for a phone on a stand. The iPad has it in browse and on the board.

## Not in the first version

- A web page.
- Answering a question, or controlling a session in any other way.
- TestFlight and the App Store. The app's code is under the MIT License, which does not stand in their way.
- Push of our own, widgets, Live Activities, and watch apps.
- Syncing views, or taking them from a desktop dashboard. The shared format keeps both possible.
- Managing categories, machines or the collector.
- [Computer load](protocol.md#computer-load), which is for the desktop alone. A viewer may not read it, and its stream never says it.
