import Foundation

/// The modules that the sources of a target import, such as "Foundation".
public func modulesImported(by target: String) throws -> Set<String> {
    // Also "@preconcurrency import A", "public import A" and "import struct A.B".
    let importLine =
        #/
        ^\s* (?: [@\w()]+ \s+ )* import \s+
        (?: (?: struct | class | enum | protocol | typealias | func | let | var ) \s+ )? (\w+)
        /#
    let folder = Repository.core.appending(path: "Sources/\(target)")
    var modules: Set<String> = []
    for file in files(in: folder, withExtension: "swift") {
        for line in try String(contentsOf: file, encoding: .utf8).split(whereSeparator: \.isNewline) {
            if let match = line.firstMatch(of: importLine) {
                modules.insert(String(match.1))
            }
        }
    }
    return modules
}
