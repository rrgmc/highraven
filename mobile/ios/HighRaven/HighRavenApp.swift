import Board
import SwiftUI

@main
struct HighRavenApp: App {
    init() { SystemNotices.shared.start() }

    var body: some Scene {
        WindowGroup {
            #if DEBUG
                if let sample = Sample.asked { sample.view } else { Root() }
            #else
                Root()
            #endif
        }
    }
}

private struct Root: View {
    @State private var model = AppModel()
    @Environment(\.scenePhase) private var phase

    var body: some View {
        Shell(
            parts: model.parts,
            actions: ShellActions(
                collectors: { model.sheet = .collectors }, pair: { model.sheet = .pair }, scan: { model.sheet = .scan },
                show: { model.collectors.show($0) }, collectorName: { model.collectors.state[$0]?.name },
                pause: { model.pause($0) }
            )
        )
        .sheet(item: $model.sheet, onDismiss: model.sheetClosed) { PairingSheet(model: model, start: $0) }
        // One sheet at a time: a link can ask for pairing while a page of the board is open.
        .onChange(of: model.sheet) { if model.sheet != nil { model.parts.closePages() } }
        .says($model.message, isHere: model.sheet == nil)
        .modifier(
            UpdateNotice(
                state: model.updates.state, isHere: model.showsOnlyTheBoard, open: model.openPage(of:),
                dismiss: model.updates.dismiss)
        )
        .textSize(model.parts.settings.textSize)
        .onOpenURL(perform: model.open)
        .onChange(of: phase, initial: true) { model.phaseChanged(to: phase) }
        .task { await model.followTheNetwork() }
        .task { await model.followNotices() }
    }
}
