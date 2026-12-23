import Foundation
import Meaning

/// Asks GitHub for the update.json of the latest release, and sends nothing but the version of the app.
///
/// It is not `PinnedClient`: here the system judges the certificate, and GitHub sends the request on to
/// another host.
final class ManifestSource: Sendable {
    /// GitHub leads to the newest release that is no prerelease.
    static let link = "https://github.com/rrgmc/highraven/releases/latest/download/update.json"
    static let largest = 1024 * 1024

    private let version: String
    private let link: String
    private let limit: Duration
    /// Only of a test, whose server has a certificate that no system trusts.
    private let judge: (any URLSessionDelegate)?

    init(
        version: String, link: String = ManifestSource.link, limit: Duration = .seconds(15),
        judge: (any URLSessionDelegate)? = nil
    ) {
        self.version = version
        self.link = link
        self.limit = limit
        self.judge = judge
    }

    /// Nil when there was no whole answer in time.
    func fetch() async -> String? {
        guard mayOpen(.web, link), let url = URL(string: link) else { return nil }
        var request = URLRequest(url: url, timeoutInterval: limit / .seconds(1))
        request.setValue("highraven/\(version)", forHTTPHeaderField: "User-Agent")
        // The system would send the languages of this device.
        request.setValue("en", forHTTPHeaderField: "Accept-Language")
        let ready = request
        return await withTimeLimit(limit) { [self] in try? await read(ready) } ?? nil
    }

    private func read(_ request: URLRequest) async throws -> String? {
        // Made for the one request, which comes once a day. It keeps no cookie and no copy.
        let configuration = URLSessionConfiguration.ephemeral
        configuration.waitsForConnectivity = false
        configuration.httpShouldSetCookies = false
        configuration.httpCookieAcceptPolicy = .never
        configuration.httpCookieStorage = nil
        configuration.urlCache = nil
        configuration.urlCredentialStorage = nil
        let session = URLSession(configuration: configuration, delegate: judge, delegateQueue: nil)
        defer { session.invalidateAndCancel() }
        let (bytes, response) = try await session.bytes(for: request, delegate: HTTPSOnly())
        guard (response as? HTTPURLResponse)?.statusCode == 200, response.expectedContentLength <= Self.largest else {
            return nil
        }
        var body: [UInt8] = []
        // Counted as it comes, unpacked: the length that was said can be wrong or missing.
        for try await byte in bytes {
            if body.count == Self.largest { return nil }
            body.append(byte)
        }
        return String(decoding: body, as: UTF8.self)
    }
}

/// Follows no redirect to a link without TLS.
private final class HTTPSOnly: NSObject, URLSessionTaskDelegate, Sendable {
    func urlSession(
        _ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
        newRequest request: URLRequest
    ) async -> URLRequest? {
        request.url?.scheme?.lowercased() == "https" ? request : nil
    }
}
