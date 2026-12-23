- windows: `UpdateNotifier.cpp` and the fetched `shared::update_check` were never compiled there. Look at
  `tst_updatenotifier`.
- manual: the notice on a real desktop, also after the window was hidden in the tray, and on a real phone.
- manual: after the first release with `update.json`, that Help > Check for Updates… and Collectors > Updates read it.
- ios: the app does not check for updates yet. It must take over `docs/mobile.md`, "Updates", and the rules in
  `updates/Release.kt` with their tests. `release.yml` then needs a line for its file.
