- manual: starting this version on a real iPad with iPadOS 17. It was installed on 2026-12-23, but the iPad
  was locked.
- ios: the CI job never built or ran the connection, pairing and Keychain tests. Look at `BoardTests`, which run
  a TLS server on the runner and have time limits, and at `KeychainTests`.
- manual: scanning a code with the camera of a real iPad: upright and turned, a code of something else, the
  camera refused, and split screen, where most iPads give the app no camera.
- manual: the question for the local network on a real iPad: Allow, and Don't Allow with a later change in
  the settings, while pairing by a code and by a name.
- manual: a real iPad with a collector that is off and comes back, and with Wi-Fi off and on.
- manual: a real iPad that is locked while the app shows, and whether it reads its token again afterwards.
