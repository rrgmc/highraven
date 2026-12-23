- windows: `tests/support/VirtualTime_windows.cpp`, which puts the test's time in front of Qt's Windows event
  dispatcher, was never compiled. Look at `tst_virtualtime`, `tst_httplimits` and `tst_collectorwatch`; the last two
  worked there before.
- linux: `VirtualTime` uses `QEventDispatcherUNIX` there, where a program without windows can have GLib's. Look at
  the same three tests.
- sanitizers: `SteadyClock` can be asked from any thread and was not run under the thread sanitizer. Look at the
  same three tests.
