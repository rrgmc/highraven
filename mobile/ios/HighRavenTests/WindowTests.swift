import Testing

/// The suites that show a window run one at a time, not beside each other as others do. `Drawn` counts for
/// the whole process, so a list that another test shows would count too: on a slow machine for minutes.
@Suite(.serialized) enum WindowTests {}
