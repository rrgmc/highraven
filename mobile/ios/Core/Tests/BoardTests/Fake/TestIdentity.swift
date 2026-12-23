import Foundation
import Meaning
import Security

/// A key as a collector has it, with a certificate that it signed itself and that names no host. It is
/// made for the run alone, and never in a keychain.
struct TestIdentity: @unchecked Sendable {
    let identity: SecIdentity
    let fingerprint: Fingerprint

    /// The keys that the tests share, as each takes a moment to make.
    static let home = TestIdentity()
    static let other = TestIdentity()

    init() {
        let wanted: [CFString: Any] = [kSecAttrKeyType: kSecAttrKeyTypeRSA, kSecAttrKeySizeInBits: 2048]
        guard let key = SecKeyCreateRandomKey(wanted as CFDictionary, nil), let publicKey = SecKeyCopyPublicKey(key),
            let bits = SecKeyCopyExternalRepresentation(publicKey, nil) as Data?
        else { preconditionFailure("no key could be made") }
        let null = der(0x05, Data())
        let rsa = der(0x30, der(0x06, rsaEncryption) + null)
        let publicKeyInfo = der(0x30, rsa + der(0x03, Data([0]) + bits))
        let algorithm = der(0x30, der(0x06, sha256WithRSA) + null)
        let commonName = der(0x06, Data([0x55, 0x04, 0x03])) + der(0x0c, Data("collector".utf8))
        let name = der(0x30, der(0x31, der(0x30, commonName)))
        let validity = der(0x30, der(0x17, Data("260101000000Z".utf8)) + der(0x17, Data("460101000000Z".utf8)))
        let version = der(0xa0, der(0x02, Data([2])))
        let serial = der(0x02, Data([1]))
        let parts: [Data] = [version, serial, algorithm, name, validity, name, publicKeyInfo]
        let body = der(0x30, parts.reduce(Data(), +))
        guard
            let signature = SecKeyCreateSignature(key, .rsaSignatureMessagePKCS1v15SHA256, body as CFData, nil)
                as Data?,
            let certificate = SecCertificateCreateWithData(
                nil, der(0x30, body + algorithm + der(0x03, Data([0]) + signature)) as CFData),
            let identity = SecIdentityCreate(nil, certificate, key)
        else { preconditionFailure("no certificate could be made") }
        self.identity = identity
        fingerprint = Fingerprint(publicKey: publicKeyInfo)
    }
}

private let rsaEncryption = Data([0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x01])
private let sha256WithRSA = Data([0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x0b])

private func der(_ tag: UInt8, _ contents: Data) -> Data {
    let count = contents.count
    let size: [UInt8] = count < 0x80 ? [UInt8(count)] : [0x82, UInt8(count >> 8), UInt8(count & 0xff)]
    return Data([tag] + size) + contents
}
