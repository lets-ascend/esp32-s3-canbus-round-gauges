import XCTest
@testable import AscendStudioKit

final class AscendStudioTests: XCTestCase {

    // MARK: - PodRole CAN ID Mapping

    func testPodRoleCanHexMappingAndCount() {
        XCTAssertEqual(PodRole.allCases.count, 8)
        for role in PodRole.allCases {
            XCTAssertEqual(role.id, role.rawValue)
            XCTAssertEqual(role.canRxHex, String(format: "0x%03X", 0x610 + role.rawValue))
            XCTAssertEqual(role.canTxHex, String(format: "0x%03X", 0x620 + role.rawValue))
            XCTAssertFalse(role.shortTitle.isEmpty)
            XCTAssertFalse(role.displayName.isEmpty)
        }
        XCTAssertEqual(PodRole.compoundBoost.canRxHex, "0x610")
        XCTAssertEqual(PodRole.compoundBoost.canTxHex, "0x620")
        XCTAssertEqual(PodRole.raceMaster.canRxHex, "0x617")
        XCTAssertEqual(PodRole.raceMaster.canTxHex, "0x627")
    }

    // MARK: - CustomGaugeSpec BLE Payload Serialization

    func testCustomGaugeSpecPayloadRoundTrip() throws {
        let original = CustomGaugeSpec(
            name: "STUTTGART VDO • BOOST PSI",
            promptUsed: "Porsche 993 amber 240 deg boost dial",
            primaryChannel: .compoundBoost,
            titleLabel: "BOOST PSI",
            unitLabel: "PSI",
            dialBgHex: "#0C0B0A",
            primaryArcHex: "#FF9F1C",
            secondaryArcHex: "#E06D06",
            peakMarkerHex: "#FFE066",
            redlineHex: "#FF2A2A",
            sweepDegrees: 240,
            majorTickCount: 7,
            minVal: 0,
            maxVal: 70,
            warnThreshold: 54,
            critStrobeThreshold: 64,
            showInnerConcentricArc: true,
            styleBadge: "STUTTGART VDO"
        )

        let payload = try original.toPodPayloadData(targetPod: 0)
        XCTAssertGreaterThan(payload.count, 0)
        XCTAssertLessThan(payload.count, 1024)

        let decoded = try JSONDecoder().decode(CustomGaugeSpec.self, from: payload)
        XCTAssertEqual(decoded, original)
    }

    // MARK: - Offline AI Gauge Style Synthesis

    func testOfflineSynthesisChannelCategoriesAndThemes() {
        let cases: [(prompt: String, channel: PodRole, badge: String, min: Double, max: Double, sweep: Double)] = [
            ("Porsche 993 VDO warm amber boost 240", .compoundBoost, "STUTTGART VDO", 0, 70, 240),
            ("VW B5.5 Passat indigo exhaust gas temperature egt", .dualEgtRpm, "B5.5 INDIGO", 200, 1800, 270),
            ("BMW E46 M3 orange oil pressure vitals", .engineVitals, "M-COMPETITION", 0, 100, 260),
            ("JDM Tomei GT-R green wideband lambda afr", .fuelLambda, "JDM SPEC-R", 0.65, 1.40, 270),
            ("Cyberpunk neon magenta water meth wmi 290", .triInjectables, "NIGHT RUNNER", 0, 100, 290),
            ("01E gearbox trans temp indicator", .drivetrain01E, "AI CUSTOM", 100, 280, 270),
            ("Lap sector friction circle g-force meter", .raceMaster, "AI CUSTOM", 0, 1.6, 270)
        ]

        for item in cases {
            let spec = AIGaugeGeneratorService.synthesizeOfflineSpec(from: item.prompt)
            XCTAssertEqual(spec.primaryChannel, item.channel, "Channel mismatch for '\(item.prompt)'")
            XCTAssertEqual(spec.styleBadge, item.badge, "Badge mismatch for '\(item.prompt)'")
            XCTAssertEqual(spec.minVal, item.min, accuracy: 0.001)
            XCTAssertEqual(spec.maxVal, item.max, accuracy: 0.001)
            XCTAssertEqual(spec.sweepDegrees, item.sweep, accuracy: 0.001)
            XCTAssertTrue(spec.showInnerConcentricArc)
        }

        let minimalSpec = AIGaugeGeneratorService.synthesizeOfflineSpec(from: "Minimal single arc boost 300 deg")
        XCTAssertFalse(minimalSpec.showInnerConcentricArc)
        XCTAssertEqual(minimalSpec.sweepDegrees, 290, accuracy: 0.001)
    }

