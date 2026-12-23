- ios: the CI job never built or ran the connection, pairing and Keychain tests. Look at `BoardTests`, which run
  a TLS server on the runner and have time limits, and at `KeychainTests`.
- manual: scanning with the camera of a real iPad: with the iPad turned, a code of something else, the camera
  refused, and split screen, where most iPads give the app no camera. Pairing by a scanned code worked.
- manual: the question for the local network on a real iPad: Don't Allow with a later change in the settings, and
  pairing by a name. Allow, while pairing by a code, worked.
- manual: a real iPad that is locked while the app shows, and whether it reads its token again afterwards.
