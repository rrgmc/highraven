import TestSupport
import Testing

@Test func meaningNeedsOnlyFoundationAndCryptoKit() throws {
    #expect(try modulesImported(by: "Meaning").subtracting(["Foundation", "CryptoKit"]).isEmpty)
}
