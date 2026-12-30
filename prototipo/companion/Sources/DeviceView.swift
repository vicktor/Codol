import SwiftUI

/// The panel wakes only when the owner opens maintenance. A local timer
/// expires this snapshot without polling the board or keeping Wi-Fi active.
@MainActor
final class DeviceStore: ObservableObject {
    @Published private(set) var status: PanelStatus?
    @Published fileprivate var draft = PanelSettings(brightness: 5, volume: 0, lift: false, gestures: false)
    @Published fileprivate var message = ""
    @Published fileprivate var busy = false
    @Published fileprivate var deadline = Date.distantPast
    @Published fileprivate var lastRead = Date.distantPast

    private var client: PanelClient?
    private var timeout: Task<Void, Never>?

    fileprivate var changed: Bool { status.map { $0.settings != draft } ?? false }

    private func reset() {
        timeout?.cancel()
        timeout = nil
        client = nil
        status = nil
    }

    private func request(_ action: @escaping (PanelClient) async throws -> PanelStatus) {
        guard let client, !busy else { return }
        busy = true
        message = ""
        Task { [self] in
            defer { busy = false }
            do {
                let snapshot = try await action(client)
                guard client === self.client else { return }
                let now = Date()
                lastRead = now
                deadline = now.addingTimeInterval(TimeInterval(snapshot.seconds))
                draft = snapshot.settings
                status = snapshot
                timeout?.cancel()
                timeout = Task { [weak self] in
                    do { try await Task.sleep(for: .seconds(snapshot.seconds)) }
                    catch { return }
                    guard !Task.isCancelled else { return }
                    self?.reset()
                    self?.message = "El panel ha caducado. Vuelve a abrirlo para obtener otro PIN."
                }
            } catch {
                guard client === self.client else { return }
                if status == nil { reset() }
                switch error {
                case PanelError.expired, PanelError.locked, PanelError.unpaired: reset()
                case PanelError.notConfirmed:
                    if let status { draft = status.settings }
                default: break
                }
                message = error.localizedDescription
            }
        }
    }

    fileprivate func connect(address: String, pin: String) {
        guard status == nil, !busy else { return }
        do {
            client = try PanelClient(address: address)
            request { try await $0.pair(pin: pin) }
        } catch { message = error.localizedDescription }
    }

    fileprivate func refresh() { request { try await $0.read() } }

    fileprivate func apply() {
        let changes = draft
        request { try await $0.save(changes) }
    }

    fileprivate func close() {
        guard let client, !busy else { return }
        reset()
        message = ""
        busy = true
        Task {
            await client.logout()
            busy = false
        }
    }
}

private enum DeviceInk {
    static let base = Color(red: 10/255, green: 16/255, blue: 32/255)
    static let card = Color(red: 23/255, green: 34/255, blue: 57/255)
    static let mint = Color(red: 112/255, green: 230/255, blue: 207/255)
    static let soft = Color(red: 175/255, green: 191/255, blue: 217/255)
}

private extension View {
    func deviceSurface(_ color: Color = DeviceInk.card, inset: CGFloat = 18) -> some View {
        padding(inset).frame(maxWidth: .infinity, alignment: .leading)
            .background(color, in: RoundedRectangle(cornerRadius: inset + 3, style: .continuous))
    }

    func deviceCaption() -> some View {
        font(.subheadline).foregroundStyle(DeviceInk.soft)
            .fixedSize(horizontal: false, vertical: true)
    }
}

// Use the original property wrapper also on toolchains with a State macro.
private typealias DeviceState = SwiftUI.State

struct DeviceView: View {
    @ObservedObject var store: DeviceStore
    @DeviceState private var pin = ""
    #if os(macOS)
    @DeviceState private var simulation = false
    @DeviceState private var localAddress = ""
    #endif

