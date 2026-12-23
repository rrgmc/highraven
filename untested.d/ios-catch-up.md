- ios: "Left to finish" on Now, the bar in a row and the progress in the details were not looked at, in light, dark
  or with the largest text. The samples `now`, `views` and `progress` have them.
- manual: VoiceOver on a row with a bar, on Now and on the progress in the details. Only the texts were tested.
- ios: `LastCopiesTests` and `LiveBoardTests` of `Core` did not pass with this change: the Mac's screen was locked, and
  macOS then refuses to write the protected last copies. Run `task ios -- core` with the screen unlocked.
