# Building High Raven

To use High Raven, [install a release](install.md) instead. To work on it, read the [design](design.md) first, then the current step in the [milestones](milestones.md).

## The desktop apps and the collector

They need CMake 3.25, a C++20 compiler (Visual Studio 2022, Xcode, or gcc) and [uv](https://docs.astral.sh/uv/), which the setup script uses to download Qt 6.10.3 into `$QT_ROOT`, or else into `.qt/`.

```sh
scripts/setup.sh        # on Windows: powershell -File scripts/setup.ps1
cmake --preset macos    # or windows, linux
cmake --build --preset macos
ctest --preset macos
```

With [go-task](https://taskfile.dev), `task test` does all of it, and `task run` starts a test copy that keeps its files in the build folder. `task linux` builds and tests in a Linux container for the computer's own processor, and `task linux-package` makes the Linux archives in one.

The dashboards come from a [library with a repository of its own](design.md#the-dashboards-as-a-library). To build with a checkout of it in place of its release, such as to try a change in both, name the folder when you configure:

```sh
cmake --preset macos -DFETCHCONTENT_SOURCE_DIR_MIRANTE_DASHBOARD=<your checkout of mirante-dashboard>
```

To go back to the release, configure with `-UFETCHCONTENT_SOURCE_DIR_MIRANTE_DASHBOARD`.

When Claude Code sessions build in several worktrees at once, they can take turns: `/personal-rules:build-queue on`, a command of the plugin [personal-rules](https://github.com/RangelReale/personal-ai-rules), turns that on for your computer. The commands that wait are listed in `.github/personal-rules.yml`. There, one worktree at a time also tests and merges, so that no session tests again after the merge of another one. The next in line can already test on top of the work that merges before it. `build-queue --report` says how long the commands waited and ran.

On macOS, `brew install ccache` makes builds in a new worktree or build folder much faster: when it is there, it is used by itself.

The first configure also downloads what `cmake/HighRavenDashboard.cmake`, `cmake/HighRavenEcAppLog.cmake` and `cmake/HighRavenShared.cmake` name, so it needs a network.

To try the [update check](design.md#updates) without a release, set `HIGHRAVEN_UPDATE_URL` to the address or the path of an `update.json` with a higher version, and choose **Help > Check for Updates…**. `HIGHRAVEN_CHANGELOG_URL` does the same for the changelog that the notice and **Help > Changelog…** show.

## The Android app

It is in `mobile/android`, and shows the sessions of a collector that it is paired with, their details, and its notifications. It needs a JDK, 21 as in CI, with `JAVA_HOME` set to it, and the Android SDK, from Android Studio or its command line tools. `task android` tests, checks and builds it, and finds the SDK where Android Studio puts it. Without go-task, set `ANDROID_HOME`, or `sdk.dir` in `mobile/android/local.properties`, and run this in `mobile/android`:

```sh
./gradlew testDebugUnitTest lintDebug assembleDebug
```

The APK is then `app/build/outputs/apk/debug/app-debug.apk`.

Gradle refuses a file whose SHA-256 is not the one written down. That of Gradle itself is `distributionSha256Sum` in `gradle/wrapper/gradle-wrapper.properties`, and those of the libraries and plugins are in `gradle/verification-metadata.xml`. Not covered is the Android system that Robolectric downloads by itself for the tests, and compares only with a checksum from the same server. Nothing of it gets into the app. After changing a version:

1. Copy the hash of a new Gradle from [its page of checksums](https://gradle.org/release-checksums/).
2. Add the hashes of what is new, which believes what is downloaded now, and look at the difference in git:

   ```sh
   ./gradlew --write-verification-metadata sha256 testDebugUnitTest lintDebug assembleDebug assembleRelease
   ```

3. A new version of the Android plugin has a new `aapt2`, a program for each system, and Gradle writes down only the one of this computer. Add the `-linux.jar`, `-osx.jar` and `-windows.jar` of `com.android.tools.build:aapt2` by hand, from Google's Maven repository. CI needs the one for Linux.
4. Delete what belongs to versions that are not used any more.

## The iOS app

It is in `mobile/ios`, for iPhone and iPad with iOS 17 or later. It shows the sessions of a collector that it is paired with, and their details. It needs a Mac with Xcode 27. `task ios` tests its rules and its connection on the Mac, builds the app for the simulator, and runs the app's own tests in a simulator that it makes and deletes. Without go-task, run `mobile/ios/build.sh`. `task ios -- core` runs only the tests on the Mac.

To run it, open `mobile/ios/HighRaven.xcodeproj` in Xcode. For a real device, Xcode needs a team that signs: make `mobile/ios/Local.xcconfig`, which git ignores, with this line, and the ID of your own team.

```
DEVELOPMENT_TEAM = <your team's ID>
```

To look at a page without a collector, start a debug build with `-sample <name>`, such as `-sample details`, and with `-turned YES` to turn the device. The names are in `HighRaven/UI/Sample.swift`.

`task ios-package` makes the file of a release, `mobile/ios/build/highraven-<version>-ios-unsigned.ipa`, with the version in `VERSION`, or else 0.0.0. It is a release build for real devices, and needs no team and no certificate. Without go-task, run `mobile/ios/package.sh`. `check.sh` beside it says what such a file must be, and `package.sh` ends with it. Only a release build finds code that uses what debug builds alone have, such as a preview outside `#if DEBUG`, so CI's job for the iOS app makes the file too. [install.md](install.md#the-file-of-a-release) says how to sign it.

The project follows its folders, so a new file does not change it. Its settings are in `Config.xcconfig`, and what the system reads of the app is in `Info.plist`. Both are beside the project. `xcrun swift format --in-place --recursive Core HighRaven HighRavenTests` in `mobile/ios` formats the code.

## Making the installers

`task package` makes the one of the system it runs on, in `build/<preset>`: on Windows with [NSIS](https://nsis.sourceforge.io) 3, on macOS with nothing more. On Linux it is the same as `task linux-package`, which needs only Docker and works on every system. A release makes all of them when a tag such as `v1.2.3` is pushed (`.github/workflows/release.yml`), whose number must be the one in `CMakeLists.txt`. There the apps and the macOS installer are signed with a Developer ID and the installer is notarized, with the secrets of the GitHub environment `release`. `MACOS_CERTIFICATE_P12` and `MACOS_CERTIFICATES_P12_B64` there hold the certificates "Developer ID Application" and "Developer ID Installer", both with the password `MACOS_CERTIFICATE_PASSWORD`.

The APK for Android is built in one job and signed in another, which alone has the key: the secrets `ANDROID_KEYSTORE_BASE64` (the keystore, as base64), `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS` and `ANDROID_KEY_PASSWORD` of the same environment. An app installs over another only with the same key, so keep a copy of it. To try those steps, run `task android -- assembleRelease -Punsigned -PappVersion=1.2.3`, then `sign.sh` and `check.sh` in `mobile/android/packaging` with a key of your own, never the real one. Without `-Punsigned`, a release build is signed with the debug key, or with the one in `SIGNING_STORE_FILE`, `SIGNING_STORE_PASSWORD`, `SIGNING_KEY_ALIAS` and `SIGNING_KEY_PASSWORD`.

The app for iPhone and iPad is made without a signature, in a job that has no secrets: whoever installs it signs it. The job also runs the app's tests, on GitHub's runner `xcode-27`. As with every other system, nothing is published when it fails.

The macOS installer that `task package` makes is not signed. A Mac that downloaded it refuses to open it until it is allowed under **System Settings > Privacy & Security**. What it offers is in `packaging/macos/installer`.

On Windows, `packaging/windows/check-setup.ps1 <setup> <Qt folder>` installs a test copy in a temporary folder, upgrades it in use and removes it. `packaging/windows/check-service.ps1 <folder with the programs>` does the same for the collector's service, and needs an administrator's terminal.

On macOS, `bash packaging/macos/check-package.sh <installer>` looks at what is in the installer and what it offers, and tries its scripts and the uninstaller on stand-ins in a temporary folder. It installs nothing.

`task linux-package` builds, tests and packs the archives for Linux in a container of AlmaLinux 9, into `build/linux-package`. That system has the glibc that the prebuilt Qt asks for, and no newer one. `task check-linux-package` then tries them in a fresh container of each supported distribution, with a user who is not root: the hook, a collector over TLS, windows on screens that nobody sees, upgrades in use, and the removal. The release does not run it, as it takes 20 minutes: run it after changing the packaging. `packaging/linux/install.sh` says how an upgrade works. `task linux-container` makes the collector's image from its archive, and tries it with the collector of another container. A release pushes that image to `ghcr.io/rrgmc/highraven-collector`, as `latest` too unless it is a prerelease.

## The pictures in the README

They are drawn with invented sessions, and no window shows. After a change to how the windows look, build `highraven_pictures` and run it with a folder:

```sh
cmake --build --preset windows --target highraven_pictures
```

To draw only some of them, name the parts after the folder, such as `sessions` or `window-colors`. Run without a folder, it lists them. These parts draw all that the README and the website need, here on a Mac:

```sh
build/macos/bin/Release/highraven_pictures build/pictures calm sessions layouts layouts-window
```

The part `calm` is the first picture. Its sessions are `fewEvents` in `tests/samples/SampleSessions.cpp`. They are dated from the moment of the drawing, so only times such as "since 10:58" differ from one run to the next.

On a Mac, run it without `QT_QPA_PLATFORM`, on a screen with twice the pixels, so that they have the look and the size of those that are there.

Then copy these from that folder to `docs/images`:

| Drawn | In `docs/images` |
|---|---|
| `light-calm.png` | `dashboard.png` |
| `dark-calm.png` | `dashboard-dark.png` |
| `light-sessions-wide.png` | `dashboard-full.png` |
| `light-details-checkout.png` | `details.png` |
| `light-layout-calm.png`, without the empty part at the bottom | `layout-calm.png` |
| `light-session-layout.png` | `layout-settings.png` |

The website shows them too. The first picture in both is what a new user sees first: keep it calm, with few sessions, and put the busier ones under "With everything shown".

## The website

<https://rrgmc.github.io/highraven/> is `site/`, one page written by hand, with the pictures of the README. `task site` puts it together in `build/site`: open `index.html` there. `.github/workflows/pages.yml` publishes it when a change to it reaches `master`. When the README changes what it says about systems, agents or the first steps, change the page too.