    func testEmptyPromptAsyncFallbackUsesDefaultMotorsportDial() async {
        let svc = AIGaugeGeneratorService(apiKey: nil)
        let spec = await svc.generateGauge(from: "   \n  ")
        XCTAssertEqual(spec.primaryChannel, .compoundBoost)
        XCTAssertEqual(spec.titleLabel, "BOOST PSI")
        XCTAssertEqual(spec.unitLabel, "PSI")
        XCTAssertEqual(spec.maxVal, 70, accuracy: 0.001)
    }

    // MARK: - TelemetrySnapshot Simulation & Peak-Hold Alarms

    func testTelemetrySnapshotSimulationPeaksAndAlarms() {
        var snap = TelemetrySnapshot()
        snap.peakBoostPsi = 0
        snap.peakEgtF = 0
        snap.peakOilPsi = 0
        snap.peakG = 0

        // Full throttle sweep triggers HIGH EGT (> 1550 F) & latches peaks
        snap.stepSimulation(throttle: 1.0, phase: 0.0, injectedAlarm: .none)
        XCTAssertEqual(snap.activeAlarm, .highEgt)
        XCTAssertGreaterThan(snap.peakBoostPsi, 60.0)
        XCTAssertGreaterThanOrEqual(snap.peakEgtF, 1550)
        XCTAssertGreaterThan(snap.peakG, 0.9)

        let savedPeakBoost = snap.peakBoostPsi
        let savedPeakEgt = snap.peakEgtF

        // Stepping back down to idle must preserve monotonic peak-hold watermarks
        snap.stepSimulation(throttle: 0.05, phase: Double.pi, injectedAlarm: .none)
        XCTAssertEqual(snap.activeAlarm, .none)
        XCTAssertGreaterThanOrEqual(snap.peakBoostPsi, savedPeakBoost)
        XCTAssertGreaterThanOrEqual(snap.peakEgtF, savedPeakEgt)

        // Injected alarm overrides natural threshold state
        snap.stepSimulation(throttle: 0.2, phase: 0.5, injectedAlarm: .wmiFault)
        XCTAssertEqual(snap.activeAlarm, .wmiFault)
    }

    // MARK: - PodBLEManager State Transitions

    @MainActor
    func testPodBLEManagerRoleEcuAndBeamFlow() async {
        let ble = PodBLEManager()
        XCTAssertEqual(ble.connectedPods.count, 4)
        XCTAssertFalse(ble.isBeamingSpec)

        let targetId = ble.connectedPods[1].id
        ble.assignRole(.drivetrain01E, forPodID: targetId)
        XCTAssertEqual(ble.connectedPods[1].assignedRole, .drivetrain01E)
        XCTAssertTrue(ble.lastSyncStatus.contains("\(PodRole.drivetrain01E.rawValue * 65)ms Cascade"))

        ble.applyEcuPreset("OBD-II 500 kbps")
        XCTAssertEqual(ble.activeEcuProfile, "OBD-II 500 kbps")
        XCTAssertTrue(ble.lastSyncStatus.contains("OBD-II 500 kbps"))

        let spec = AIGaugeGeneratorService.synthesizeOfflineSpec(from: "Porsche 993 amber boost")
        await ble.beamCustomGauge(spec, toPodIndex: 2)
        XCTAssertFalse(ble.isBeamingSpec)
        XCTAssertEqual(ble.syncProgress, 1.0, accuracy: 0.0001)
        XCTAssertTrue(ble.lastSyncStatus.contains(spec.name))
    }
}
