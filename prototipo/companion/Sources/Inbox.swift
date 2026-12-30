import Foundation

// Local design lab only. Do not send forwarded notification data to the
// maintenance client, persist it, or reuse device permissions for the demo.
enum Channel: String, CaseIterable, Identifiable {
    case message = "Mensajes", mail = "Correo", meeting = "Calendario", delivery = "Envíos"
    var id: String { rawValue }
    var glyph: String {
        switch self {
        case .message: "bubble.left.fill"
        case .mail: "envelope.fill"
        case .meeting: "calendar"
        case .delivery: "shippingbox.fill"
        }
    }
    var pose: String {
        switch self {
        case .message: "saludar"
        case .mail: "correo"
        case .meeting: "calendario"
        case .delivery: "regalo"
        }
    }
    var headline: String {
        switch self {
        case .message: "Nuevo mensaje"
        case .mail: "Correo nuevo"
        case .meeting: "Próxima cita"
        case .delivery: "Nuevo aviso"
        }
    }
}

struct Notice: Identifiable, Equatable {
    let id: Int
    let channel: Channel
    let source, title, age: String
    let pages: [String]
    let suggestions: [String]
    var allowsReply: Bool { !suggestions.isEmpty }
    static let samples = [
        Notice(id: 1, channel: .message, source: "Laia", title: "¿Tomamos un café?", age: "Ahora",
               pages: ["Estoy en la cafetería de la esquina. ¿Vienes en diez minutos?"],
               suggestions: ["Voy en diez minutos", "Luego te llamo"]),
        Notice(id: 2, channel: .mail, source: "Taller Nord", title: "Tu prototipo está listo", age: "8 min",
               pages: ["Ya tenemos la carcasa de Còdol. Puedes pasar hoy hasta las siete.",
                       "Trae la pantalla para comprobar el ajuste antes de cerrar la caja."],
               suggestions: ["Paso esta tarde", "¿Abrís mañana?"]),
        Notice(id: 3, channel: .meeting, source: "Agenda", title: "Revisión de diseño", age: "20 min",
               pages: ["Revisión de diseño a las 17 h. Sala 3, primera planta."], suggestions: []),
        Notice(id: 4, channel: .delivery, source: "Paquetería", title: "Pedido en reparto", age: "1 h",
               pages: ["Tu paquete está en reparto. Llegará hoy entre las 16 y las 18 h."], suggestions: [])
    ]
}

struct DemoInbox {
    enum Screen: Equatable { case hidden, text(Int), choices, compose, review, done }
    private(set) var notices = Notice.samples
    private(set) var selectedID: Int? = Notice.samples.first?.id
    private(set) var opened = Set<Int>()
    private(set) var answered = Set<Int>()
    private(set) var muted = Set<Channel>()
    private(set) var concealed = true
    private(set) var screen: Screen = .hidden
    private(set) var draft = ""
    var available: [Notice] { notices.filter { !muted.contains($0.channel) } }
    var unread: Int { available.filter { !opened.contains($0.id) }.count }
    var current: Notice? { available.first { $0.id == selectedID } }
    var canReply: Bool {
        guard let n = current else { return false }
        return n.allowsReply && !answered.contains(n.id)
    }
    mutating func conceal(_ value: Bool) {
        concealed = value
        resetFocus()
    }
    mutating func mute(_ channel: Channel, _ mute: Bool) {
        if mute { muted.insert(channel) } else { muted.remove(channel) }
        if current == nil { selectedID = available.first?.id }
        resetFocus()
    }
    mutating func select(_ id: Int, reveal: Bool = false) {
        guard available.contains(where: { $0.id == id }) else { return }
        selectedID = id
        resetFocus()
        if reveal { read() }
    }
    mutating func step(_ delta: Int) {
        let list = available
        guard let index = list.firstIndex(where: { $0.id == selectedID }) else { return }
        select(list[(index + list.count + delta % list.count) % list.count].id)
    }
    mutating func resetFocus() {
        screen = .hidden
        draft = ""
    }
    mutating func read(page: Int = 0) {
        guard let note = current, note.pages.indices.contains(page) else { return }
        opened.insert(note.id)
        draft = ""
        screen = .text(page)
    }
    mutating func options() {
        guard case .text = screen, canReply else { return }
        screen = .choices
    }
    mutating func compose() {
        guard screen == .choices, canReply else { return }
        screen = .compose
    }
    // A reply is single-use, short enough for the round review, and bound
    // to the current sender. Navigating away always invalidates a draft.
    static let maxReply = 60
    mutating func review(_ value: String, for id: Int) {
        guard id == selectedID, canReply, screen == .choices || screen == .compose else { return }
        let text = value.split(whereSeparator: { $0.isWhitespace }).joined(separator: " ")
        guard !text.isEmpty, text.count <= Self.maxReply, !text.unicodeScalars.contains(where: {
            CharacterSet.controlCharacters.contains($0) || (0x202a...0x202e).contains($0.value) || (0x2066...0x2069).contains($0.value)
        }) else { return }
        draft = text
        screen = .review
    }
    mutating func confirmDemo(for id: Int) {
        guard id == selectedID, canReply, screen == .review, !draft.isEmpty else { return }
        answered.insert(id)
        draft = ""
        screen = .done
    }
    mutating func dismissCurrent() {
        guard let n = current else { return }
        notices.removeAll { $0.id == n.id }
        selectedID = available.first?.id
        resetFocus()
    }
    mutating func replay() {
        notices = Notice.samples
        selectedID = available.first?.id
        opened.removeAll()
        answered.removeAll()
        resetFocus()
    }
}
