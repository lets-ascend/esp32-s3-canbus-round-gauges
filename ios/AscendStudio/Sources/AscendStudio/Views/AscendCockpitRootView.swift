import SwiftUI

// MARK: - Root iOS App View: 8-Pod Live Cockpit + AI Gauge Creator + Wireless Pod Fleet

public struct AscendCockpitRootView: View {
    @StateObject private var ble = PodBLEManager()
    @State private var telemetry = TelemetrySnapshot()
    @State private var themeMode: CockpitThemeMode = .daylightRace
    @State private var selectedTab: Int = 0
    @State private var focusedPod: PodRole = .compoundBoost
    @State private var show8PodGrid: Bool = true
    @State private var throttleLoad: Double = 0.78
    @State private var injectedAlarm: SafetyAlarm = .none
    @State private var strobePhase: Bool = false

    // AI Gauge Studio State
    @State private var promptInput: String = "Air-cooled Porsche 993 classic VDO warm amber boost & oil pressure dial"
    @State private var activeAISpec: CustomGaugeSpec = AIGaugeGeneratorService.synthesizeOfflineSpec(
        from: "Air-cooled Porsche 993 classic VDO warm amber boost & oil pressure dial"
    )
    @State private var isGeneratingAI: Bool = false
    @State private var targetPodSlot: Int = 0

    public init() {}

    public var body: some View {
        TabView(selection: $selectedTab) {
            cockpitDashboardTab
                .tabItem {
                    Label("Cockpit", systemImage: "gauge.with.dots.needle.67percent")
                }
                .tag(0)

            aiGaugeCreatorTab
                .tabItem {
                    Label("AI Creator", systemImage: "wand.and.stars")
                }
                .tag(1)

            fleetSyncTab
                .tabItem {
                    Label("Pods & ECU", systemImage: "antenna.radiowaves.left.and.right")
                }
                .tag(2)
        }
        .preferredColorScheme(.dark)
        .task {
            var tick: Double = 0
            while !Task.isCancelled {
                try? await Task.sleep(nanoseconds: 83_000_000) // ~12 Hz UI / 6 Hz strobe half-period
                tick += 0.16
                strobePhase.toggle()
                telemetry.stepSimulation(throttle: throttleLoad, phase: tick, injectedAlarm: injectedAlarm)
            }
        }
    }

    // MARK: - Tab 1: 8-Pod Live Cockpit Dashboard (Matches C++ Dashboard)

