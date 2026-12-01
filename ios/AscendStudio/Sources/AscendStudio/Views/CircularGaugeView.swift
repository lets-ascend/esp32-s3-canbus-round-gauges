import SwiftUI

// MARK: - Authentic 360x360 Circular Motorsport Gauge Renderer (SwiftUI Canvas)
// Mirrors src/ui/ui_gauges.cpp across all 8 native roles + custom AI Studio specs.

public struct CircularGaugeView: View {
    public let role: PodRole
    public let telemetry: TelemetrySnapshot
    public let themeMode: CockpitThemeMode
    public let customSpec: CustomGaugeSpec?
    public let strobeFlashOn: Bool

    public init(
        role: PodRole,
        telemetry: TelemetrySnapshot,
        themeMode: CockpitThemeMode,
        customSpec: CustomGaugeSpec? = nil,
        strobeFlashOn: Bool = false
    ) {
        self.role = role
        self.telemetry = telemetry
        self.themeMode = themeMode
        self.customSpec = customSpec
        self.strobeFlashOn = strobeFlashOn
    }

    private var palette: (bg: Color, primary: Color, secondary: Color, peak: Color, track: Color) {
        if themeMode == .customAI, let spec = customSpec {
            return (
                Color(hex: spec.dialBgHex),
                Color(hex: spec.primaryArcHex),
                Color(hex: spec.secondaryArcHex),
                Color(hex: spec.peakMarkerHex),
                Color.white.opacity(0.10)
            )
        }
        switch themeMode {
        case .vwIndigoNight:
            return (
                Color(hex: "#080D29"),
                Color(hex: "#FF1E1E"),
                Color(hex: "#2E5BFF"),
                Color(hex: "#FFB020"),
                Color(hex: "#162256")
            )
        default:
            var pri = Color(hex: "#00D8FF")
            if role == .dualEgtRpm {
                if telemetry.egtHpF >= 1500 { pri = Color(hex: "#FF1E1E") }
                else if telemetry.egtHpF >= 1250 { pri = Color(hex: "#FFB020") }
                else { pri = Color(hex: "#00E676") }
            }
            return (
                Color(hex: "#07080B"),
                pri,
                Color(hex: "#38BDF8"),
                Color(hex: "#FFB020"),
                Color(hex: "#181E29")
            )
        }
    }

    private var normalizedValue: Double {
        if themeMode == .customAI, let spec = customSpec {
            let raw = channelRawValue(for: spec.primaryChannel)
            let span = max(0.001, spec.maxVal - spec.minVal)
            return min(1.0, max(0.02, (raw - spec.minVal) / span))
        }
        switch role {
        case .compoundBoost: return min(1.0, telemetry.boostTotalPsi / 70.0)
        case .dualEgtRpm:    return min(1.0, max(0.0, Double(telemetry.egtHpF - 200) / 1600.0))
        case .engineVitals:  return min(1.0, telemetry.oilPsi / 100.0)
        case .fuelLambda:    return min(1.0, max(0.0, (1.40 - telemetry.lambda) / 0.75))
        case .triInjectables:return Double(telemetry.wmiDutyPct) / 100.0
        case .drivetrain01E: return Double(telemetry.gear) / 6.0
        case .magRide:       return telemetry.suspMode == .attack ? 0.78 : (telemetry.suspMode == .orinRL ? 0.94 : 0.42)
        case .raceMaster:    return min(1.0, hypot(telemetry.latG, telemetry.lonG) / 1.5)
        }
    }

    private func channelRawValue(for ch: PodRole) -> Double {
        switch ch {
        case .compoundBoost: return telemetry.boostTotalPsi
        case .dualEgtRpm:    return Double(telemetry.egtHpF)
        case .engineVitals:  return telemetry.oilPsi
        case .fuelLambda:    return telemetry.lambda
        case .triInjectables:return Double(telemetry.wmiDutyPct)
        case .drivetrain01E: return Double(telemetry.trans01EF)
        case .magRide:       return 78.0
        case .raceMaster:    return hypot(telemetry.latG, telemetry.lonG)
        }
    }

