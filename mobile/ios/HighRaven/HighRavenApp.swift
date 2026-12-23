import Board
import SwiftUI

@main
struct HighRavenApp: App {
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
            state: model.board.state,
            actions: ShellActions(
                collectors: { model.sheet = .collectors }, pair: { model.sheet = .pair }, scan: { model.sheet = .scan }
            )
        )
        .sheet(item: $model.sheet, onDismiss: model.sheetClosed) { PairingSheet(model: model, start: $0) }
        .says($model.message, isHere: model.sheet == nil)
        .onOpenURL(perform: model.open)
        .onChange(of: phase, initial: true) { model.phaseChanged(to: phase) }
        .task { await model.followTheNetwork() }
    }
}
