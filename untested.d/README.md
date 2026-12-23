# What was merged without a test

No CI runs on a pull request into the integration branch, so what its author could not test is listed
here until something tests it. `/personal-rules:promote` reads these files to choose which systems CI
tests, and removes what it tests.

- One file for each pull request, named after its branch: `<branch>.md`. No file: nothing is left to test.
- One bullet for each gap, which starts with the system that would show a fault:
  `- windows: TestGuard_windows.cpp was never compiled. Look at every test that uses Program.`
- Systems: `linux`, `windows`, `macos`, `android`, `ios`, `sanitizers`, the name of another component,
  or `manual` for what only a person can check, such as a real phone.
- Say what was not tested, and which tests or files to look at. A system that the change cannot affect
  gets no bullet. Every promotion tests Linux, so `linux` is only for something particular to look at.
- Tested it since? Delete the bullet, or the file with its last one, in the change that says so.
