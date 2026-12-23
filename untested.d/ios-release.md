- ios: `package.sh` never ran on GitHub's runner. CI's job has it as its last step. Look at whether the runner
  `xcode-27` has the platform for real devices, and whether `check.sh` finds a path of the runner in the app.
- manual: the job `ios` of `release.yml`, which only a tag starts. When it fails, nothing is published.
- manual: the release's file, signed by hand and installed on a real iPad over the app from Xcode: it starts and
  is still paired.
- manual: signing with a free account, its 7 days, and a bundle identifier of one's own. Those steps in `install.md`
  come from Apple's documentation, except that another team can have the identifier, which nobody looked up.
- manual: `install.md`, "Notifications while the app is closed", with a real ntfy server and an iPad.
