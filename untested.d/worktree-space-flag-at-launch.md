- windows: the empty `followToCurrentSpace()` in `Desktop_windows.cpp` was never compiled.
- linux: the empty `followToCurrentSpace()` in `Desktop_linux.cpp` was never compiled.
- manual: on a Mac, start High Raven, go to another Space and click the Dock icon: the window comes to you. Only
  the flag on the window was checked, with a debugger. Also `task sanitize`, as `Desktop_mac.mm` changed.
