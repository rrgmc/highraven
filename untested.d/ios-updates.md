- ios: the CI job never built or ran the check for updates. Look at `ReleaseTests` and `UpdatesTests` of `Core`, and
  at `AppModelTests` and `ScreensTests` of the app.
- manual: how **Collectors > Updates** and the notice over the board look, on an iPhone and an iPad, in dark and with
  the largest text. No simulator was looked at: only the app's tests drew the samples `updates`, `updatesNone` and
  `updateNotice`, and nobody saw them.
- manual: a tap on **Later** and on **Open its page** in the notice, and that a link which opens pairing while the notice
  shows does not count as an answer to it.
- manual: a check against GitHub itself. No release has an `update.json` with an entry `ios` yet.
- manual: VoiceOver on the page, also that it says what came of **Check now**.
