# The looks of pills

The agent, project, machine and account of a session are [pills](design.md#a-sessions-line) with their names, which take much of a line. A **look** gives one of them an icon of my choice, and a short text or none in place of the name.

## What a look is

| Part | Values |
|---|---|
| what it is for | a field (`agent`, `project`, `machine`, `account`) and its value as the filters have it: `claude`, `example/shop`, `laptop`, `work` |
| `icon` | an ID of the [icon set](#the-icon-set), that of [an image](#an-icon-from-a-file), or none for the field's own icon |
| `shows` | `name` (the name), `text` (a text of my own, of at most 64 characters) or `icon` (the icon alone) |
| `text` | my own text, usually a short one |

```json
{"field": "machine", "value": "laptop", "icon": "lucide:laptop", "shows": "text", "text": "Lap"}
```

- **It goes by the name, not by an ID,** as groups and filters do. Two accounts with one name are one pill, and have one look. A machine that gets another name starts without a look.
- **A project goes by its short name:** "shop" for `example/shop`, in pills, group headings, counts, filters, menus and **Customize Pills…**. The full name in a pill took much of the line, and the account is mostly the same. Who wants it in a pill writes it as the text, which has room for it.
- **The full name is in the tooltip** wherever the short one shows, so two projects of the same name can be told apart. They stay two in groups, filters and looks, which go by the full name. The details of a session have the full name, and the search finds it.
- **Nothing changes without a look.** The icons of the agents stay our own drawings: a maker's logo shows only where I chose it.
- **An icon that this version does not know** shows as the field's own, and the look keeps it. A text that is empty shows the name.
- **A line icon takes the field's color,** and a logo its own, or the field's where it would hardly show on the pill.
- **A column is as wide as its widest pill,** so one machine without a look keeps the column wide.

## Where looks are kept

**At the collector,** as [the names of accounts](collector.md#accounts) are, so that one choice shows on every computer and phone. A secondary copies them from its primary, and changes none.

- **[`PUT /looks`](protocol.md#looks)** changes one look. They are one entry of the table `settings`, as they are few and always read together.
- **A change reaches every window at once,** as `looks` in [the live stream](protocol.md#the-live-stream).
- **Customize Pills…** opens one window with every project, account, agent and machine, each with its pill as it will be (`ui/sessions/PillsDialog.h`). It is in the toolbar, in the **View** menu, and in the menu of a session, of a group, and of the pills in the details window. From a session, its pills come first; from a group, its pill is selected.
- **It lists** what the sessions have, the archived ones too, and what has a look but no session any more, so that the look can be taken away. An [old project](design.md#old-projects) without a look shows only when the search finds it.
- **OK saves what I changed,** one request for each pill. When some fail, the window stays open, says why, and keeps those marked as changed. Cancel drops the changes, and so does going on to another collector, which has looks of its own.
- **On a secondary** the window only shows the looks, and says where they are changed.
- **The heading of a project's group,** in a session list or in the [counts](design.md#session-counts), says what its pill says: my own text, else the short name, also for a pill that is an icon alone. The groups are in the order of what the headings say. The other fields keep their names there.
- **The heading of a group** has the icon too, when [the panel shows them](design.md#panel-types), or the [view on a phone](mobile.md#views).
- **A notification** has the looks of the collector that the windows show, also when another collector sent it, for [the picture of its project](design.md#what-a-notification-looks-like) (`NoticePicture`). So it is on the phones, with the looks of the collector that the app shows.

**On Android,** the project, machine, account and agent have their looks too. The agent's pill shows where a [session layout](mobile.md#session-layouts) has it.

- **Customize pills** is in the menu of a session (`ui/PillPage.kt`), and a phone changes a look for everybody, as a computer does. It is not offered with a collector that has no looks.
- **A secondary's refusal** is said when I save, as the app does not know before that a collector is one.
- **There is no tooltip:** the details of a session have the full names, and TalkBack says them. The page for a pill shows a project's full name under the short one.
- **The icon set is the same file,** which the app's build copies. It is read when the first pill needs an icon, and the search finds what the desktop's does.

**On iOS** it is as on Android, in `UI/PillPage.swift`, with **Customize Pills…** in the menu of a session. It offers the agent's look too, as a layout can show that pill.

## In filters

**A value in a filter has the icon that it has in the rows** (`ui/rows/FilterIcons.h`): in the [quick filters](design.md#quick-filters), in the form of a panel and of a dashboard, and in the line that shows another filter there.

- **Projects, accounts, agents and machines** have the one that I chose, or else the field's own. The text stays the name, as a filter goes by it.
- **Levels, switches and "Active now"** have those of their menus and buttons.
- **Statuses and categories** keep the dot in their color, and "No project" has nothing.
- **The tick or the cross of a choice** goes before the icon, which stays.

## An icon from a file

The icon of a pill can be an image of my own, such as a project's logo. **Customize Pills…** has two buttons for it, beside the one for the icon set:

- **Image File…** takes any image: PNG, SVG, ICO, ICNS, WebP, JPEG, GIF, BMP, and Android's vector drawables and adaptive icons. An SVG shows without what it names in other files, which are never opened (`ImageFile` in `src/ui/style`).
- **Find in Folder…** asks for a folder and lists the images in it that look like its icon, the likeliest first. It has favdir's rules (`ui/style/IconFinder.h`): files named like `icon`, `logo`, `favicon` or the folder, files in folders named that way, and an Android app's `ic_launcher`. It goes a few levels deep, and skips hidden folders and those of builds and dependencies.

For a project with a session on this computer, both begin in its folder.

- **The UI converts it once,** into a PNG of 128 by 128 pixels, with clear bars where it is not square. The file is not needed any more, and its path is not kept.
- **It is a part of the look** (`image`), so it goes wherever the looks go: to every window, and to a secondary. `icon` is then `image:` and the start of its hash.
- **The collector only looks at its first bytes and its size,** as it has no code for images. All images together may have 2 MB, since the looks are always sent whole. That is over 100 icons.
- **The phones show it too** (`PillImage`, in both apps), and check that it is what its ID says. An image can only be chosen on a computer. A look that is changed on a phone keeps its image: the phone sends the ID alone, as the collector knows the image by it.

## The icon set

`resources/icons/icons.tsv` has general line icons (Lucide), and logos (Simple Icons, and a few of Lobe Icons). Their licenses are in `licenses/icons.txt`. The set is favdir's, made from its `resources/actionicons/icons.tsv`:

```bash
python3 tools/icons/make_icons.py <favdir>/resources/actionicons/icons.tsv
```

Every shape is turned into SVG path data, which Qt and Compose both draw. A path begins with an absolute move, as the shapes of an icon are joined. Each line is one icon, with tabs between the fields:

| Field | What |
|---|---|
| ID | `lucide:laptop`, `brand:claude` |
| title | "Laptop" |
| color | of a logo, as `RRGGBB`; empty for a line icon |
| keywords | for the search |
| rule | `evenodd`, or empty for `nonzero` |
| lines | path data drawn with a round pen 2 wide, in a box of 24 by 24 |
| fill | path data that is filled |
