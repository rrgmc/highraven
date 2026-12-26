import Board
import Foundation
import Meaning
import Observation

/// The notifications of the app, and whether it may show them.
@MainActor
@Observable
final class Notices {
    /// As the system said it last. Nil until it has said it.
    private(set) var permission: NoticePermission?

    @ObservationIgnored private let system: SystemNotices
    @ObservationIgnored private let memory: NoticeMemory
    @ObservationIgnored private let desk: NoticeDesk
    @ObservationIgnored private let collectors: CollectorList
    @ObservationIgnored private let board: any SessionBoard

    init(board: any SessionBoard, collectors: CollectorList, file: URL, system: SystemNotices = .shared) {
        self.system = system
        self.collectors = collectors
        self.board = board
        memory = NoticeMemory(file: file)
        memory.load()
        desk = NoticeDesk(board: board, collectors: collectors, memory: memory, system: system)
    }

    /// Only of the one model that the app shows: each that follows shows every notice.
    func follow(onTap: @escaping (SessionTarget) -> Void) {
        system.collectors = collectors
        system.onTap = onTap
        system.looks = { [board] in board.state.data.looks ?? PillLooks() }
        desk.follow()
    }

    /// Also after a visit to the settings.
    func look() async { permission = await system.permission() }

    func ask() async {
        await system.ask()
        await look()
    }

    /// Whether to lead to the system's question by the app's own wish. It does that once.
    func mayOffer(_ permission: NoticePermission?) -> Bool { permission == .canAsk && !memory.wasOffered }

    func setOffered() { memory.setOffered() }
}
