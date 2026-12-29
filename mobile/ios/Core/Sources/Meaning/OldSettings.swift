// Up to version 1.14 a filter had the agent's "state" beside the "status", and a list could be grouped by
// either. Now one status says both (docs/design.md, "Settings of earlier versions"). The cases are in
// tests/cases/old_settings.json, for the desktop too.

extension [String: JSON] {
    /// These settings of a view, with its filter and its groups by the status alone.
    var withOneStatus: JSONObject {
        var settings = self
        if let filter = objectOrNil("filter") { settings["filter"] = .object(filterWithOneStatus(filter)) }
        for key in ["group", "columns"] {
            guard case .list(let levels) = self[key], levels.contains(.text("state")) else { continue }
            settings[key] = .list(levels.map { $0 == .text("state") ? .text("status") : $0 }.distinct { $0 })
        }
        return settings
    }

    /// The choices of a layout with the status alone. Up to version 1.14 the state had a look of its own, and
    /// stays in words where it was. Up to 1.10 the status could be hidden.
    var choicesWithOneStatus: JSONObject {
        var choices = self
        choices["state"] = nil
        switch (text("state"), text("status")) {
        case ("label", "symbol"): choices["status"] = .text("label")
        case ("symbol", "hidden"): choices["status"] = .text("symbol")
        default: break
        }
        return choices
    }
}

/// A status that was chosen beside the state stays, unless it names only what is no status any more.
private func filterWithOneStatus(_ filter: JSONObject) -> JSONObject {
    var filter = filter
    let state = filter.object("state")
    filter["state"] = nil
    let chosen = filter.object("status")
    guard (chosen.texts("include") + chosen.texts("exclude")).allSatisfy(gone.contains) else { return filter }
    var status: JSONObject = [:]
    for key in ["include", "exclude"] {
        status.say(key, state.texts(key).flatMap(statuses(of:)).distinct { $0 })
    }
    if !status.isEmpty { filter["status"] = .object(status) }
    return filter
}

/// Those that say what the state did. Finished and idle counted as one, and a wait on CI alone was in the
/// background.
private func statuses(of state: String) -> [String] {
    switch state {
    case "needs_input": ["needs_you"]
    case "error": ["failed"]
    case "finished", "idle": ["finished", "idle"]
    case "background": ["background", "waiting"]
    default: [state]
    }
}

/// They said how the work stood, which is no status any more.
private let gone: Set = ["pr_blocked", "ready_to_merge", "your_turn", "not_landed", "ready_to_archive", "merged"]
