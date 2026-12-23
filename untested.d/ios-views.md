- ios: nobody looked at the tabs of the views, their menu, the pages for a new view and another name, or the form:
  on an iPhone and an iPad, in light, dark and with the largest text. The app's tests only draw them. The samples
  `manyViews`, `form`, `formPlace`, `formView`, `addView`, `renameView`, `deleteView`, `nothingInView` and
  `unknownView` have them.
- ios: a swipe to the next view (`SwipeWatch`), beside a list that scrolls, a long press on a row and a tab row that
  scrolls. No test makes one.
- ios: in browse, dragging a view to another place, and turning the iPad with the form open.
- ios: a real collector behind the form, with archived sessions. Only invented boards and the shared cases were used.
- ios: the message that a change could not be stored, right after the question before a view is deleted, and after
  the form is closed. Only that it is asked for was tested.
- manual: all of this on an iPad with iPadOS 17: only iOS 27 has run it, in the tests.
- manual: VoiceOver on a tab, whose menu is also in its actions, on a value of the filter, and on the number of
  sessions, which is read after a change.
