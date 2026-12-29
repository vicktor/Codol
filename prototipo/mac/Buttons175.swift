import AppKit

// New screens and OTA revisions start with a clean decoder. Discard a BOOT
// already held or pressed while the confirmation is still appearing. A click
// goes through the full double-click window before it can authorize anything.
private struct KeySequence175 {
    private var decoder = buttons175_t()
    private var quietSince: UInt32?
    private var earlyDown = false
    private var quietMs: UInt32

    init(confirmAt time: UInt32? = nil, discarded:Bool = false) {
        quietSince = time
        quietMs = discarded ? UInt32(BTN175_DOUBLE_MS)+1 : 250
    }

    mutating func feed(_ time:UInt32, _ pwr:Bool, _ boot:Bool) -> button175_event {
        if let since = quietSince {
            if earlyDown || time &- since < quietMs {
                if boot || earlyDown {
                    earlyDown = boot
                    quietSince = time
                    // A second click following an ignored first click
                    // still belongs to the same double-click gesture.
                    quietMs = UInt32(BTN175_DOUBLE_MS)+1
                    decoder = buttons175_t()
                    return BTN175_NONE
                }
            } else {
                quietSince = nil
            }
        }
        let event = buttons175_feed(&decoder,time,pwr,boot)
        if event == BTN175_TALK && (pwr || boot || buttons175_busy(&decoder)) { return BTN175_NONE }
        return event
    }
}

// The two visible keys and the accessible menu both use the same timed
// edge classifier as the board. No double-click handler also fires a tap.
enum Press175: Int, CaseIterable {
    case wake, mute, powerOff, talk, summary, gallery, web
    var description: String {
        switch self {
        case .wake: return "PWR    ·    Despertar"
        case .mute: return "PWR ×2    ·    Silenciar o reactivar micro"
        case .powerOff: return "PWR 4 s    ·    Apagar"
        case .talk: return "BOOT    ·    Hablar o detener"
        case .summary: return "BOOT ×2    ·    Resumen de Empremta"
        case .gallery: return "BOOT 1,2 s    ·    Siguiente gesto"
        case .web: return "BOOT 3 s    ·    Panel web por USB"
        }
    }

    var event: button175_event {
        let power = self == .wake || self == .mute || self == .powerOff
        var state = buttons175_t(), result = BTN175_NONE
        func edge(_ time: UInt32, _ down: Bool) {
            let e = buttons175_feed(&state, time, power && down, !power && down)
            if e != BTN175_NONE { result = e }
        }
        edge(0,false); edge(100,true)
        switch self {
        case .mute,.summary: edge(180,false); edge(290,true); edge(370,false)
        case .powerOff: edge(4200,false)
        case .web: edge(3200,false)
        case .gallery: edge(1500,false)
        default: edge(180,false)
        }
        edge(4800,false)
        return result
    }

    static func verify() {
        let expected = [BTN175_WAKE,BTN175_MUTE,BTN175_OFF,BTN175_TALK,BTN175_SUMMARY,BTN175_GALLERY,BTN175_PANEL]
        precondition(allCases.map(\.event) == expected)
        var state = buttons175_t()
        precondition(buttons175_feed(&state, 100,false,true) == BTN175_NONE)
        precondition(buttons175_feed(&state, 160,false,false) == BTN175_NONE)
        precondition(buttons175_feed(&state, 340,false,false) == BTN175_NONE)
        precondition(buttons175_feed(&state, 610,false,false) == BTN175_TALK)
        precondition(buttons175_feed(&state, 920,false,false) == BTN175_NONE)
        // An early hold cannot authorize the operation when released.
        var keys = KeySequence175(confirmAt:100)
        precondition(keys.feed(120,false,true) == BTN175_NONE)
        precondition(keys.feed(600,false,false) == BTN175_NONE)
        precondition(keys.feed(900,false,true) == BTN175_NONE)
        precondition(keys.feed(950,false,false) == BTN175_NONE)
        precondition(keys.feed(1310,false,false) == BTN175_NONE)
        // Neither can a click in flight when a new OTA revision arrives.
        precondition(keys.feed(1320,false,true) == BTN175_NONE)
        precondition(keys.feed(1380,false,false) == BTN175_NONE)
        keys = KeySequence175(confirmAt:1390)
        precondition(keys.feed(1740,false,false) == BTN175_NONE)
        keys = KeySequence175(confirmAt:1300)
        precondition(keys.feed(1550,false,true) == BTN175_NONE)
        precondition(keys.feed(1610,false,false) == BTN175_NONE)
        precondition(keys.feed(1780,false,true) == BTN175_NONE)
        precondition(keys.feed(1860,false,false) == BTN175_SUMMARY)
        precondition(keys.feed(2220,false,false) == BTN175_NONE)
        precondition(keys.feed(2500,false,true) == BTN175_NONE)
        precondition(keys.feed(3700,false,false) == BTN175_GALLERY)
        precondition(keys.feed(4500,false,true) == BTN175_NONE)
        precondition(keys.feed(7500,false,false) == BTN175_PANEL)
        precondition(keys.feed(8100,false,true) == BTN175_NONE)
        precondition(keys.feed(8200,false,false) == BTN175_NONE)
        precondition(keys.feed(8550,false,false) == BTN175_NONE)
        precondition(keys.feed(8551,false,false) == BTN175_TALK)
        precondition(keys.feed(8951,false,false) == BTN175_NONE)
        print("1.75C · PWR y BOOT, doble clic, duración, confirmación nueva, galería, panel y resumen.")
    }
}