    private var centerReadout: String {
        if themeMode == .customAI, let spec = customSpec {
            let v = channelRawValue(for: spec.primaryChannel)
            return spec.maxVal <= 10 ? String(format: "%.2f", v) : (spec.maxVal <= 120 ? String(format: "%.1f", v) : "\(Int(v))")
        }
        switch role {
        case .compoundBoost: return String(format: "%.1f", telemetry.boostTotalPsi)
        case .dualEgtRpm:    return "\(telemetry.egtHpF)"
        case .engineVitals:  return String(format: "%.1f", telemetry.oilPsi)
        case .fuelLambda:    return String(format: "%.2f", telemetry.lambda)
        case .triInjectables:return "\(telemetry.wmiDutyPct)%"
        case .drivetrain01E: return "\(telemetry.gear)"
        case .magRide:       return telemetry.suspMode.rawValue
        case .raceMaster:    return String(format: "%.2fG", hypot(telemetry.latG, telemetry.lonG))
        }
    }

    private var secondaryLine: String {
        switch role {
        case .compoundBoost: return String(format: "LP %.1f PSI", telemetry.boostLpPsi)
        case .dualEgtRpm:    return "LP \(telemetry.egtLpF)  +\(telemetry.egtHpF - telemetry.egtLpF)F"
        case .engineVitals:  return "OIL \(telemetry.oilTempF)F  CLT \(telemetry.coolantF)F"
        case .fuelLambda:    return "TDM \(telemetry.tandemPsi)P  LFT \(String(format: "%.1f", telemetry.liftPsi))"
        case .triInjectables:return "WMI \(telemetry.wmiFlowCc)cc  N2O \(telemetry.nitrousPsi)P"
        case .drivetrain01E: return "01E \(telemetry.trans01EF)F  DIF \(telemetry.rearDiffF)F"
        case .magRide:       return "FL 1.1A  FR 1.3A"
        case .raceMaster:    return String(format: "Δ %.2fs", telemetry.sectorDeltaSec)
        }
    }

    private var bottomPillText: String {
        switch role {
        case .compoundBoost: return String(format: "%.1fkPa  %dF", telemetry.baroKpa, telemetry.iatF)
        case .dualEgtRpm:    return "\(telemetry.rpm) RPM"
        case .engineVitals:  return String(format: "%.1f V", telemetry.batteryVolts)
        case .fuelLambda:    return "FUEL \(telemetry.fuelTempF)F"
        case .triInjectables:return telemetry.nitrousArmed ? "N2O ARMED" : "N2O SAFE"
        case .drivetrain01E: return "\(telemetry.speedMph) MPH • SLIP \(telemetry.wheelSlipPct)%"
        case .magRide:       return "TAP MODE"
        case .raceMaster:    return "MARK LOG"
        }
    }

