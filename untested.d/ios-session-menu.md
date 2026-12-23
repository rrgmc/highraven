- ios: the CI job never built or ran the menu of a session. Look at `SessionMarksTests`, `SessionMenuTests` and
  `PillLookTests` of `Core`, and at `SessionMenuTests` and `ScreensTests` of the app.
- manual: the user tried the menu on a real iPad with iPadOS 17 and says that it works, but not which parts were
  tried. Still to be confirmed one by one: the button in the details, the phone's layout, each choice of a pill, and
  a change without a connection. When a list does not go on after a menu closes, look at `hasOpenMenu` in
  `Moment.swift`.
- manual: a link for pairing and a tap on a notice while the page of the menu is open: the page makes room.
- manual: the menu and its pages with the largest text size, in light and dark. The message at the bottom must not
  cover the tabs, nor the keyboard of the search.
- manual: VoiceOver has the lines of the menu as actions of a row, once each, and reads the message after a change,
  which then stays until it is closed.
