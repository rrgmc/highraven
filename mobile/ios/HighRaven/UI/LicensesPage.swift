import Foundation
import SwiftUI

/// The licenses of the app and of what is in it, which the project takes from the repository.
enum License: CaseIterable {
    case app
    case icons

    var name: String {
        switch self {
        case .app: "High Raven"
        case .icons: "Icons"
        }
    }

    private var file: URL? {
        switch self {
        case .app: Bundle.main.url(forResource: "LICENSE", withExtension: nil)
        case .icons: Bundle.main.url(forResource: "icons", withExtension: "txt")
        }
    }

    /// VoiceOver reads one at a time.
    func paragraphs() -> [String] {
        let text = file.flatMap { try? String(contentsOf: $0, encoding: .utf8) } ?? ""
        return text.split(separator: /\R\s*?\R/)
            .map { $0.trimmingCharacters(in: .newlines) }
            .filter { !$0.allSatisfy(\.isWhitespace) }
    }

    /// Its first line.
    func about() -> String {
        paragraphs().first?.split(whereSeparator: \.isNewline).first?.trimmingCharacters(in: .whitespaces) ?? ""
    }
}

struct LicensesPage: View {
    let open: (License) -> Void

    var body: some View {
        List(License.allCases, id: \.self) { license in
            MoreLine(license.name, about: license.about()) { open(license) }
        }
        .navigationTitle("Licenses")
        .navigationBarTitleDisplayMode(.inline)
    }
}

struct LicensePage: View {
    let license: License
    @State private var paragraphs: [String] = []

    var body: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: 16) {
                ForEach(paragraphs.indices, id: \.self) { Text(paragraphs[$0]).font(.callout) }
            }
            .frame(maxWidth: 560, alignment: .leading)
            .padding(24)
            .frame(maxWidth: .infinity)
        }
        .onAppear { paragraphs = license.paragraphs() }
        .navigationTitle(license.name)
        .navigationBarTitleDisplayMode(.inline)
    }
}
