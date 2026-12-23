- ios: the CI job never built or ran the screens. Look at `ScreensTests`, which draws every page of `Sample` in two
  widths, and at `IconPathTests`, `ViewListTests` and `SessionDeskTests` of `Core`.
- manual: browse on a real iPad with iPadOS 17: three columns on its side, two upright, and the phone's layout in
  split screen. Turn it, and change the split, with a session selected and the list scrolled: the view, the session
  and the place in the list stay. Only iPadOS 27 was seen, in the simulator.
- manual: the lists on iPadOS 17: a card stays under the finger while sessions change, a long press on a group shows
  its menu, and 600 sessions scroll well.
- manual: the largest text size, and VoiceOver on Now, "By project" and the details. Only the labels were read.
- manual: Open in Claude from a card and from the details, with the Claude app on the iPad and without it.
- manual: coming back within 10 minutes and after longer, also when the system ended the app meanwhile.
