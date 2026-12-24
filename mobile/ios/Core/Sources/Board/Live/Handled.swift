import Meaning

/// Tells a collector that the user acted on its notices here, so that the other devices take theirs back
/// (docs/collector.md, "Handled on one device"). It asks once: without an answer they keep them. It needs
/// no board, as the user can clear a notification while the app is closed.
extension CollectorList {
    /// One notice.
    public func tellCleared(_ notice: Int, of collector: Fingerprint, limit: Duration = .seconds(8)) async {
        // One that an older version has shown does not say which it is.
        guard notice > 0 else { return }
        await tellHandled(["notices": .list([.integer(notice)])], state[collector], limit)
    }

    /// Every notice of a session. Without a collector it is one of the one that shows.
    public func tellOpened(_ target: SessionTarget, limit: Duration = .seconds(8)) async {
        await tellHandled(
            ["session": .text(target.sessionId)], target.collector.map { state[$0] } ?? state.shown, limit)
    }

    private func tellHandled(_ what: JSONObject, _ collector: PairedCollector?, _ limit: Duration) async {
        guard let collector, collector.ended == nil, let token = collector.token else { return }
        let client = PinnedClient(key: collector.fingerprint)
        _ = await withTimeLimit(limit) {
            guard case .at(let address, health: _) = await client.reach(collector.addresses.literalsFirst) else {
                return
            }
            _ = await client.send("POST", address, ["notices", "handled"], body: what, token: token, limit: limit)
        }
        client.close()
    }
}
