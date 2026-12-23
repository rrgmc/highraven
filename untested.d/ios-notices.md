- ios: the CI job never built or ran the notifications. Look at `NoticeDeskTests`, `OpenedLinkTests` and
  `SettledTests` of `Core`, and at `SystemNoticesTests` and `AppModelTests` of the app.
- manual: on a real iPad with iPadOS 17: the question after the first pairing, a notice while the app is open, a tap
  on it, and that it goes once the session goes on. Only iOS 27 was seen, in the simulator.
- manual: on that iPad, whether **Open the settings** on the page **Notifications** leads to the app's own page. That
  of the local network [did not](../docs/platforms.md#ios). The way there is in words too.
- manual: a tap on a notice of ntfy, with the app closed and open. Only the link in it was opened, with `simctl`.
- manual: a locked iPad with a notice on it, with **Show Previews** on and off, and a tap on it there.
- manual: a tap on a notice after the app was away for longer than 10 minutes. Only a test covers it.
- manual: VoiceOver on the pages of the notifications and of the licenses. Only the labels were read.
