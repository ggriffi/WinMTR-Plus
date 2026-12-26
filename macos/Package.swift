// swift-tools-version:5.9
//
// WinMTR+ for macOS. Build the app bundle with ./build-app.sh,
// run the tests with `swift test`.

import PackageDescription

let package = Package(
    name: "WinMTRPlus",
    platforms: [.macOS(.v14)],
    products: [
        .executable(name: "WinMTRPlus", targets: ["WinMTRPlus"]),
    ],
    targets: [
        // BSD socket helpers: unprivileged ICMP, DNS TXT queries, WHOIS.
        .target(
            name: "CMTR",
            linkerSettings: [.linkedLibrary("resolv")]
        ),
        // Trace engine, statistics, ASN/WHOIS logic and reports. No UI.
        .target(
            name: "MTRCore",
            dependencies: ["CMTR"]
        ),
        // SwiftUI app, plus a --report command-line mode.
        .executableTarget(
            name: "WinMTRPlus",
            dependencies: ["MTRCore"]
        ),
        .testTarget(
            name: "MTRCoreTests",
            dependencies: ["MTRCore"]
        ),
    ]
)
