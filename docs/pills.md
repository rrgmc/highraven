# The looks of pills

The agent, project, machine and account of a session are [pills](design.md#a-sessions-line) with their full names, which take much of a line. A **look** gives one of them an icon of my choice, and a short text or none in place of the name.

## What a look is

| Part | Values |
|---|---|
| what it is for | a field (`agent`, `project`, `machine`, `account`) and its value as the filters have it: `claude`, `example/shop`, `laptop`, `work` |
| `icon` | an ID of the [icon set](#the-icon-set), or none for the field's own icon |
| `shows` | `name` (the full name), `text` (a short text of at most 24 characters) or `icon` (the icon alone) |
| `text` | the short text |

```json
{"field": "machine", "value": "laptop", "icon": "lucide:laptop", "shows": "text", "text": "Lap"}
```

- **It goes by the name, not by an ID,** as groups and filters do. Two accounts with one name are one pill, and have one look. A machine that gets another name starts without a look.
- **The tooltip keeps the full name,** whatever the pill shows. So do the filters, the group headers, the notifications' texts and the quiet columns of Activity and Hours.
- **Nothing changes without a look.** The icons of the agents stay our own drawings: a maker's logo shows only where I chose it.
- **An icon that this version does not know** shows as the field's own, and the look keeps it. A short text that is empty shows the name.
- **A line icon takes the field's colour,** and a logo its own, or the field's where it would hardly show on the pill.
- **A column is as wide as its widest pill,** so one machine without a look keeps the column wide.

## Where looks are kept

**At the collector,** as [the names of accounts](collector.md#accounts) are, so that one choice shows on every computer and phone. A secondary copies them from its primary, and changes none.

- **[`PUT /looks`](protocol.md#looks)** changes one look. They are one entry of the table `settings`, as they are few and always read together.
- **A change reaches every window at once,** as `looks` in [the live stream](protocol.md#the-live-stream).
- **Customize Pills…** opens one window with every project, account, agent and machine, each with its pill as it will be (`ui/sessions/PillsDialog.h`). It is in the menu of the collector's button, of a session, of a group, and of the pills in the details window. From a session, its pills come first; from a group, its pill is selected.
- **It lists** what the sessions have, the archived ones too, and what has a look but no session any more, so that the look can be taken away.
- **OK saves what I changed,** one request for each pill. When some fail, the window stays open, says why, and keeps those marked as changed. Cancel drops the changes, and so does going on to another collector, which has looks of its own.
- **On a secondary** the window only shows the looks, and says where they are changed.
- **The pills of a notification** (`NoticeStrip`, on Windows) have the looks of the collector that the windows show, also when another collector sent it.

**On Android,** the project, machine and account have their looks too. The agent can have a pill there too, in a [session layout](mobile.md#a-sessions-row), and it goes by the look that the desktop gave it. The app does not offer to change that one yet, as no list shows the pill.

- **Customize pills** is in the menu of a session (`ui/PillPage.kt`), and a phone changes a look for everybody, as a computer does. It is not offered with a collector that has no looks.
- **A secondary's refusal** is said when I save, as the app does not know before that a collector is one.
- **There is no tooltip:** the details of a session have the full names, and TalkBack says them.
- **The icon set is the same file,** which the app's build copies. It is read when the first pill needs an icon, and the search finds what the desktop's does.

**On iOS** it is as on Android, in `UI/PillPage.swift`, with **Customize Pills…** in the menu of a session. It offers the agent's look too, as a layout can show that pill.

## The icon set

`resources/icons/icons.tsv` has general line icons (Lucide), and logos (Simple Icons, and a few of Lobe Icons). Their licences are in `licenses/icons.txt`. The set is favdir's, made from its `resources/actionicons/icons.tsv`:

```bash
python3 tools/icons/make_icons.py <favdir>/resources/actionicons/icons.tsv
```

Every shape is turned into SVG path data, which Qt and Compose both draw. A path begins with an absolute move, as the shapes of an icon are joined. Each line is one icon, with tabs between the fields:

| Field | What |
|---|---|
| ID | `lucide:laptop`, `brand:claude` |
| title | "Laptop" |
| colour | of a logo, as `RRGGBB`; empty for a line icon |
| keywords | for the search |
| rule | `evenodd`, or empty for `nonzero` |
| lines | path data drawn with a round pen 2 wide, in a box of 24 by 24 |
| fill | path data that is filled |
