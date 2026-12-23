import Foundation
import Meaning
import Testing

@testable import Board

@Suite struct AddressTests {
    @Test(arguments: [
        ("192.0.2.10", "47611", Address(host: "192.0.2.10", port: 47611)),
        (" 192.0.2.10 ", "", Address(host: "192.0.2.10", port: usualPort)),
        ("192.0.2.10:5000", "47611", Address(host: "192.0.2.10", port: 5000)),
        ("home.example", " 80 ", Address(host: "home.example", port: 80)),
        ("2001:db8::1", "47611", Address(host: "2001:db8::1", port: 47611)),
        ("[2001:db8::1]", "47611", Address(host: "2001:db8::1", port: 47611)),
        ("[2001:db8::1]:5000", "47611", Address(host: "2001:db8::1", port: 5000)),
        ("", "47611", nil),
        ("home", "0", nil),
        ("home", "65536", nil),
        ("home", "+80", nil),
        ("home:", "x", nil),
        ("https://home", "47611", nil),
        ("home/path", "47611", nil),
        ("user@home", "47611", nil),
        ("two words", "47611", nil),
        ("[2001:db8::1", "47611", nil),
    ])
    func whatAPersonTypes(_ host: String, _ port: String, _ expected: Address?) {
        #expect(Address(typed: host, port: port) == expected)
    }

    @Test func itsTextHasBracketsWhereTheyBelong() {
        #expect("\(Address(host: "192.0.2.10", port: 1))" == "192.0.2.10:1")
        #expect("\(Address(host: "2001:db8::1", port: 1))" == "[2001:db8::1]:1")
        #expect(Address(host: "2001:db8::1", port: 1).url(path: ["a"])?.absoluteString == "https://[2001:db8::1]:1/a")
    }

    /// A name waits for its whole time limit while the system asks about the local network.
    @Test func addressesComeBeforeNames() {
        let hosts = ["home.local", "192.0.2.1", "home", "2001:db8::1"]
        let sorted = hosts.map { Address(host: $0, port: 1) }.literalsFirst
        #expect(sorted.map(\.host) == ["192.0.2.1", "2001:db8::1", "home.local", "home"])
        #expect((sorted + sorted).withoutRepeats == sorted)
    }
}
