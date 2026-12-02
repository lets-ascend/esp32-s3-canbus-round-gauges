// swift-tools-version: 5.10
import PackageDescription

let package = Package(
    name: "AscendStudio",
    platforms: [
        .iOS(.v17),
        .macOS(.v14)
    ],
    products: [
        .library(
            name: "AscendStudioKit",
            targets: ["AscendStudioKit"]
        )
    ],
    targets: [
        .target(
            name: "AscendStudioKit",
            path: "Sources/AscendStudio"
        ),
        .testTarget(
            name: "AscendStudioTests",
            dependencies: ["AscendStudioKit"],
            path: "Tests/AscendStudioTests"
        )
    ]
)
