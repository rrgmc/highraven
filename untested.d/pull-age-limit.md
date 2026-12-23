- windows: the limit on old pull requests was never built there. Look at `tst_sessionrows`
  (`leavesOutOldPullRequests`, `activeRepositories`, `heights`).
- manual: that a row gets shorter by itself when the time takes away its last pull request, as
  `RowListView::showTimeAgain` has no test.
