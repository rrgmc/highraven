- windows: `ToastSetup.cpp`, `Notifier_windows.cpp` and `tst_toastsetup` were never compiled with **Open in Claude**.
- manual: on Windows, a right click on a notification has **Open in Claude**, the toast is no higher than before, and
  the entry opens the session in Claude.
- linux: `Notifier_linux.cpp` was never compiled with the action.
- manual: on a Linux desktop, the notification has **Open in Claude**, which opens the session, and a plain click still
  opens High Raven.
