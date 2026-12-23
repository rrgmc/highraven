- ios: the CI job never built or ran the menu of a session. Look at `SessionMarksTests`, `SessionMenuTests` and
  `PillLookTests` of `Core`, and at `SessionMenuTests` and `ScreensTests` of the app.
- manual: nobody has used the menu by hand, neither in a simulator nor on a device. Try a long press on a card, a
  short row and a row of a view, and the button in the details, in the phone's layout and in browse.
- manual: Archive with Undo, a category set, changed and cleared, and each choice of a pill, in the app with a real
  collector, and with the collector stopped. Only `Core` was tried so, on a Mac.
- manual: a card stays where it is while its menu is open and the sessions change, and the list goes on when it
  closes. Look at `hasOpenMenu` in `Moment.swift` when it does not, first on iPadOS 17.
- manual: a link for pairing and a tap on a notice while the page of the menu is open: the page makes room.
- manual: the menu and its pages with the largest text size, in light and dark. The message at the bottom must not
  cover the tabs, nor the keyboard of the search.
- manual: VoiceOver has the lines of the menu as actions of a row, once each, and reads the message after a change,
  which then stays until it is closed.