    public var body: some View {
        GeometryReader { geo in
            let side = min(geo.size.width, geo.size.height)
            let pal = palette
            let sweep = (themeMode == .customAI ? (customSpec?.sweepDegrees ?? 270.0) : 270.0)
            let startDeg = 90.0 + (360.0 - sweep) / 2.0
            let showInner = (themeMode == .customAI ? (customSpec?.showInnerConcentricArc ?? true) : true)

            ZStack {
                // CNC Bezel & Dial Surface
                Circle()
                    .fill(pal.bg)
                    .overlay(
                        Circle()
                            .strokeBorder(Color.white.opacity(0.16), lineWidth: side * 0.014)
                    )

                // Concentric Vector Arcs + Radial Scale Ticks
                Canvas { context, size in
                    let center = CGPoint(x: size.width / 2, y: size.height / 2)
                    let outerR = size.width * 0.41
                    let innerR = size.width * 0.345
                    let outerW = size.width * 0.046
                    let innerW = size.width * 0.020

                    let a0 = Angle.degrees(startDeg)
                    let aEnd = Angle.degrees(startDeg + sweep)
                    let aVal = Angle.degrees(startDeg + sweep * normalizedValue)

                    var trackPath = Path()
                    trackPath.addArc(center: center, radius: outerR, startAngle: a0, endAngle: aEnd, clockwise: false)
                    context.stroke(trackPath, with: .color(pal.track), style: StrokeStyle(lineWidth: outerW, lineCap: .round))

                    var valPath = Path()
                    valPath.addArc(center: center, radius: outerR, startAngle: a0, endAngle: aVal, clockwise: false)
                    context.stroke(valPath, with: .color(pal.primary), style: StrokeStyle(lineWidth: outerW, lineCap: .round))

                    if showInner {
                        var innerTrack = Path()
                        innerTrack.addArc(center: center, radius: innerR, startAngle: a0, endAngle: aEnd, clockwise: false)
                        context.stroke(innerTrack, with: .color(pal.track), style: StrokeStyle(lineWidth: innerW, lineCap: .round))

                        var innerVal = Path()
                        innerVal.addArc(center: center, radius: innerR, startAngle: a0, endAngle: Angle.degrees(startDeg + sweep * min(1.0, normalizedValue * 0.82)), clockwise: false)
                        context.stroke(innerVal, with: .color(pal.secondary), style: StrokeStyle(lineWidth: innerW, lineCap: .round))
                    }

                    // Major & Minor Ticks
                    let totalTicks = (customSpec?.majorTickCount ?? 8) * 3
                    for i in 0...totalTicks {
                        let frac = Double(i) / Double(totalTicks)
                        let rad = (startDeg + sweep * frac) * .pi / 180.0
                        let isMajor = i % 3 == 0
                        let r1 = size.width * (isMajor ? 0.445 : 0.455)
                        let r2 = size.width * 0.472
                        var tick = Path()
                        tick.move(to: CGPoint(x: center.x + cos(rad) * r1, y: center.y + sin(rad) * r1))
                        tick.addLine(to: CGPoint(x: center.x + cos(rad) * r2, y: center.y + sin(rad) * r2))
                        context.stroke(tick, with: .color(Color.white.opacity(isMajor ? 0.75 : 0.28)), lineWidth: isMajor ? 1.8 : 1.0)
                    }

                    // Peak-Hold Marker
                    let peakFrac = min(0.97, max(normalizedValue + 0.07, 0.84))
                    let peakRad = (startDeg + sweep * peakFrac) * .pi / 180.0
                    var peakTick = Path()
                    peakTick.move(to: CGPoint(x: center.x + cos(peakRad) * (outerR - outerW * 0.7), y: center.y + sin(peakRad) * (outerR - outerW * 0.7)))
                    peakTick.addLine(to: CGPoint(x: center.x + cos(peakRad) * (outerR + outerW * 0.7), y: center.y + sin(peakRad) * (outerR + outerW * 0.7)))
                    context.stroke(peakTick, with: .color(pal.peak), lineWidth: 3.0)
                }

                // Readout Stack
                VStack(spacing: side * 0.018) {
                    Text(themeMode == .customAI ? (customSpec?.titleLabel ?? role.shortTitle) : role.shortTitle)
                        .font(.system(size: side * 0.042, weight: .bold, design: .rounded))
                        .foregroundStyle(Color.white.opacity(0.68))

                    Text(themeMode == .customAI ? (customSpec?.styleBadge ?? "PEAK") : String(format: "PK %.1f", telemetry.peakBoostPsi))
                        .font(.system(size: side * 0.034, weight: .bold, design: .monospaced))
                        .foregroundStyle(pal.peak)
                        .padding(.horizontal, side * 0.04)
                        .padding(.vertical, side * 0.008)
                        .background(pal.peak.opacity(0.15), in: Capsule())

                    Text(centerReadout)
                        .font(.system(size: side * (centerReadout.count > 4 ? 0.135 : 0.175), weight: .heavy, design: .rounded))
                        .foregroundStyle(.white)
                        .monospacedDigit()
                        .lineLimit(1)
                        .minimumScaleFactor(0.6)

                    Text(secondaryLine)
                        .font(.system(size: side * 0.038, weight: .semibold, design: .monospaced))
                        .foregroundStyle(pal.secondary)

                    Text(bottomPillText)
                        .font(.system(size: side * 0.036, weight: .semibold, design: .monospaced))
                        .foregroundStyle(.white.opacity(0.9))
                        .padding(.horizontal, side * 0.05)
                        .padding(.vertical, side * 0.014)
                        .background(Color.white.opacity(0.08), in: Capsule())
                }
                .padding(side * 0.11)

                // Synchronized 6.02 Hz Red Perimeter Strobe
                if telemetry.activeAlarm != .none && strobeFlashOn {
                    Circle()
                        .strokeBorder(Color(hex: "#FF1E1E"), lineWidth: side * 0.048)
                    VStack {
                        Text("! \(telemetry.activeAlarm.rawValue) !")
                            .font(.system(size: side * 0.04, weight: .black, design: .monospaced))
                            .foregroundStyle(.white)
                            .padding(.horizontal, side * 0.045)
                            .padding(.vertical, side * 0.015)
                            .background(Color(hex: "#FF1E1E"), in: Capsule())
                            .padding(.top, side * 0.12)
                        Spacer()
                    }
                }
            }
            .frame(width: side, height: side)
        }
        .aspectRatio(1, contentMode: .fit)
    }
}
