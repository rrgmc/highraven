import Foundation

/// What v0.py says about the collector: `highraven:setup?a=local=…&p=…&f=…&t=…&r=…&ip=…&if=…`.
struct Setup {
    struct Host: Hashable {
        let label: String
        let name: String
    }

    let hosts: [Host]
    let port: Int
    let fingerprint: String
    let token: String
    /// The impostor listens here with TLS 1.3, and on the next port with 1.2 only.
    let impostorPort: Int
    let impostorFingerprint: String

    init?(_ text: String) {
        let line = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard let start = line.range(of: ":setup?") else { return nil }
        var hosts: [Host] = []
        var values: [String: String] = [:]
        for part in line[start.upperBound...].split(separator: "&") {
            guard let equals = part.firstIndex(of: "=") else { continue }
            let key = String(part[..<equals])
            let raw = String(part[part.index(after: equals)...])
            let value = raw.removingPercentEncoding ?? raw
            if key == "a", let inner = value.firstIndex(of: "=") {
                hosts.append(Host(label: String(value[..<inner]), name: String(value[value.index(after: inner)...])))
            } else {
                values[key] = value
            }
        }
        guard !hosts.isEmpty, let port = values["p"].flatMap(Int.init), let fingerprint = values["f"],
            let token = values["t"], let impostorPort = values["ip"].flatMap(Int.init),
            let impostorFingerprint = values["if"]
        else { return nil }
        self.hosts = hosts
        self.port = port
        self.fingerprint = fingerprint
        self.token = token
        self.impostorPort = impostorPort
        self.impostorFingerprint = impostorFingerprint
    }

    func request(_ host: Host, port: Int? = nil, _ path: String) -> URLRequest? {
        guard let url = URL(string: "https://\(host.name):\(port ?? self.port)\(path)") else { return nil }
        var request = URLRequest(url: url, cachePolicy: .reloadIgnoringLocalAndRemoteCacheData, timeoutInterval: 20)
        request.setValue("1", forHTTPHeaderField: "Highraven-Protocol")
        request.setValue("Bearer \(token)", forHTTPHeaderField: "Authorization")
        return request
    }
}