// These exercises carry no identifier, recipient, credentials or request.
enum Rehearsal175: Int, CaseIterable {
    case email = -1, appointment = -2
    var menuTitle: String {
        self == .email ? "Ensayar confirmación de correo…" : "Ensayar confirmación de cita…"
    }
    var title: String { self == .email ? "Correo de prueba" : "Cita de prueba" }
    var detail: String {
        self == .email ? "Simulación sin envío · «Gracias, Ana»" : "Simulación · Mover «Diseño» a las 16 h"
    }
    var outcome: String {
        self == .email ? "No se ha enviado ningún correo." : "No se ha modificado ninguna cita."
    }
}

private final class SideKey175: NSButton {
    var edge: ((Bool) -> Void)?
    var cancel: (() -> Void)?
    private let tint: UInt32
    private let symbol: NSImage?
    var held: TimeInterval? { didSet { needsDisplay = true } }
    private let duration: Double
    init(power: Bool) {
        tint = power ? 0x68e4d3 : 0x9fe0ff
        duration = power ? 4 : 3
        let config = NSImage.SymbolConfiguration(pointSize:17,weight:.semibold)
            .applying(.init(paletteColors:[color(tint)]))
        symbol = NSImage(systemSymbolName:power ? "power" : "mic.fill", accessibilityDescription:nil)?
            .withSymbolConfiguration(config)
        super.init(frame:NSRect(x:389,y:power ? 480 : 304,width:57,height:68))
        title = power ? "PWR" : "BOOT"
        isBordered = false
        setButtonType(.momentaryPushIn)
        target = self
        action = #selector(accessibleTap)
        setAccessibilityLabel("Botón lateral \(title)")
    }
    required init?(coder: NSCoder) { fatalError("Programmatic view") }
    override var mouseDownCanMoveWindow: Bool { false }
    override func resetCursorRects() {
        if isEnabled { addCursorRect(bounds,cursor:.pointingHand) }
    }
    override func mouseDown(with event: NSEvent) {
        if event.modifierFlags.contains(.control) { rightMouseDown(with:event); return }
        if isEnabled { edge?(true) }
    }
    override func mouseDragged(with event: NSEvent) {
        if held != nil && !bounds.insetBy(dx:-10,dy:-10).contains(convert(event.locationInWindow,from:nil)) {
            cancel?()
        }
    }
    override func mouseUp(with event: NSEvent) {
        guard held != nil else { cancel?(); return }
        if !isEnabled || !bounds.contains(convert(event.locationInWindow,from:nil)) { cancel?(); return }
        edge?(false)
    }
    @objc private func accessibleTap() {
        guard isEnabled, held == nil else { return }
        edge?(true)
        edge?(false)
    }
    override func draw(_ dirtyRect: NSRect) {
        let active = held != nil
        let ink = color(tint,isEnabled ? 1 : 0.35)
        let rect = bounds.insetBy(dx:2,dy:3).offsetBy(dx:0,dy:active ? -1 : 1)
        let bezel = NSBezierPath(roundedRect:rect.offsetBy(dx:0,dy:-2),xRadius:15,yRadius:15)
        color(0x040a14).setFill(); bezel.fill()
        let key = NSBezierPath(roundedRect:rect,xRadius:15,yRadius:15)
        color(active ? 0x24465f : 0x162941).setFill(); key.fill()
        (active ? ink : color(0x3c566d)).setStroke(); key.stroke()
        if let symbol {
            let size = symbol.size
            symbol.draw(in:NSRect(x:rect.midX-size.width/2,y:rect.midY+9-size.height/2,
                                  width:size.width,height:size.height),from:.zero,operation:.sourceOver,
                        fraction:isEnabled ? 1 : 0.35)
        }
        var label = title
        if let held, held > 0.25 {
            label = held >= duration ? "Suelta" : String(format:"%.1f s",held)
            let width = CGFloat(min(1,held/duration))*(rect.width-16)
            ink.setFill()
            NSBezierPath(roundedRect:NSRect(x:rect.minX+8,y:rect.minY+5,width:width,height:3),
                         xRadius:1.5,yRadius:1.5).fill()
        }
        let text = NSAttributedString(string:label,attributes:[
            .font:NSFont.monospacedDigitSystemFont(ofSize:11,weight:.bold),.foregroundColor:ink])
        text.draw(at:NSPoint(x:rect.midX-text.size().width/2,y:rect.minY+10))
    }
}

