// swift-tools-version: 6.2

import PackageDescription

// The language mode is 6 with these tools, so its checks for data races are complete.
let strict: [SwiftSetting] = [
    .treatAllWarnings(as: .error),
    .enableUpcomingFeature("MemberImportVisibility"),
]

let package = Package(
    name: "Core",
    // macOS only for the tests, which run on the Mac.
    platforms: [.iOS(.v17), .macOS(.v14)],
    products: [
        .library(name: "Core", targets: ["Meaning", "Board"])
    ],
    targets: [
        .target(name: "Meaning", swiftSettings: strict),
        .target(name: "Board", dependencies: ["Meaning"], swiftSettings: strict),
        .target(name: "TestSupport", dependencies: ["Meaning"], path: "Tests/Support", swiftSettings: strict),
        .testTarget(name: "MeaningTests", dependencies: ["Meaning", "TestSupport"], swiftSettings: strict),
        .testTarget(name: "BoardTests", dependencies: ["Board", "TestSupport"], swiftSettings: strict),
    ]
)
