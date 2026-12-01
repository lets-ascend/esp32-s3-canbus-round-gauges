import Foundation
import SwiftUI

// MARK: - CAN Channels & Pod Roles (Mirrors include/mayo_can_1mbps.h & mayo_state.h)

public enum PodRole: Int, CaseIterable, Identifiable, Codable, Sendable {
    case compoundBoost = 0
    case dualEgtRpm = 1
    case engineVitals = 2
    case fuelLambda = 3
    case triInjectables = 4
    case drivetrain01E = 5
    case magRide = 6
    case raceMaster = 7

    public var id: Int { rawValue }

    public var canRxHex: String {
        String(format: "0x%03X", 0x610 + rawValue)
    }

    public var canTxHex: String {
        String(format: "0x%03X", 0x620 + rawValue)
    }

    public var shortTitle: String {
        switch self {
        case .compoundBoost: return "BOOST PSI"
        case .dualEgtRpm:    return "EGT DEG F"
        case .engineVitals:  return "OIL PSI"
        case .fuelLambda:    return "LAMBDA"
        case .triInjectables:return "INJECTABLES"
        case .drivetrain01E: return "01E DRIVETRAIN"
        case .magRide:       return "R8 MAG-RIDE"
        case .raceMaster:    return "RACE MASTER"
        }
    }

    public var displayName: String {
        switch self {
        case .compoundBoost: return "Pod 0 • Compound Boost"
        case .dualEgtRpm:    return "Pod 1 • Dual Pre-Turbo EGT"
        case .engineVitals:  return "Pod 2 • Engine Vitals"
        case .fuelLambda:    return "Pod 3 • Fuel & Wideband λ"
        case .triInjectables:return "Pod 4 • Tri-Injectables"
        case .drivetrain01E: return "Pod 5 • 01E Drivetrain"
        case .magRide:       return "Pod 6 • Active Mag-Ride"
        case .raceMaster:    return "Pod 7 • Orin Race Master"
        }
    }
}

public enum CockpitThemeMode: String, CaseIterable, Codable, Sendable {
    case daylightRace = "DAYLIGHT RACE"
    case vwIndigoNight = "B5.5 INDIGO"
    case customAI = "AI STUDIO"
}

public enum SafetyAlarm: String, Codable, Sendable {
    case none = ""
    case noCanBus = "NO CAN BUS"
    case highEgt = "HIGH EGT"
    case lowOilPsi = "LOW OIL PSI"
    case wmiFault = "WMI FAULT"
}

public enum SuspensionMode: String, CaseIterable, Codable, Sendable {
    case street = "STREET"
    case attack = "ATTACK"
    case orinRL = "ORIN-RL"
}

// MARK: - AI-Generated Custom 360x360 Gauge Specification (Synced to ESP32-S3 via BLE)

public struct CustomGaugeSpec: Codable, Equatable, Identifiable, Sendable {
    public var id: UUID
    public var name: String
    public var promptUsed: String
    public var primaryChannel: PodRole
    public var titleLabel: String
    public var unitLabel: String
    public var dialBgHex: String
    public var primaryArcHex: String
    public var secondaryArcHex: String
    public var peakMarkerHex: String
    public var redlineHex: String
    public var sweepDegrees: Double        // 210 .. 300 deg
    public var majorTickCount: Int         // 6 .. 12
    public var minVal: Double
    public var maxVal: Double
    public var warnThreshold: Double
    public var critStrobeThreshold: Double
    public var showInnerConcentricArc: Bool
    public var styleBadge: String

    public init(
        id: UUID = UUID(),
        name: String,
        promptUsed: String,
        primaryChannel: PodRole = .compoundBoost,
        titleLabel: String = "BOOST PSI",
        unitLabel: String = "PSI",
        dialBgHex: String = "#07080B",
        primaryArcHex: String = "#00D8FF",
        secondaryArcHex: String = "#38BDF8",
        peakMarkerHex: String = "#FFB020",
        redlineHex: String = "#FF1E1E",
        sweepDegrees: Double = 270,
        majorTickCount: Int = 8,
        minVal: Double = 0,
        maxVal: Double = 70,
        warnThreshold: Double = 55,
        critStrobeThreshold: Double = 64,
        showInnerConcentricArc: Bool = true,
        styleBadge: String = "MOTORSPORT"
    ) {
        self.id = id
        self.name = name
        self.promptUsed = promptUsed
        self.primaryChannel = primaryChannel
        self.titleLabel = titleLabel
        self.unitLabel = unitLabel
        self.dialBgHex = dialBgHex
        self.primaryArcHex = primaryArcHex
        self.secondaryArcHex = secondaryArcHex
        self.peakMarkerHex = peakMarkerHex
        self.redlineHex = redlineHex
        self.sweepDegrees = sweepDegrees
        self.majorTickCount = majorTickCount
        self.minVal = minVal
        self.maxVal = maxVal
        self.warnThreshold = warnThreshold
        self.critStrobeThreshold = critStrobeThreshold
        self.showInnerConcentricArc = showInnerConcentricArc
        self.styleBadge = styleBadge
    }