final class Buttons175: NSObject {
    enum Page { case home, pending, off, motion, panel, ota }
    var perform: ((button175_event) -> Void)?
    var rehearse: ((Rehearsal175) -> Void)?
    private let pwr = SideKey175(power:true), boot = SideKey175(power:false)
    private let menuButton = Pill()
    private var state = KeySequence175()
    private var confirming = false
    private func milliseconds(_ seconds:TimeInterval) -> UInt32 {
        UInt32(truncatingIfNeeded:UInt64(seconds*1000))
    }
    private var timer: Timer?
    private var pressed: SideKey175?
    private var start: TimeInterval = 0
    private var released: TimeInterval = 0
    private var minimumTime: TimeInterval = 0
    private var uptime: TimeInterval { ProcessInfo.processInfo.systemUptime }

    override init() {
        super.init()
        for key in [pwr,boot] {
            key.edge = { [weak self,weak key] down in
                guard let self, let key else { return }
                self.change(key,down:down)
            }
            key.cancel = { [weak self] in self?.reset(discarded:true) }
        }
        menuButton.frame = NSRect(x:137,y:619,width:98,height:32)
        menuButton.isBordered = false
        menuButton.title = "Botones  ▾"
        menuButton.setButtonType(.momentaryPushIn)
        menuButton.target = self
        menuButton.action = #selector(openMenu)
        menuButton.toolTip = "Prueba una pulsación corta, doble o larga con un solo clic."
    }
    deinit { timer?.invalidate() }

    func attach(to parent:NSView, page:Page) {
        for control in [pwr,boot,menuButton] {
            control.removeFromSuperview()
            parent.addSubview(control)
        }
        configure(page)
    }

