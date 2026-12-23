- windows: `tests/support/TestGuard_windows.cpp` and `Program::endAsACrash` in `Program_windows.cpp` were
  never compiled. Look at `endsHoweverItsTestEnds` in `tst_collectorstarter`, and at every test that uses
  `Program`.
- linux: the guard (`GuardProgram_posix.cpp`, `GuardMark_linux.cpp`) was never built or run there. Look at
  `tst_collectorstarter`, and at tests that end without a result.
- sanitizers: the guard starts a program beside each test that uses `Program`, and ends processes by the
  mark in their environment. Look at `tst_collectorstarter` and `tst_programs`.
