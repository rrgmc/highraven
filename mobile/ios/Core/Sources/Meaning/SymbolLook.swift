import Foundation

/// What the lists of sessions show as a coloured symbol alone: the state as a circle, and the status as
/// a square.
public struct SymbolLook: Hashable, Sendable {
    public var state: Bool
    public var status: Bool

    public init(state: Bool = false, status: Bool = false) {
        self.state = state
        self.status = status
    }
}

/// What one view has in place of that. What it does not say is as in every view.
public struct SymbolChoice: Hashable, Sendable {
    private static let stateKey = "state_as_circle"
    private static let statusKey = "status_as_square"

    public var state: Bool?
    public var status: Bool?

    public init(state: Bool? = nil, status: Bool? = nil) {
        self.state = state
        self.status = status
    }

    public init(json: JSONObject) {
        self.init(state: json.flagOrNil(Self.stateKey), status: json.flagOrNil(Self.statusKey))
    }

    public func over(_ all: SymbolLook) -> SymbolLook {
        SymbolLook(state: state ?? all.state, status: status ?? all.status)
    }

    public func write(to json: inout JSONObject) {
        // Also when it is false, as nothing is another choice.
        json[Self.stateKey] = state.map(JSON.bool)
        json[Self.statusKey] = status.map(JSON.bool)
    }
}
