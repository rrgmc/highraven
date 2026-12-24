- ios: nobody looked at the views of the activity, the notifications and the hours, or at their forms: on an iPhone
  and an iPad, in light, dark and with the largest text. The app's tests only draw them. The samples `activity`,
  `activityEmpty`, `activityOffline`, `notifications`, `activityForm`, `hours`, `hoursUnfolded`, `hoursYesterday`,
  `hoursOffline` and `hoursForm` have them, and `addView` asks for the type.
- ios: a real collector behind the three views and their forms. Only invented answers and the shared cases were used.
- ios: scrolling through some hundred entries, also while new ones come in and while the finger is down. A test only
  checks that the place stays.
- ios: the keyboard for the minutes in the form of the hours, with its button that closes it, and with the row above
  it.
- manual: all of this on an iPad with iPadOS 17: only iOS 27 has run it, in the tests.
- manual: VoiceOver on an entry, on an hour that unfolds, on the menu of the days, and what it reads after another
  day or another setting was chosen.
