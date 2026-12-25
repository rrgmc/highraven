import AVFoundation
import Board
import Meaning
import SwiftUI

/// The collectors with the settings, and pairing, over the board.
struct PairingSheet: View {
    private enum Page: Hashable {
        case pair
        case scan
        case layouts
        case notices
        case updates
        case licenses
        case license(License)
    }

    let model: AppModel
    let start: AppModel.Sheet

    @State private var path: [Page]
    /// What was typed is still there after a try that failed.
    @State private var typed = TypedAddress()
    @State private var isCameraRefused = false
    @Environment(\.dismiss) private var dismiss

    init(model: AppModel, start: AppModel.Sheet) {
        self.model = model
        self.start = start
        _path = State(initialValue: start == .scan ? [.scan] : [])
    }

    private var isRunning: Bool {
        if case .running = model.pairing.state { true } else { false }
    }

    var body: some View {
        @Bindable var model = model
        NavigationStack(path: $path) {
            Group {
                switch start {
                case .collectors: collectors
                case .offerNotices: NoticeQuestionPage(ask: model.askForNotices, later: model.noticesAnswered)
                case .pair, .scan: pair
                }
            }
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button("Close") { dismiss() } }
            }
            .navigationDestination(for: Page.self) { page in
                switch page {
                case .pair: pair
                case .scan: ScanPage(found: found)
                case .layouts: LayoutsPage(desk: model.parts.layouts)
                case .notices: NoticesPage(permission: model.notices.permission, ask: model.notices.ask)
                case .updates:
                    UpdatesPage(
                        state: model.updates.state, setOn: model.updates.setOn, check: model.updates.checkNow,
                        open: model.openPage(of:))
                case .licenses: LicensesPage { path.append(.license($0)) }
                case .license(let license): LicensePage(license: license)
                }
            }
        }
        // Not by a careless swipe: the collector would have to be opened for pairing again.
        .interactiveDismissDisabled(isRunning)
        .onChange(of: path) {
            // Back to the collectors.
            if start == .collectors && path.isEmpty { model.endPairing() }
        }
        .environment(\.pillLooks, model.board.state.data.looks ?? PillLooks())
        .says($model.message)
    }

    private var collectors: some View {
        let updates = model.updates.state
        return CollectorsPage(
            collectors: model.collectors.state, show: { model.collectors.show($0.fingerprint) }, remove: model.remove,
            pair: { path = [.pair] }, layouts: { path = [.layouts] },
            hasDetailsBeside: model.parts.settings.hasDetailsBeside,
            setDetailsBeside: model.parts.setDetailsBeside, permission: model.notices.permission,
            notices: { path = [.notices] }, updates: updates.release?.words ?? updates.versionWords,
            openUpdates: { path = [.updates] }, licenses: { path = [.licenses] })
    }

    private var pair: some View {
        PairPage(
            state: model.pairing.state,
            actions: PairActions(
                scan: scan,
                connect: {
                    model.offered = nil
                    model.pairing.start($0)
                },
                confirm: model.pairing.confirm, deny: model.pairing.deny, again: model.pairing.close,
                close: { dismiss() }),
            offered: model.offered, isCameraRefused: isCameraRefused, typed: $typed)
    }

    private func scan() {
        Task {
            // Where there is no camera, the page says so.
            let mayScan = Camera.device == nil ? true : await AVCaptureDevice.requestAccess(for: .video)
            isCameraRefused = !mayScan
            if mayScan { path.append(.scan) }
        }
    }

    private func found(_ target: PairingTarget) {
        path.removeLast()
        model.offered = nil
        model.pairing.start(target)
    }
}