    /// Compact JSON payload (< 512 bytes) transmitted over BLE GATT to ESP32-S3 NVS
    public func toPodPayloadData(targetPod: Int) throws -> Data {
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.sortedKeys]
        return try encoder.encode(self)
    }
}

// MARK: - Live Telemetry Snapshot (50 Hz Stream / Hill-Climb Physics)

public struct TelemetrySnapshot: Sendable {
    public var boostTotalPsi: Double = 54.7
    public var boostLpPsi: Double = 30.6
    public var baroKpa: Double = 65.5
    public var iatF: Int = 100

    public var egtHpF: Int = 1447
    public var egtLpF: Int = 1279
    public var rpm: Int = 3726

    public var oilPsi: Double = 68.8
    public var oilTempF: Int = 221
    public var coolantF: Int = 199
    public var batteryVolts: Double = 14.0

    public var lambda: Double = 0.78
    public var tandemPsi: Int = 101
    public var liftPsi: Double = 8.6
    public var fuelTempF: Int = 84

    public var wmiDutyPct: Int = 75
    public var wmiFlowCc: Int = 1091
    public var propanePsi: Int = 178
    public var nitrousPsi: Int = 956
    public var nitrousArmed: Bool = true

    public var trans01EF: Int = 191
    public var rearDiffF: Int = 173
    public var speedMph: Int = 79
    public var gear: Int = 5
    public var wheelSlipPct: Int = 13

    public var suspMode: SuspensionMode = .attack
    public var latG: Double = 0.52
    public var lonG: Double = 0.81
    public var sectorDeltaSec: Double = -0.84

    // Peak-hold watermarks
    public var peakBoostPsi: Double = 58.4
    public var peakEgtF: Int = 1512
    public var peakOilPsi: Double = 74.0
    public var peakG: Double = 1.34

    public var activeAlarm: SafetyAlarm = .none

    public init() {}

    public mutating func stepSimulation(throttle: Double, phase: Double, injectedAlarm: SafetyAlarm) {
        let wave = sin(phase) * 0.04
        let load = min(1.0, max(0.05, throttle + wave))

        boostTotalPsi = (load * 68.0 * 10).rounded() / 10
        boostLpPsi = (load * 38.5 * 10).rounded() / 10
        egtHpF = Int(340 + load * 1260)
        egtLpF = Int(290 + load * 1060)
        rpm = Int(900 + load * 4100)
        oilPsi = ((18.0 + load * 62.0) * 10).rounded() / 10
        lambda = ((1.30 - load * 0.54) * 100).rounded() / 100
        wmiDutyPct = Int(load * 95)
        wmiFlowCc = Int(load * 1380)
        speedMph = Int(15 + load * 108)
        gear = max(1, min(6, Int(ceil(load * 6))))
        latG = sin(phase * 0.7) * (0.3 + load * 0.85)
        lonG = cos(phase * 0.5) * (0.2 + load * 0.75)

        peakBoostPsi = max(peakBoostPsi, boostTotalPsi)
        peakEgtF = max(peakEgtF, egtHpF)
        peakOilPsi = max(peakOilPsi, oilPsi)
        let gComb = hypot(latG, lonG)
        peakG = max(peakG, gComb)

        if injectedAlarm != .none {
            activeAlarm = injectedAlarm
        } else if egtHpF >= 1550 {
            activeAlarm = .highEgt
        } else if rpm > 1200 && oilPsi < 15.0 {
            activeAlarm = .lowOilPsi
        } else {
            activeAlarm = .none
        }
    }
}

// MARK: - Hex Color Utility

public extension Color {
    init(hex: String) {
        let cleaned = hex.trimmingCharacters(in: CharacterSet.alphanumerics.inverted)
        var int: UInt64 = 0
        Scanner(string: cleaned).scanHexInt64(&int)
        let r, g, b: UInt64
        switch cleaned.count {
        case 6:
            (r, g, b) = ((int >> 16) & 0xFF, (int >> 8) & 0xFF, int & 0xFF)
        default:
            (r, g, b) = (0, 216, 255)
        }
        self.init(
            .sRGB,
            red: Double(r) / 255.0,
            green: Double(g) / 255.0,
            blue: Double(b) / 255.0,
            opacity: 1.0
        )
    }
}
