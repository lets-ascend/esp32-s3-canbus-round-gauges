import Foundation

// MARK: - AI-Powered Gauge Creator Service
// Synthesizes structured 360x360 LVGL / SwiftUI CustomGaugeSpec dials from natural-language prompts
// via Gemini Structured Outputs API, with an offline deterministic motorsport style engine fallback.

public actor AIGaugeGeneratorService {
    public static let shared = AIGaugeGeneratorService()

    public struct PresetPrompt: Identifiable, Sendable {
        public let id = UUID()
        public let label: String
        public let prompt: String
    }

    public static let curatedPrompts: [PresetPrompt] = [
        .init(
            label: "Porsche 993 VDO Amber",
            prompt: "Air-cooled Porsche 993 classic VDO warm amber boost & oil pressure dial on matte charcoal with 240 deg sweep"
        ),
        .init(
            label: "VW B5.5 Wolfsburg Indigo",
            prompt: "Authentic 2004 VW Passat B5.5 Wolfsburg deep indigo #080D29 night dial with crimson #FF1E1E twin-turbo 70 PSI boost arc"
        ),
        .init(
            label: "90s JDM Tomei Green",
            prompt: "90s JDM Skyline GT-R electroluminescent emerald green wideband lambda & boost dial with gold peak marker"
        ),
        .init(
            label: "BMW E46 M3 Competition",
            prompt: "BMW E46 M3 competition warm instrument orange pre-turbo EGT 1800F gauge with 8000 RPM redline strobe"
        ),
        .init(
            label: "Cyberpunk Nitrous / WMI",
            prompt: "Track-night neon magenta & electric cyan water-methanol + nitrous pressure dial with aggressive 290 degree arc"
        )
    ]

    private let apiKey: String?

    public init(apiKey: String? = ProcessInfo.processInfo.environment["GEMINI_API_KEY"]) {
        self.apiKey = apiKey
    }

    /// Generates a complete `CustomGaugeSpec` from a natural-language driver prompt.
    public func generateGauge(from prompt: String) async -> CustomGaugeSpec {
        let trimmed = prompt.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else {
            return Self.synthesizeOfflineSpec(from: "Daylight motorsport 70 PSI compound boost")
        }

        if let key = apiKey, !key.isEmpty,
           let cloudSpec = try? await generateViaGeminiAPI(prompt: trimmed, apiKey: key) {
            return cloudSpec
        }

        return Self.synthesizeOfflineSpec(from: trimmed)
    }

    // MARK: - Gemini API Structured JSON Synthesis

    private func generateViaGeminiAPI(prompt: String, apiKey: String) async throws -> CustomGaugeSpec {
        guard let url = URL(string: "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash:generateContent") else {
            throw URLError(.badURL)
        }

        var request = URLRequest(url: url)
        request.httpMethod = "POST"
        request.setValue("application/json", forHTTPHeaderField: "Content-Type")
        request.setValue(apiKey, forHTTPHeaderField: "x-goog-api-key")
        request.timeoutInterval = 12

        let systemInstruction = """
        You are ASCEND Studio's Motorsport HMI Designer for 360x360 round ESP32-S3 CAN gauges.
        Return ONLY valid JSON matching the requested schema with high-contrast automotive hex colors (#RRGGBB).
        Map primaryChannel integer 0..7: 0=Boost, 1=EGT, 2=OilPSI, 3=Lambda, 4=Injectables, 5=Drivetrain, 6=MagRide, 7=G-Meter.
        """

        let body: [String: Any] = [
            "systemInstruction": ["parts": [["text": systemInstruction]]],
            "contents": [["parts": [["text": prompt]]]],
            "generationConfig": [
                "responseMimeType": "application/json"
            ]
        ]

        request.httpBody = try JSONSerialization.data(withJSONObject: body)
        let (data, response) = try await URLSession.shared.data(for: request)
        guard let http = response as? HTTPURLResponse, (200..<300).contains(http.statusCode) else {
            throw URLError(.badServerResponse)
        }

        struct GeminiEnvelope: Decodable {
            struct Candidate: Decodable {
                struct Content: Decodable {
                    struct Part: Decodable { let text: String? }
                    let parts: [Part]
                }
                let content: Content
            }
            let candidates: [Candidate]?
        }

        let env = try JSONDecoder().decode(GeminiEnvelope.self, from: data)
        guard let jsonText = env.candidates?.first?.content.parts.first?.text,
              let specData = jsonText.data(using: .utf8) else {
            throw URLError(.cannotParseResponse)
        }

        return try JSONDecoder().decode(CustomGaugeSpec.self, from: specData)
    }

    // MARK: - Zero-Latency Offline Motorsport Style Engine (Trackside / Simulator Safe)

    public nonisolated static func synthesizeOfflineSpec(from prompt: String) -> CustomGaugeSpec {
        let lower = prompt.lowercased()

        // 1. Detect Primary Sensor Channel & Engineering Ranges
        var channel: PodRole = .compoundBoost
        var title = "BOOST PSI"
        var unit = "PSI"
        var minV = 0.0
        var maxV = 70.0
        var warnV = 54.0
        var critV = 64.0

        if lower.contains("egt") || lower.contains("exhaust") || lower.contains("pyro") {
            channel = .dualEgtRpm
            title = "PRE-TURBO EGT"
            unit = "°F"
            minV = 200; maxV = 1800; warnV = 1250; critV = 1550
        } else if lower.contains("oil") || lower.contains("vital") || lower.contains("coolant") {
            channel = .engineVitals
            title = "OIL PRESSURE"
            unit = "PSI"
            minV = 0; maxV = 100; warnV = 75; critV = 90
        } else if lower.contains("lambda") || lower.contains("afr") || lower.contains("wideband") || lower.contains("fuel") {
            channel = .fuelLambda
            title = "WIDEBAND λ"
            unit = "λ"
            minV = 0.65; maxV = 1.40; warnV = 1.05; critV = 1.20
        } else if lower.contains("meth") || lower.contains("wmi") || lower.contains("nitrous") || lower.contains("n2o") {
            channel = .triInjectables
            title = "WMI / NITROUS"
            unit = "%"
            minV = 0; maxV = 100; warnV = 85; critV = 96
        } else if lower.contains("gear") || lower.contains("trans") || lower.contains("diff") {
            channel = .drivetrain01E
            title = "TRANS TEMP"
            unit = "°F"
            minV = 100; maxV = 280; warnV = 225; critV = 250
        } else if lower.contains("g-force") || lower.contains("friction") || lower.contains("lap") {
            channel = .raceMaster
            title = "COMBINED G"
            unit = "G"
            minV = 0; maxV = 1.6; warnV = 1.2; critV = 1.45
        }

        // 2. Synthesize OEM / Motorsport Color Palette & Geometry
        var bg = "#07080B"
        var pri = "#00D8FF"
        var sec = "#38BDF8"
        var peak = "#FFB020"
        var red = "#FF1E1E"
        var sweep = 270.0
        var ticks = 8
        var badge = "AI CUSTOM"

        if lower.contains("porsche") || lower.contains("993") || lower.contains("964") || lower.contains("911") || lower.contains("vdo") || lower.contains("amber") {
            bg = "#0C0B0A"; pri = "#FF9F1C"; sec = "#E06D06"; peak = "#FFE066"; red = "#FF2A2A"
            sweep = 240; ticks = 7; badge = "STUTTGART VDO"
        } else if lower.contains("indigo") || lower.contains("vw") || lower.contains("b5") || lower.contains("wolfsburg") || lower.contains("passat") {
            bg = "#080D29"; pri = "#FF1E1E"; sec = "#2E5BFF"; peak = "#FFB020"; red = "#FF1E1E"
            sweep = 270; ticks = 8; badge = "B5.5 INDIGO"
        } else if lower.contains("jdm") || lower.contains("tomei") || lower.contains("defi") || lower.contains("green") || lower.contains("gt-r") {
            bg = "#060D09"; pri = "#00F59B"; sec = "#10B981"; peak = "#FACC15"; red = "#FF3355"
            sweep = 270; ticks = 9; badge = "JDM SPEC-R"
        } else if lower.contains("bmw") || lower.contains("e46") || lower.contains("e36") || lower.contains("m3") || lower.contains("orange") {
            bg = "#0D0806"; pri = "#FF5E1A"; sec = "#FF9933"; peak = "#FFD166"; red = "#FF1A1A"
            sweep = 260; ticks = 8; badge = "M-COMPETITION"
        } else if lower.contains("cyber") || lower.contains("neon") || lower.contains("magenta") || lower.contains("purple") || lower.contains("tokyo") {
            bg = "#0B0616"; pri = "#F72585"; sec = "#00F5D4"; peak = "#FEE440"; red = "#FF0054"
            sweep = 290; ticks = 10; badge = "NIGHT RUNNER"
        }

        if lower.contains("240") { sweep = 240 }
        if lower.contains("290") || lower.contains("300") { sweep = 290 }

        return CustomGaugeSpec(
            name: badge + " • " + title,
            promptUsed: prompt,
            primaryChannel: channel,
            titleLabel: title,
            unitLabel: unit,
            dialBgHex: bg,
            primaryArcHex: pri,
            secondaryArcHex: sec,
            peakMarkerHex: peak,
            redlineHex: red,
            sweepDegrees: sweep,
            majorTickCount: ticks,
            minVal: minV,
            maxVal: maxV,
            warnThreshold: warnV,
            critStrobeThreshold: critV,
            showInnerConcentricArc: !lower.contains("minimal"),
            styleBadge: badge
        )
    }
}
