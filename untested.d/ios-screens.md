- ios: the CI job never built or ran the screens. Look at `ScreensTests`, which draws every page of `Sample` in two
  widths, and at `IconPathTests`, `ViewListTests` and `SessionDeskTests` of `Core`.
- manual: the lists on iPadOS 17: a long press on a group shows its menu, and 600 sessions scroll well.
- manual: VoiceOver on Now, "By project" and the details. Only the labels were read.
- manual: Open in Claude from a card and from the details with the Claude app, on a device with a newer system: the
  user says that the app does not support iPadOS 17.
- manual: coming back within 10 minutes and after longer, also when the system ended the app meanwhile.
