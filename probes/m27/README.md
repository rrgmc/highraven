# M27 probe

A throwaway program for [step 1 of M27](../../docs/milestones.md#m27-a-session-list-under-an-icon): a list under an icon in the menu bar of macOS, and what it does to the app in front. Write what it shows in [platforms.md](../../docs/platforms.md#macos-a-list-under-an-icon-in-the-menu-bar), not here. It is not part of the CMake build.

```sh
cd probes/m27
cmake -G Ninja -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<your Qt folder>/6.10.3/macos
cmake --build build
swiftc -O send.swift -o build/send
```

`--kind` says which window the list is in: `qt` is a `Qt::Popup` as it is, `popup` the same with the style of a panel that does not activate its app, and `tool` a `Qt::Tool` with that style.

- **By script:** `python3 check.py` opens each kind behind the app in front, and prints which app is in front and who has the keyboard. It moves no pointer, and sends its keys to the probe alone. The terminal needs the permission for Accessibility. A click that it sends to a row does not arrive, so clicks need the hand.
- **By hand:** `open -g build/m27-popup.app --args --kind tool --log "$PWD/build/events.log"`. What happens is in the log, with the app in front at each moment. A right-click on **M27** in the menu bar has **Quit the probe**, and it ends by itself after an hour.