    private var cockpitDashboardTab: some View {
        NavigationStack {
            ScrollView {
                VStack(spacing: 16) {
                    // Top Theme & Cluster Mode Controls
                    HStack(spacing: 8) {
                        Picker("Theme", selection: $themeMode) {
                            ForEach(CockpitThemeMode.allCases, id: \.self) { mode in
                                Text(mode.rawValue).tag(mode)
                            }
                        }
                        .pickerStyle(.segmented)

                        Button {
                            withAnimation(.snappy) { show8PodGrid.toggle() }
                        } label: {
                            Image(systemName: show8PodGrid ? "circle.grid.2x2.fill" : "circle.circle.fill")
                                .padding(8)
                                .background(Color.white.opacity(0.1), in: RoundedRectangle(cornerRadius: 8))
                        }
                    }

                    if show8PodGrid {
                        LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 14) {
                            ForEach(PodRole.allCases) { role in
                                CircularGaugeView(
                                    role: role,
                                    telemetry: telemetry,
                                    themeMode: themeMode,
                                    customSpec: role == .compoundBoost ? activeAISpec : nil,
                                    strobeFlashOn: strobePhase
                                )
                                .onTapGesture {
                                    focusedPod = role
                                    withAnimation(.snappy) { show8PodGrid = false }
                                }
                            }
                        }
                    } else {
                        CircularGaugeView(
                            role: focusedPod,
                            telemetry: telemetry,
                            themeMode: themeMode,
                            customSpec: activeAISpec,
                            strobeFlashOn: strobePhase
                        )
                        .frame(maxWidth: 340)
                        .padding(.vertical, 6)

                        ScrollView(.horizontal, showsIndicators: false) {
                            HStack(spacing: 8) {
                                ForEach(PodRole.allCases) { role in
                                    Button(role.shortTitle) {
                                        focusedPod = role
                                    }
                                    .font(.caption.monospaced().bold())
                                    .padding(.horizontal, 12)
                                    .padding(.vertical, 8)
                                    .background(focusedPod == role ? Color(hex: "#00D8FF").opacity(0.22) : Color.white.opacity(0.07), in: Capsule())
                                }
                            }
                        }
                    }

                    // Live Throttle & Bi-Directional CAN Action Deck
                    VStack(spacing: 12) {
                        HStack {
                            Text("LIVE CAN THROTTLE LOAD")
                                .font(.caption2.monospaced().bold())
                                .foregroundStyle(.secondary)
                            Spacer()
                            Text("\(Int(throttleLoad * 100))% WOT")
                                .font(.caption.monospaced().bold())
                                .foregroundStyle(Color(hex: "#00D8FF"))
                        }
                        Slider(value: $throttleLoad, in: 0.08...1.0)
                            .tint(Color(hex: "#00D8FF"))

                        HStack(spacing: 10) {
                            Button {
                                let all = SuspensionMode.allCases
                                let idx = (all.firstIndex(of: telemetry.suspMode) ?? 0) + 1
                                telemetry.suspMode = all[idx % all.count]
                            } label: {
                                Label("Susp: \(telemetry.suspMode.rawValue)", systemImage: "car.side.rear.open")
                                    .font(.caption.bold())
                                    .frame(maxWidth: .infinity)
                            }
                            .buttonStyle(.bordered)

                            Button {
                                injectedAlarm = (injectedAlarm == .none) ? .highEgt : .none
                            } label: {
                                Label(injectedAlarm == .none ? "Test 6Hz Alarm" : "Clear Alarm", systemImage: "exclamationmark.triangle.fill")
                                    .font(.caption.bold())
                                    .frame(maxWidth: .infinity)
                            }
                            .buttonStyle(.borderedProminent)
                            .tint(Color(hex: "#FF1E1E"))
                        }
                    }
                    .padding(14)
                    .background(Color.white.opacity(0.05), in: RoundedRectangle(cornerRadius: 14))
                }
                .padding()
            }
            .background(Color(hex: "#05070B"))
            .navigationTitle("ASCEND Cockpit")
        }
    }

    // MARK: - Tab 2: AI-Powered Gauge Creator

    private var aiGaugeCreatorTab: some View {
        NavigationStack {
            ScrollView {
                VStack(spacing: 16) {
                    // Live 360x360 Preview of AI-Generated Dial
                    CircularGaugeView(
                        role: activeAISpec.primaryChannel,
                        telemetry: telemetry,
                        themeMode: .customAI,
                        customSpec: activeAISpec,
                        strobeFlashOn: strobePhase
                    )
                    .frame(maxWidth: 290)

                    // Natural Language Prompt Box
                    VStack(alignment: .leading, spacing: 10) {
                        Label("AI MOTORSPORT GAUGE CREATOR", systemImage: "sparkles")
                            .font(.caption.monospaced().bold())
                            .foregroundStyle(Color(hex: "#00D8FF"))

                        TextField("Describe your dream gauge face, OEM era, sensor & colors...", text: $promptInput, axis: .vertical)
                            .lineLimit(2...4)
                            .padding(10)
                            .background(Color.black.opacity(0.45), in: RoundedRectangle(cornerRadius: 10))

                        ScrollView(.horizontal, showsIndicators: false) {
                            HStack(spacing: 8) {
                                ForEach(AIGaugeGeneratorService.curatedPrompts) { preset in
                                    Button(preset.label) {
                                        promptInput = preset.prompt
                                        Task { await runAIGeneration() }
                                    }
                                    .font(.caption2.bold())
                                    .padding(.horizontal, 10)
                                    .padding(.vertical, 6)
                                    .background(Color.white.opacity(0.09), in: Capsule())
                                }
                            }
                        }

                        Button {
                            Task { await runAIGeneration() }
                        } label: {
                            HStack {
                                if isGeneratingAI { ProgressView().tint(.black) }
                                Text(isGeneratingAI ? "Synthesizing 360×360 LVGL Dial..." : "✨ Generate Custom Gauge Face")
                                    .fontWeight(.heavy)
                            }
                            .frame(maxWidth: .infinity)
                            .padding(.vertical, 10)
                        }
                        .buttonStyle(.borderedProminent)
                        .tint(Color(hex: "#00D8FF"))
                        .foregroundStyle(.black)
                    }
                    .padding(14)
                    .background(Color.white.opacity(0.05), in: RoundedRectangle(cornerRadius: 14))

                    // Fine-Tuning & BLE OTA Beam Card
                    VStack(alignment: .leading, spacing: 12) {
                        HStack {
                            Text("ARC SWEEP: \(Int(activeAISpec.sweepDegrees))°")
                                .font(.caption.monospaced())
                            Slider(value: $activeAISpec.sweepDegrees, in: 210...300, step: 10)
                        }

                        Picker("Target Pod", selection: $targetPodSlot) {
                            ForEach(0..<8, id: \.self) { idx in
                                Text("Pod #\(idx)").tag(idx)
                            }
                        }
                        .pickerStyle(.segmented)

                        Button {
                            themeMode = .customAI
                            Task { await ble.beamCustomGauge(activeAISpec, toPodIndex: targetPodSlot) }
                        } label: {
                            Label(
                                ble.isBeamingSpec ? "Beaming over BLE 5.0..." : "Beam Face to Pod #\(targetPodSlot) (BLE OTA)",
                                systemImage: "bolt.horizontal.circle.fill"
                            )
                            .font(.subheadline.bold())
                            .frame(maxWidth: .infinity)
                            .padding(.vertical, 10)
                        }
                        .buttonStyle(.borderedProminent)
                        .tint(Color(hex: "#00E676"))
                        .foregroundStyle(.black)

                        Text(ble.lastSyncStatus)
                            .font(.caption2.monospaced())
                            .foregroundStyle(.secondary)
                    }
                    .padding(14)
                    .background(Color.white.opacity(0.05), in: RoundedRectangle(cornerRadius: 14))
                }
                .padding()
            }
            .background(Color(hex: "#05070B"))
            .navigationTitle("AI Gauge Studio")
        }
    }

    // MARK: - Tab 3: Wireless Pod Fleet & 1-Tap ECU Presets

    private var fleetSyncTab: some View {
        NavigationStack {
            List {
                Section("Connected ASCEND 360™ Pods (BLE 5.0)") {
                    ForEach(ble.connectedPods) { pod in
                        HStack {
                            VStack(alignment: .leading) {
                                Text(pod.name).font(.headline)
                                Text("\(pod.assignedRole.canRxHex) • \(pod.firmwareVersion) • \(pod.rssi) dBm")
                                    .font(.caption.monospaced())
                                    .foregroundStyle(.secondary)
                            }
                            Spacer()
                            Menu(pod.assignedRole.shortTitle) {
                                ForEach(PodRole.allCases) { role in
                                    Button(role.displayName) {
                                        ble.assignRole(role, forPodID: pod.id)
                                    }
                                }
                            }
                            .font(.caption.monospaced().bold())
                        }
                    }
                }

                Section("1-Tap ECU CAN Bus Protocol Preset") {
                    ForEach([
                        "Haltech Elite / Nexus (1 Mbps)",
                        "Link G4X / G4+ Generic Dash",
                        "MoTeC M1 / C125 Broadcast",
                        "MaxxECU / Holley EFI CAN",
                        "Hondata / KPro CAN Stream",
                        "OBD-II / VAG Active Bridge (500k/1M)"
                    ], id: \.self) { preset in
                        Button {
                            ble.applyEcuPreset(preset)
                        } label: {
                            HStack {
                                Text(preset)
                                Spacer()
                                if ble.activeEcuProfile == preset {
                                    Image(systemName: "checkmark.circle.fill")
                                        .foregroundStyle(Color(hex: "#00E676"))
                                }
                            }
                        }
                    }
                }
            }
            .navigationTitle("Fleet & ECU Sync")
        }
    }

    private func runAIGeneration() async {
        isGeneratingAI = true
        activeAISpec = await AIGaugeGeneratorService.shared.generateGauge(from: promptInput)
        isGeneratingAI = false
    }
}
