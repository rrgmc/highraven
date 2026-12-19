# V0 probes

Throwaway programs for the [V0 checks](../../docs/mobile.md#steps) of the phone and tablet apps. Write what they show in the documents, not here. They are not the start of the apps, and not part of the CMake build.

| | |
|---|---|
| `v0.py` | the collector's side: a scratch collector with 600 invented sessions, and an impostor |
| `android/` | the Android probe, for API 37 |
| `remote.py` | a hook that looks for the Remote Control ID of its session |
| `ios/` | the iOS probe, as three apps that differ in their App Transport Security settings |

Both probes are one screen with buttons and a log. The numbers on the buttons are those of the checks below.

## The collector's side

Needs Python 3.10 or later, and two programs of the main build:

```sh
cmake --preset windows                                                    # or macos, linux
cmake --build --preset windows -j 8 --target highraven-collector highraven_seed
python probes/v0/v0.py run <scratch folder> --bin build/windows/bin/Release
```

- **The scratch folder** is outside the repository. It holds the collector's data, a token (`v0.json`, `setup.txt`) and the log (`v0.log`). Delete it when the checks are done.
- **The setup line** holds all that a probe needs: the addresses, the port, the fingerprint and the tokens. Copy it into the probe, or scan it as a QR code with the device's camera: start the script with `uv run --with segno probes/v0/v0.py run …`. It stays the same from one start to the next. For the iOS apps, add `--scheme highraven-v0-strict`, `-local` or `-any`.
- **Addresses:** the local one, `<computer>.local`, and those of Tailscale when it runs on this computer. Add or replace one with `--address local=<address>`.
- **`--listen 127.0.0.1`** is enough for an emulator, with `--address emulator=10.0.2.2`.
- **`--tick 60`** changes a session every minute, so that the stream has something to say. **`--question 600`** makes a notice every ten minutes.
- The port depends on the folder alone, so it stays the same.
- Stop it with Ctrl+C. Killed, the collector leaves a copy of its key in the user's key store until its next start.

**The impostor** is what proves the key check. It listens on 29999 with TLS 1.3 and on 30000 with 1.2 only, with a certificate of the same kind and another key. It ends TLS itself, so it logs what a client really sent:

```
impostor :29999  <address>  REFUSED in the handshake, 0 bytes of a request (…)
impostor :29999  <address>  TLSv1.3: GOT 214 bytes: GET /healthz HTTP/1.1 WITH A TOKEN
```

The second one is right only for the "control" lines of the probe, which expect the impostor's own key.

### Firewall

On Windows, in a PowerShell run as administrator, for the collector's port that the script prints:

```powershell
New-NetFirewallRule -DisplayName "High Raven V0" -Direction Inbound -Action Allow -Protocol TCP -LocalPort <port>,29999,30000 -RemoteAddress LocalSubnet,100.64.0.0/10
```

`100.64.0.0/10` is Tailscale. Add the rule before the first start. If Windows asks about a program all the same, allow it on private networks: Cancel makes a rule that blocks the program, and that one wins over this one. Afterwards: `Remove-NetFirewallRule -DisplayName "High Raven V0"`.

## Android

Needs JDK 21 and the Android SDK with platform 37.

```sh
cd probes/v0/android
./gradlew assembleDebug lintDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

It is signed with the key of `SIGNING_STORE_FILE`, `SIGNING_STORE_PASSWORD`, `SIGNING_KEY_ALIAS` and `SIGNING_KEY_PASSWORD` when those are set, else with the debug key.

`adb logcat -s V0` shows the log as well.

Below Android 17 there is no `ACCESS_LOCAL_NETWORK`. Android 16 can restrict one app for a test, after a restart of the device:

```sh
adb shell am compat enable RESTRICT_LOCAL_NETWORK com.rrgmc.highraven.v0
adb reboot
```

## iOS

Needs Xcode and [XcodeGen](https://github.com/yonaskolb/XcodeGen), on a Mac.

```sh
cd probes/v0/ios
echo "DEVELOPMENT_TEAM = <your team's ID>" > Local.xcconfig
xcodegen && open V0.xcodeproj
```

| Scheme | App Transport Security |
|---|---|
| `V0Strict` | nothing said |
| `V0Local` | `NSAllowsLocalNetworking`. It also takes the links of notices |
| `V0Any` | `NSAllowsArbitraryLoads` |

They are three apps, which is as many as a free Apple account may have on a device.

## The checks

1. **Key.** "1 Key check, all" asks, for each address: the collector, then the impostor with the collector's fingerprint, then the impostor with its own as a control, then the impostor again, since a resumed TLS session is not checked. Each line says `ok` or `NOT AS WANTED`. Compare with the impostor's log. On iOS the same is asked over Network.framework, which App Transport Security does not govern.
2. **Local network.** What the system asks and when; then refuse it and run the key check again.
3. **Live stream.** "Start stream" for an hour, a change of network, and some time in the background. "Stop stream" logs the sums.
4. **Notices with the app closed.**
   - Android: start `v0.py` with `--question 600`, then "Start service", with a type to choose, and leave the phone for a night, unplugged and with the screen off. The service follows the stream with Reporter's token, so it gets the notices alone, and it never claims one. The log has each notice's delay, the battery every hour, and what the system stops.
   - iOS, only if ntfy is wanted: `python probes/v0/v0.py notice --server <server> --topic <topic>` sends a notice whose `click` is `highraven:session/claude:many-5`. A token goes into `NTFY_TOKEN`.
5. **Opening.** "Measure at start", then close the app and open it. The log has the time from the start of the process to the list on the screen, and the size of `GET /sessions`.
6. **A session's own app.**
   - On the devices: type the ID of a session with Remote Control on, or paste its address, and tap "Open in Claude". The log says whether an app took it or the browser, never the ID.
   - On a computer, whether hooks get the ID at all: `python probes/v0/remote.py setup <scratch project> <log>` adds a hook to the settings of that project alone. Start sessions there and turn Remote Control on and off. The log says whether `CLAUDE_CODE_BRIDGE_SESSION_ID` was there and its form. Delete the folder afterwards.

"Share log" sends the log away from the device. It holds no token, but the addresses: do not commit it.
