import Meaning

/// What came of removing a collector.
public enum Removal: Hashable, Sendable {
    case done
    /// It is gone here, but the collector could not be told and still lists this device.
    case notTold
    /// The disk took no change, so it is still here.
    case notStored
}

extension CollectorList {
    /// Forgets a collector, its token and its sessions at once, whether or not it answers, and then
    /// tells it. The board takes away the last copy, as whenever one leaves the list.
    public func forget(_ fingerprint: Fingerprint, limit: Duration = .seconds(5)) async -> Removal {
        guard let collector = state[fingerprint] else { return .done }
        do {
            try remove(fingerprint)
        } catch {
            return .notStored
        }
        if collector.ended != nil { return .done }
        guard let token = collector.token else { return .notTold }
        let client = PinnedClient(key: fingerprint)
        let isTold = await withTimeLimit(limit) {
            guard case .at(let address, health: _) = await client.reach(collector.addresses.literalsFirst) else {
                return false
            }
            return await client.removeThisDevice(address, token, limit: limit)
        }
        return isTold == true ? .done : .notTold
    }
}
