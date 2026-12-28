# Flaky tests: review against Qt's advice

Status: review of commit `73750dc9` of `next`, written 2026-12-25, before anything in it was changed. Later cases are in [Since this review](#since-this-review). A flaky test fails now and then with the same code.

The question: do two pages of Qt hold a fix for our flaky tests that we missed?

- [Qt Test Best Practices](https://doc.qt.io/qt-6/qttest-best-practices.html), "the guide"
- [Fixing a flaky test, how hard can it be?](https://www.qt.io/blog/2017/05/12/fixing-a-flaky-test-how-hard-can-it-be), "the blog post", from 2017

## In short

- **No general fix was missed.** Most of the advice is followed already. The guide itself has no general solution for timers.
- **Neither page had been compared with our tests before.** The work on virtual time ([pull request 191](https://github.com/rrgmc/highraven/pull/191)) used one point of the guide. There is no trace of the blog post.
- **Five gaps remain**, all small: [what to do](#what-to-do) lists them.
- **Two failures have no known cause**: `tst_pinnedclient_openssl` and `tst_machinepairer_openssl`, once each.

## How this was checked

- The code of the tests was read and searched. No test was run for this review.
- The logs of 26 runs of CI, releases and sanitizers from 2026-12-23 to 2026-12-25 were searched for failed tests, also those that passed on the second try.
- A risk marked "from reading" was not reproduced.

## The advice, and what we do

| Advice | From | Here |
|---|---|---|
| Wait for a condition, not for a fixed time | guide | Mostly. 1,649 lines use `QTRY_*`, with the limits of `support/Wait.h`. [55 fixed waits](#fixed-waits) remain. |
| Mind that `QTRY_*` evaluates its expression more than once | guide | [A gap](#a-condition-that-holds-only-for-a-moment) |
| Restore global state also when a check fails | guide | [Partly](#environment-variables) |
| Fail on unexpected warnings (`QTest::failOnWarning`) | guide | [2 of 219 test files](#warnings) |
| Do not compare pictures pixel by pixel | guide | Followed. A few tests look at the colors of something that they drew themselves. |
| Keep GUI tests off a display in use | guide | Followed: every test runs with `QT_QPA_PLATFORM=offscreen`. |
| Use no resource outside of the test | guide | Followed for the network: servers are fakes on this computer. Some tests start real programs, on purpose. |
| Repeat a test until it fails | blog post | Done for the fixes in pull requests [108](https://github.com/rrgmc/highraven/pull/108), [124](https://github.com/rrgmc/highraven/pull/124) and [130](https://github.com/rrgmc/highraven/pull/130), with load, which the blog post does not add |
| Record which tests fail over time, and start with the worst | blog post | [Not done](#a-record-of-failures) |
| Do not let a skipped test hide a real fault | blog post | The 27 lines with `QSKIP` name a limit of a system or of the computer, or an earlier failure. The second try of CI can hide a fault in the same way. |

The blog post's flaky test showed a fault in Qt, not in the test. That happened here too: pull request 124 fixed a search for a moved collector that waited 84 s after one lost answer.

## What failed in CI

12 of the 26 runs ran tests and succeeded. None of them needed a second try. In 6 runs a test failed. The other 8 ran no tests, or failed for another reason, such as a compiler warning.

These failures were about timing:

| Test | What happened | State |
|---|---|---|
| `tst_scriptedday`, `theMachineSleeps` | [The condition held after 30 ms, and no longer when it was checked again](https://github.com/rrgmc/highraven/actions/runs/51797917452) (thread sanitizer) | `f55a0c4b`, on the branch of the open promotion, waits for the hook's effect first. The cause is likely, not proven. |
| `tst_attentionpanel` | The test read the list before the list had heard of the change | Fixed in `a40f64f3` |
| `tst_sessionpages` | On Windows a new web profile started while the old one still had its cookies open | Fixed in `a40f64f3` |
| `tst_httplimits`, `endsAnIdleStranger` | The test moved the virtual time while TLS was still being set up. It [stopped the release of 1.3.0](https://github.com/rrgmc/highraven/actions/runs/51425965918). | Fixed in `5b88bc9f` |
| `tst_pinnedclient_openssl`, `asksAndGetsJson` | ["no answer in time"](https://github.com/rrgmc/highraven/actions/runs/51418601090), once on Windows. The second try passed. | Cause unknown. It passed in the 11 later runs on Windows that were checked. |
| `tst_machinepairer_openssl`, `pairs` | No number to compare after 30 s, in the same run. The second try passed. | The same |

The rest were not about timing: no font or no Qt found on Windows, sizes in pixels, a file that was still open, and an empty value that a test read (`tst_sessionrows`). `tst_listlayouts` found a fault in the product, memory used after it was freed, which `39edb738` fixed.

## Since this review

### `tst_httplimits`, `takesALargeBodyOnlyWithAToken`

Seen once on 2026-12-28, in one of three full runs of `task test` on a loaded Mac: `connectionCount()` stayed at 1 for the 30 s of the wait, where the test expected 0. Alone, the test passed.

**The cause is in Qt's client (6.10.3), and in the order of the test.** The collector refuses a large body as soon as it has read the head. The test sent four such requests one after another, with one `QNetworkAccessManager`:

1. Qt's client looks at an early answer only after it has handed the whole body to its socket. Then it closes the connection. On a loaded computer the last bytes, 48 KB at most, may still wait to be sent, so the socket stays in `ClosingState`.
2. The next request comes. The first connection is still closing, so the client opens a second one.
3. The first one finishes closing while the second one is still setting up TLS. The request still waits in the queue, so the client connects the first one again. It does not see that the second one is already on its way (`_q_startNextRequest()` in `qhttpnetworkconnection.cpp`).
4. One of the two gets the request. The other stays open and unused.

After the last request nothing used the spare connection any more. The warning `QIODevice::write (QTcpSocket): device not open` comes from the same late closing.

**The collector is not at fault.** It ends such a connection after 10 s, as that of any idle stranger. In this test the time stands still, so those 10 s never passed.

**How it was found.** Repeating did not show it: 240 runs under load passed, and so did more than 1,000 rounds of this step alone. A relay between the client and the unchanged server, which held bytes back, produced this order every time: one connection stayed, and it was gone once the test's time had moved by 11 s. The count and the warning are those of the failed run, whose log says nothing more.

**The fix:** the test waits for 0 connections after each request, so none starts while an older connection is closing. With the relay, that left no connection. A test that counts connections should not send a request with a `QNetworkAccessManager` while a refused one may still be closing.

### `tst_livestream`, `tellsAViewerWhatItMayRead`

It crashed once on 2026-12-28, under the thread sanitizer in CI. The likely cause, from reading: the test went through `ui.messages()` by reference and called `server.get()` in the loop. That call handles events, so a message that came meanwhile could move the list. The test now goes through a copy.

### `tst_sessionrows`, `reportedProgress`

It failed once on 2026-12-28, in the same run: `>28 min` was not in the row. The likely cause, from reading: the board's time stands still in this test, but the clock of the window goes on. The least time left is rounded down, so one second of delay made it `>27 min`. The test now gives half a minute more.

## The gaps

### A condition that holds only for a moment

`QTRY_VERIFY` first waits until its condition is true, and then evaluates it again for the result. If the condition has become false in between, the test fails at once. `support/Wait.h` then says "Waited 30 ms in vain", which reads like a wait that was too short.

The failure itself is useful: such a condition is not yet settled, and the test should wait for something that stays. Only the message misleads. `Wait.h` should say that the condition held after 30 ms, and then no longer.

This concerns mostly conditions that ask another program, as `isAllSent()` does. Each evaluation is a new question, and an answer that takes more than 2 s counts as "not sent".

### Fixed waits

55 lines in 25 files call `QTest::qWait`:

| Purpose | Lines | On a slow computer |
|---|---|---|
| To see that nothing happens | 45 | The check can pass although the code is wrong, as the wrong thing comes later. It does not fail without cause. |
| To let some time pass, or between two looks in a loop | 8 | No problem seen |
| Until nothing changes any more | 2 | The test can go on too early |

- **One can fail without cause, from reading:** `asksWhileItIsInUse` in `tst_usagewatch`. It moves the time by 3 h, waits 50 ms, and takes the number of readings then as final. A reading comes from a program that the test starts. If that takes longer than 50 ms, the reading is counted after the next wait, and the comparison fails. The test should wait until that program is done before it counts.
- **The other of these two**, `neverSeenToWait` in `tst_answeredapprovals`, then checks less than it means to, but does not fail.
- **The 45 are the weakest checks.** `staysFalse` ends as soon as the wrong thing happens, and says in the code what the wait is for. It is no safer on a slow computer, unless the test uses virtual time. Better still is to wait for a sign that the code has looked, such as a count of its looks, and then to check.
- **Virtual time** should suit `tst_forgepoller`, and perhaps `tst_collector`. Each waits 2.5 s for the first tick of a timer.

### Environment variables

These tests set a variable and remove it at the end of the function: `tst_hookjson`, `tst_codexadapter`, `tst_antigravityadapter`, `tst_repositories`, `tst_updatenotifier` and, on Windows, `tst_programchannel`. A check that fails returns before that, so the variable stays for the functions after it.

This does not make a test flaky. It can make other functions fail after the first failure, and so hide the cause. `TimeZoneOf` in `tst_viewcases` does it right: it restores the variable in its destructor.

### Warnings

Only `tst_claudehooks` and `tst_formats` use `QTest::failOnWarning`. A warning of Qt, such as a connection to a signal that does not exist, passes unseen in the others.

It cannot be switched on everywhere at once: `Wait.h` writes its own messages as warnings, and some tests expect others. It finds faults, but hardly any flaky test.

### A record of failures

When the second try passes, the run succeeds, and only its log says that a test failed. GitHub deletes logs after a time. So nobody knows how often a test fails, unless someone reads the logs, as for this review.

## What to do

In this order:

1. Fix `asksWhileItIsInUse`, after making it fail with a slower stand-in program.
2. Let `Wait.h` say when a condition held and then no longer did.
3. Look for the cause of the two OpenSSL failures: repeat both tests on Windows under load.
4. Go through the 45 waits for nothing, file by file, starting with the two of 2.5 s.
5. Move `TimeZoneOf`'s way of restoring a variable to `tests/support`, and use it in the six tests.
6. Let CI list the tests that passed only on the second try in the summary of the run.

`failOnWarning` everywhere is not worth the work for flaky tests alone.

## What stays

Some tests will always depend on timing in part: those with real programs, sockets, TLS or threads. The system decides when these run. Long limits make a false failure there rare, not impossible.