    private var address: String {
        #if os(macOS)
        if simulation {
            let input = localAddress.trimmingCharacters(in: .whitespacesAndNewlines)
            return input.hasPrefix("http://127.0.0.1:") ? input : ""
        }
        #endif
        return "http://codol.local"
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            if !store.message.isEmpty {
                Label(store.message, systemImage: "exclamationmark.circle")
                    .font(.subheadline).foregroundStyle(Color.orange)
                    .fixedSize(horizontal: false, vertical: true)
            }
            if let status = store.status {
                connection(status)
                settings(status)
                Button("Cerrar sesión", action: store.close)
                    .frame(maxWidth: .infinity, minHeight: 44)
            } else {
                pairing
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .buttonStyle(.plain)
        .tint(DeviceInk.mint)
        .disabled(store.busy)
    }

    private func action(_ label: String, enabled: Bool, perform: @escaping () -> Void) -> some View {
        Button(action: perform) {
            Text(store.busy ? "Un momento…" : label)
                .font(.headline)
                .frame(maxWidth: .infinity, minHeight: 46)
                .foregroundStyle(DeviceInk.base)
                .background(DeviceInk.mint, in: Capsule())
        }
        .opacity(enabled ? 1 : 0.45)
        .disabled(!enabled)
    }

    private var pairing: some View {
        VStack(alignment: .leading, spacing: 15) {
            Label("Enlazar el panel", systemImage: "link")
                .font(.title3.bold()).foregroundStyle(DeviceInk.mint)
            #if os(macOS)
            Picker("Destino", selection: $simulation) {
                Text("Placa 1.75C").tag(false)
                Text("Simulador").tag(true)
            }
            .labelsHidden().pickerStyle(.segmented)
            .onChange(of: simulation) { _, _ in pin = ""; store.message = "" }
            if simulation {
                Text("En el emulador de Còdol, pulsa «Panel web». Copia aquí la dirección completa que aparece bajo el PIN.").deviceCaption()
                TextField("http://127.0.0.1:puerto", text: $localAddress)
                    .accessibilityLabel("Dirección del panel del simulador")
                    .textFieldStyle(.plain)
                    .deviceSurface(DeviceInk.base, inset: 12)
            } else {
                instructions
            }
            #else
            instructions
            #endif
            SecureField("PIN de seis cifras", text: $pin)
                .textFieldStyle(.plain).font(.body.monospacedDigit())
                #if os(iOS)
                .keyboardType(.numberPad)
                #endif
                .deviceSurface(DeviceInk.base, inset: 12)
            action("Conectar", enabled: pin.utf8.count == 6 &&
                   pin.utf8.allSatisfy { (48...57).contains($0) } && !address.isEmpty) {
                store.connect(address: address, pin: pin)
                pin = ""
            }
            Text("El panel dura diez minutos. Los ajustes se leen al conectar y solo se guardan cuando tú lo pides.").deviceCaption()
        }
        .deviceSurface()
    }

    private var instructions: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Conecta Còdol por USB. En reposo, mantén BOOT tres segundos y suelta el botón para ver el PIN.")
            Text("Usa la misma red Wi-Fi de confianza. El panel de codol.local usa HTTP sin cifrado.")
        }
        .deviceCaption()
    }

    private func connection(_ status: PanelStatus) -> some View {
        VStack(alignment: .leading, spacing: 11) {
            HStack {
                Label(status.sim ? "Simulador" : "Còdol 1.75C",
                      systemImage: status.sim ? "desktopcomputer" : "cpu")
                Spacer()
                Text(timerInterval: store.lastRead...store.deadline, countsDown: true)
                    .monospacedDigit().multilineTextAlignment(.trailing)
                    .frame(width: 72).accessibilityLabel("Tiempo de sesión restante")
            }
            .font(.headline).foregroundStyle(DeviceInk.mint)
            LabeledContent("Firmware", value: status.version)
            if let battery = status.battery {
                LabeledContent("Batería", value: "\(battery) %")
            }
            HStack {
                Text("Lectura \(store.lastRead, style: .time)").deviceCaption()
                Spacer()
                Button(action: store.refresh) {
                    Label("Actualizar", systemImage: "arrow.clockwise")
                        .foregroundStyle(DeviceInk.mint).frame(minHeight: 36)
                }
                .disabled(store.changed).opacity(store.changed ? 0.4 : 1)
            }
        }
        .deviceSurface()
    }

    private func settings(_ status: PanelStatus) -> some View {
        let updating = ["upload", "pending", "reboot"].contains(status.stage)
        return VStack(alignment: .leading, spacing: 13) {
            HStack {
                Text("Ajustes").font(.headline)
                Spacer()
                if store.changed {
                    Button("Deshacer") { store.draft = status.settings }
                        .foregroundStyle(DeviceInk.mint)
                }
            }
            level("Brillo", icon: "sun.max", value: $store.draft.brightness, minimum: 5)
            level("Volumen", icon: "speaker.wave.2", value: $store.draft.volume, minimum: 0)
            Divider()
            Toggle("Gestos", isOn: $store.draft.gestures)
            Toggle("Despertar al levantar", isOn: $store.draft.lift)
                .disabled(status.canLift == false)
            if status.canLift == false {
                Text("Este firmware solo permite despertar al tocar.").deviceCaption()
            }
            if updating {
                Text("Hay una actualización en curso. Espera a que termine antes de cambiar los ajustes.").deviceCaption()
            } else {
                action(store.changed ? "Guardar ajustes" : "Sin cambios", enabled: store.changed, perform: store.apply)
                Text(status.sim ? "Los cambios solo afectan al simulador." :
                    "El brillo cambia al guardar. Toca la placa para volver a Pelusa y aplicar los demás ajustes.").deviceCaption()
            }
        }
        .toggleStyle(.switch).disabled(updating).deviceSurface()
    }

    private func level(_ title: String, icon: String, value: Binding<Int>, minimum: Double) -> some View {
        VStack(spacing: 4) {
            HStack {
                Label(title, systemImage: icon)
                Spacer()
                Text("\(value.wrappedValue) %").monospacedDigit().foregroundStyle(DeviceInk.mint)
            }
            Slider(value: Binding(get: { Double(value.wrappedValue) },
                                  set: { value.wrappedValue = Int($0.rounded()) }),
                   in: minimum...100, step: 1)
                .accessibilityLabel(title)
                .accessibilityValue("\(value.wrappedValue) %")
        }
    }
}
