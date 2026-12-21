// swift-tools-version: 6.2

import PackageDescription

let package = Package(
    name: "SwiftUsdShell",
    platforms: [
        .iOS("27.0"),
        .macOS("27.0"),
        .visionOS("27.0"),
    ],
    products: [
        .library(
            name: "SwiftUsdShell",
            targets: ["SwiftUsdShell"]
        ),
        .library(
            name: "SwiftUsdShellOpenUSD",
            targets: ["SwiftUsdShellOpenUSD"]
        ),
    ],
    dependencies: [
        .package(url: "https://github.com/apple/SwiftUsd.git", exact: "9.0.0"),
    ],
    targets: [
        .target(
            name: "SwiftUsdShell"
        ),
        .target(
            name: "SwiftUsdShellCxxHelpers",
            dependencies: [
                .product(name: "OpenUSD", package: "SwiftUsd"),
            ],
            publicHeadersPath: "include"
        ),
        .target(
            name: "SwiftUsdShellOpenUSD",
            dependencies: [
                "SwiftUsdShell",
                "SwiftUsdShellCxxHelpers",
                .product(name: "OpenUSD", package: "SwiftUsd"),
            ],
            swiftSettings: [
                .interoperabilityMode(.Cxx),
                .enableUpcomingFeature("AccessLevelOnImport"),
            ]
        ),
        .testTarget(
            name: "SwiftUsdShellTests",
            dependencies: ["SwiftUsdShell"]
        ),
    ],
    cxxLanguageStandard: .gnucxx17
)
