import Meaning
import SwiftUI

/// The same two switches as in the desktop's settings.
struct SymbolsPage: View {
    let look: SymbolLook
    let change: (SymbolLook) -> Void

    var body: some View {
        Form {
            Section {
                Toggle("Show a session’s state as a coloured circle", isOn: choice(\.state))
                Toggle("Show a session’s status as a coloured square", isOn: choice(\.status))
            } footer: {
                Text(
                    "In the lists of Views, a coloured circle or square can take the place of a label such as Working "
                        + "or PR blocked. Some have the same colour. The details of a session always have the words.")
            }
        }
        .navigationTitle("State and status")
        .navigationBarTitleDisplayMode(.inline)
    }

    private func choice(_ which: WritableKeyPath<SymbolLook, Bool>) -> Binding<Bool> {
        Binding {
            look[keyPath: which]
        } set: { isOn in
            var changed = look
            changed[keyPath: which] = isOn
            change(changed)
        }
    }
}