    func configure(_ next:Page) {
        confirming = next == .pending || next == .ota
        reset()
        pwr.toolTip = next == .pending ? "Cancelar" : "Clic para despertar · Doble clic para el micro · 4 s y suelta para apagar."
        boot.isEnabled = next != .off && next != .panel
        switch next {
        case .panel: boot.toolTip = "Disponible al recibir una actualización válida."
        case .ota: boot.toolTip = "Confirma la instalación de prueba con un clic."
        case .off: boot.toolTip = "Despierta a Pelusa con PWR."
        case .pending: boot.toolTip = "Un clic confirma la acción en pantalla."
        case .motion: boot.toolTip = "Clic para simular escucha · Doble clic para un resumen de ejemplo · 3 s para el panel con USB."
        case .home: boot.toolTip = "Clic para grabar · Doble clic para el resumen · 1,2 s para la galería · 3 s para el panel."
        }
        let menu = NSMenu()
        func add(_ name:String,_ event:Press175) {
            let item = menu.addItem(withTitle:name,action:#selector(choose(_:)),keyEquivalent:"")
            item.tag = event.rawValue
            item.target = self
        }
        if next == .pending || next == .ota {
            add(next == .ota ? "BOOT    ·    Instalar prueba" : "BOOT    ·    Confirmar",.talk)
            add("PWR    ·    Cancelar",.wake)
        } else if next == .off {
            add("PWR    ·    Encender",.wake)
        } else if next == .panel {
            add("PWR 4 s    ·    Apagar",.powerOff)
        } else {
            for event in Press175.allCases {
                if event == .talk { menu.addItem(.separator()) }
                if next == .motion && event == .gallery { continue }
                if next == .motion && event == .talk { add("BOOT    ·    Simular escucha", event) }
                else if next == .motion && event == .summary { add("BOOT ×2    ·    Resumen de ejemplo",event) }
                else { add(event.description,event) }
            }
            if next == .home {
                menu.addItem(.separator())
                for sample in Rehearsal175.allCases {
                    let item = menu.addItem(withTitle:sample.menuTitle,action:#selector(choose(_:)),keyEquivalent:"")
                    item.tag = sample.rawValue
                    item.target = self
                }
            }
        }
        pwr.menu = menu
        boot.menu = menu
    }
    @objc private func openMenu() {
        pwr.menu?.popUp(positioning:nil,at:NSPoint(x:0,y:0),in:menuButton)
    }
    @objc private func choose(_ item:NSMenuItem) {
        guard item.menu === pwr.menu else { return }
        if let tap = Press175(rawValue:item.tag) { simulate(tap) }
        else if let sample = Rehearsal175(rawValue:item.tag) { reset(); rehearse?(sample) }
    }
    func simulate(_ tap:Press175) {
        if confirming && tap == .talk {
            guard boot.isEnabled && pressed == nil else { return }
            change(boot,down:true)
            change(boot,down:false)
            return
        }
        reset()
        perform?(tap.event)
    }
    func reset(discarded:Bool = false) {
        state = KeySequence175(confirmAt:confirming ? milliseconds(uptime) : nil,
                               discarded:discarded || pressed != nil)
        timer?.invalidate()
        timer = nil
        pressed?.held = nil
        pressed = nil
        minimumTime = 0
    }
    private func change(_ key:SideKey175,down:Bool) {
        let now = max(uptime,minimumTime)
        if down {
            if pressed != nil { reset() }
            start = now
            pressed = key
            if timer == nil {
                let t = Timer(timeInterval:0.015,repeats:true) { [weak self] _ in self?.feed() }
                timer = t
                RunLoop.main.add(t,forMode:.common)
            }
        } else {
            guard pressed === key else { return }
            key.held = nil
            pressed = nil
            // AppKit click events are already debounced. A trackpad or an
            // accessibility action can produce both edges in the same frame.
            minimumTime = max(now,start + Double(BTN175_DEBOUNCE_MS+1)/1000)
            released = minimumTime
        }
        feed()
    }
    private func feed() {
        let t = max(uptime,minimumTime)
        pressed?.held = max(0,t-start)
        let e = state.feed(milliseconds(t),pressed === pwr,pressed === boot)
        if e != BTN175_NONE {
            reset()
            perform?(e)
        } else if pressed == nil && t-released > 0.5 {
            reset()
        }
    }
}

// The optional status header is data, never free-form UI text. A missing
// or malformed field must not turn a partial result into a claim of no mail.
func summaryText175(_ raw: String?) -> String? {
    guard let raw, raw.utf8.count == 12,
          raw.range(of:#"^[0-9]{2},[0-9]{2},([0-9]{4}|----),[01]$"#,options:.regularExpression) != nil
    else { return nil }
    let parts = raw.split(separator:",")
    guard parts.count == 4, let events = Int(parts[0]), let mail = Int(parts[1]),
          events + mail <= 20, (parts[2] == "----") == (events == 0) else { return nil }
    let partial = parts[3] == "1"
    var next = ""
    if events > 0 {
        let hour = parts[2].prefix(2), minute = parts[2].suffix(2)
        guard let h = Int(hour), h < 24, let m = Int(minute), m < 60 else { return nil }
        next = (partial ? "Una cita a las " : "Próxima cita a las ") + "\(hour):\(minute)"
    }
    let count = events == 1 ? "1 cita pendiente" : "\(events) citas pendientes"
    let emails = mail == 1 ? "1 correo" : "\(mail) correos"
    return "Hoy · \(count) · \(emails)\n" + next + (partial ? (events == 0 ? "Resumen parcial" : " · Resumen parcial") : "")
}
