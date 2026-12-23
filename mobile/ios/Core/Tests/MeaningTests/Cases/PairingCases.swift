import Foundation
import Meaning
import TestSupport
import Testing

@Suite struct PairingCases: CasesSuite {
    static let file = "pairing.json"

    static func cases() throws -> [SharedCase] {
        try SharedCases.of(
            file,
            keys: ["fingerprint", "collector_name", "machine_name", "proof", "machine_random", "collector_random"])
    }

    @Test(arguments: try cases())
    func makesTheNumber(_ one: SharedCase) throws {
        func bytes(_ key: String) throws -> Data { try #require(fromHex(one.input.text(key))) }
        let name = one.input.text("machine_name")
        let key = machineKey(proof: try bytes("proof"))
        let random = try bytes("machine_random")
        let number = pairingNumber(
            collector: try #require(Fingerprint(text: one.input.text("fingerprint"))),
            collectorName: one.input.text("collector_name"), machineName: name, machineKey: key, machineRandom: random,
            collectorRandom: try bytes("collector_random"))
        let commitment = pairingCommitment(machineName: name, machineKey: key, machineRandom: random)
        one.expect(
            .object([
                "machine_key": .text(toHex(key)), "commitment": .text(toHex(commitment)), "number": .text(number),
            ]))
    }
}

@Suite struct PairingLinkCases: CasesSuite {
    static let file = "pairing_link.json"

    static func cases() throws -> [SharedCase] { try SharedCases.of(file, keys: ["link"]) }

    @Test(arguments: try cases())
    func readsIt(_ one: SharedCase) {
        switch readPairingLink(one.input.text("link")) {
        case .read(let link):
            one.expect(
                .object([
                    "hosts": .list(link.hosts.map(JSON.text)), "port": .integer(link.port), "name": .text(link.name),
                    "key": .text(link.fingerprint.text),
                ]))
        case .notALink: one.expect(.object(["refused": .text("not_a_link")]))
        case .otherVersion: one.expect(.object(["refused": .text("other_version")]))
        }
    }
}
