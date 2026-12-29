import AppKit

// The panel supplies accelerometer samples only. The firmware's classifier
// decides which physical event actually occurred, including all its delays.
final class Motion175 {
    enum Scene { case off, ready, lifted, angry, muted, listening, summary }
    // Narrow the input for the firmware's A–Z bitmap font to fixed strings.
    enum Caption: String {
        case lifted = "TOCA PARA HABLAR"
        case muted = "MICRO APAGADO"
    }
    var settings = SimSettings175()
    private var sensor = motion175_t()
    private var clock: UInt64 = 0
    private var nextSample: UInt64 = 0
    private var start: UInt64 = 0
    private var awakeUntil: UInt64 = 0
    private var listenUntil: UInt64 = 0
    private var angryUntil: UInt64 = 0
    private var summaryUntil: UInt64 = 0
    private var powerPreview = false
    var showsBattery: Bool {
        powerPreview && !usb && clock < awakeUntil && !sensor.muted && !sensor.down
    }
    private var manual: (Int32,Int32,Int32)?
    private(set) var demo: Int?
    private(set) var usb = true
    private(set) var acceleration: (Int32,Int32,Int32) = (0,0,1000)
    var tilt: (Int32,Int32) { settings.gestures ? (sensor.tilt_x,sensor.tilt_y) : (0,0) }
    private(set) var manualMute = false
    var muted: Bool { sensor.muted || manualMute }
    var mutedVisible: Bool { usb || clock < awakeUntil }
    func setManualMute(_ value:Bool) {
        summaryUntil = 0
        powerPreview = false
        manualMute = value
        listenUntil = 0
        angryUntil = 0
        if !usb { awakeUntil = clock+8000 }
    }
    func wake(summary:Bool = false) {
        guard !sensor.down && !sensor.muted else { return }
        // A manual mic mute still allows an explicit, read-only summary.
        // Face-down privacy suppresses both and never opens a microphone.
        summaryUntil = summary ? clock+6000 : 0
        powerPreview = !summary && !usb
        if !usb { awakeUntil = clock+8000 }
        listenUntil = 0
        angryUntil = 0
    }
    var scene: Scene {
        if clock < summaryUntil && !sensor.down && !sensor.muted { return .summary }
        if muted { return .muted }
        if !usb && clock >= awakeUntil { return .off }
        if clock < listenUntil { return .listening }
        if clock < angryUntil { return .angry }
        if !usb { return .lifted }
        return .ready
    }

    init() { motion175_reset(&sensor,true) }

    func setPower(usb: Bool) {
        guard self.usb != usb else { return }
        summaryUntil = 0
        powerPreview = false
        self.usb = usb
        awakeUntil = 0
        listenUntil = 0
        angryUntil = 0
        if !sensor.muted {
            demo = nil
            manual = nil
            motion175_reset(&sensor,true)
        }
    }

    func select(_ trace: Int) {
        guard (0..<Int(DEMO_COUNT)).contains(trace) else { return }
        // Each trace starts in its own reference attitude. Retain the privacy
        // latch until the accelerometer confirms a stable face-up posture.
        summaryUntil = 0
        powerPreview = false
        let wasMuted = sensor.muted
        motion175_reset(&sensor,false)
        sensor.muted = wasMuted
        demo = trace
        manual = nil
        start = nextSample
    }

    func lean(x: Double,y: Double) {
        let scale = max(1,hypot(x,y)/0.94)
        let dx = x/scale, dy = y/scale
        manual = (Int32(dx*1000),Int32(dy*1000),Int32(max(0,1-dx*dx-dy*dy).squareRoot()*1000))
        demo = nil
    }

    func touch() {
        summaryUntil = 0
        powerPreview = false
        guard !muted && !sensor.down else { return }
        if scene == .listening {
            listenUntil = 0
            awakeUntil = 0
        } else {
            listenUntil = clock+8000
            awakeUntil = listenUntil
        }
        angryUntil = 0
    }

    func advance(milliseconds: UInt64) {
        let end = clock+milliseconds
        while nextSample <= end {
            clock = nextSample
            nextSample += 10
            var x: Int32 = 0, y: Int32 = 0, z: Int32 = 1000
            if let manual { (x,y,z) = manual }
            else if let demo {
                motion175_demo(Int32(demo),UInt32(min(clock-start,1600)),&x,&y,&z)
            }
            acceleration = (x,y,z)
            let events = motion175_feed(&sensor,UInt32(truncatingIfNeeded:clock),x,y,z)
            if events & UInt32(MOTION_MUTE) != 0 || (!usb && events & UInt32(MOTION_TABLE) != 0) {
                listenUntil = 0
                awakeUntil = 0
                angryUntil = 0
                summaryUntil = 0
                powerPreview = false
            }
            if muted { continue }
            if settings.lift && events & UInt32(MOTION_LIFT) != 0 && !usb && scene == .off {
                awakeUntil = clock+8000
                powerPreview = false
            }
            if scene == .off || !settings.gestures { continue }
            if events & UInt32(MOTION_SHAKE) != 0 && scene != .listening {
                angryUntil = clock+2000
            }
            if events & UInt32(MOTION_DOUBLE) != 0 && scene != .listening { touch() }
        }
        clock = end
    }

    static func verify() {
        let sim = Motion175()
        func gesture(_ trace: Int, _ expected: Scene) {
            sim.select(trace)
            // Irregular display ticks. Samples still advance at 100 Hz.
            for _ in 0..<25 { sim.advance(milliseconds:27); sim.advance(milliseconds:37) }
            precondition(sim.scene == expected, "Movimiento \(trace), estado \(sim.scene)")
        }
        sim.wake()
        precondition(sim.scene == .ready && !sim.showsBattery)
        gesture(Int(DEMO_LEFT),.ready)
        precondition(sim.tilt.0 < -350)
        gesture(Int(DEMO_RIGHT),.ready)
        precondition(sim.tilt.0 > 350)
        gesture(Int(DEMO_SHAKE),.angry)
        sim.advance(milliseconds:2500)
        precondition(sim.scene == .ready)
        gesture(Int(DEMO_DOUBLE),.listening)
        gesture(Int(DEMO_TABLE),.listening)
        gesture(Int(DEMO_DOWN),.muted)
        sim.touch()
        precondition(sim.scene == .muted)
        sim.setPower(usb:false)
        precondition(sim.scene == .muted)
        sim.setPower(usb:true)
        gesture(Int(DEMO_UP),.ready)
        gesture(Int(DEMO_TABLE),.ready)
        sim.setPower(usb:false)
        precondition(sim.scene == .off)
        gesture(Int(DEMO_DOUBLE),.off)
        gesture(Int(DEMO_LIFT),.lifted)
        gesture(Int(DEMO_DOUBLE),.listening)
        gesture(Int(DEMO_TABLE),.off)
        sim.touch()
        precondition(sim.scene == .listening)
        gesture(Int(DEMO_DOWN),.muted)
        gesture(Int(DEMO_UP),.off)
        sim.touch()
        sim.advance(milliseconds:8100)
        precondition(sim.scene == .off)
        gesture(Int(DEMO_LIFT),.lifted)
        sim.advance(milliseconds:8100)
        precondition(sim.scene == .off)
        sim.setPower(usb:true)
        sim.lean(x:1,y:0.2)
        sim.advance(milliseconds:300)
        precondition(sim.scene == .ready && sim.tilt.0 > 800 && sim.tilt.1 > 140)
        sim.settings.lift = false
        sim.settings.gestures = false
        sim.setPower(usb:false)
        gesture(Int(DEMO_LIFT),.off)
        sim.touch()
        sim.touch()
        sim.settings.lift = true
        gesture(Int(DEMO_LIFT),.lifted)
        gesture(Int(DEMO_DOUBLE),.lifted)
        sim.setPower(usb:true)
        gesture(Int(DEMO_SHAKE),.ready)
        gesture(Int(DEMO_LEFT),.ready)
        precondition(sim.tilt.0 == 0)
        gesture(Int(DEMO_DOWN),.muted)
        gesture(Int(DEMO_UP),.ready)
        sim.setPower(usb:false)
        precondition(!sim.showsBattery)
        sim.wake()
        precondition(sim.scene == .lifted && sim.showsBattery)
        sim.advance(milliseconds:8000)
        precondition(sim.scene == .off && !sim.showsBattery)
        sim.setManualMute(true)
        sim.wake()
        precondition(sim.showsBattery && sim.scene == .muted)
        sim.wake(summary:true)
        precondition(!sim.showsBattery)
        sim.advance(milliseconds:5999)
        precondition(sim.muted && sim.scene == .summary)
        sim.advance(milliseconds:1)
        precondition(sim.muted && sim.scene == .muted)
        gesture(Int(DEMO_DOWN),.muted)
        sim.wake(summary:true)
        precondition(sim.muted && sim.scene == .muted)
        gesture(Int(DEMO_UP),.muted)
        sim.touch()
        precondition(sim.scene == .muted)
        sim.advance(milliseconds:8100)
        precondition(!sim.mutedVisible)
        sim.wake(summary:true)
        precondition(sim.mutedVisible && sim.scene == .summary)
        sim.setPower(usb:true)
        sim.wake(summary:true)
        sim.advance(milliseconds:300)
        precondition(sim.muted && sim.scene == .summary)
        sim.touch()
        precondition(sim.scene == .muted)
        sim.setManualMute(false)
        sim.touch()
        precondition(sim.scene == .listening)
        print("1.75C · Levantar, inclinar, agitar, voltear, mesa, doble golpe, toque y reposo. Sin micrófono ni red.")
    }
}

// Read the position relative to the centre of the 1.75C. Dragging leaves
// the last orientation in place so the user can inspect Pelusa's reaction.
private final class MotionInput175: NSView {
    var onTilt: ((Double,Double) -> Void)?
    var onTap: (() -> Void)?
    private var anchor: NSPoint?
    private var dragging = false
    override var mouseDownCanMoveWindow: Bool { false }
    override func resetCursorRects() { addCursorRect(bounds,cursor:.openHand) }
    override func mouseDown(with event: NSEvent) {
        let p = convert(event.locationInWindow,from:nil)
        guard hypot(p.x-bounds.midX,p.y-bounds.midY) <= bounds.width/2 else { return }
        anchor = p
        dragging = false
    }
    override func mouseDragged(with event: NSEvent) {
        guard let anchor else { return }
        let p = convert(event.locationInWindow,from:nil)
        guard dragging || hypot(p.x-anchor.x,p.y-anchor.y)>4 else { return }
        dragging = true
        onTilt?(Double((p.x-bounds.midX)/bounds.midX),Double((bounds.midY-p.y)/bounds.midY))
    }
    override func mouseUp(with event: NSEvent) {
        if anchor != nil && !dragging { onTap?() }
        anchor = nil
        dragging = false
    }
}

private final class Level175: NSView {
    var tilt: (Int32,Int32) = (0,0) { didSet { needsDisplay = true } }
    override func draw(_ dirtyRect: NSRect) {
        let ring = NSBezierPath(ovalIn:bounds.insetBy(dx:4,dy:4))
        color(0x0b1626).setFill()
        ring.fill()
        color(0x39506c).setStroke()
        ring.stroke()
        NSBezierPath.strokeLine(from:NSPoint(x:4,y:bounds.midY),to:NSPoint(x:bounds.maxX-4,y:bounds.midY))
        NSBezierPath.strokeLine(from:NSPoint(x:bounds.midX,y:4),to:NSPoint(x:bounds.midX,y:bounds.maxY-4))
        let x = bounds.midX + CGFloat(tilt.0)*(bounds.midX-10)/1000
        let y = bounds.midY - CGFloat(tilt.1)*(bounds.midY-10)/1000
        color(0x68e4d3).setFill()
        NSBezierPath(ovalIn:NSRect(x:x-5,y:y-5,width:10,height:10)).fill()
    }
}

// This view owns a separate FaceView and no capture, player or network code.
// Replacing the whole content view avoids leaving another focusable control
// behind a sheet, and preserves the user's state when the panel is closed.
final class MotionPanel175: NSView {
    var onClose: (() -> Void)?
    private let simulation = Motion175()
    private let face = FaceView(frame:NSRect(x:15,y:224,width:400,height:400))
    private let power = NSSegmentedControl()
    private let battery = NSTextField(labelWithString:"")
    private let title = NSTextField(labelWithString:"")
    private let hint = NSTextField(labelWithString:"")
    private let numbers = NSTextField(labelWithString:"")
    private let level = Level175(frame:NSRect(x:485,y:113,width:80,height:80))
    private let touch = Pill()
    private var choices: [Pill] = []
    private var previousScene: Motion175.Scene?
    private var reference = ProcessInfo.processInfo.systemUptime
    override var acceptsFirstResponder: Bool { true }
    override func cancelOperation(_ sender: Any?) { close() }
    required init?(coder: NSCoder) { fatalError("Programmatic view") }
    override init(frame: NSRect) {
        super.init(frame:frame)
        wantsLayer = true
        layer?.backgroundColor = color(0x0b1626).cgColor
        let side = NSView(frame:NSRect(x:460,y:0,width:350,height:694))
        side.wantsLayer = true
        side.layer?.backgroundColor = color(0x101f33).cgColor
        addSubview(side)
        func label(_ text:String,_ rect:NSRect,_ size:CGFloat,_ tint:UInt32,_ weight:NSFont.Weight = .regular,
                   _ field:NSTextField = NSTextField(labelWithString:""),center:Bool = false) {
            field.frame = rect
            field.stringValue = text
            field.font = NSFont.systemFont(ofSize:size,weight:weight)
            field.textColor = color(tint)
            field.alignment = center ? .center : .left
            field.maximumNumberOfLines = 3
            field.lineBreakMode = .byWordWrapping
            addSubview(field)
        }
        func button(_ button:Pill,_ rect:NSRect,_ name:String,_ action:Selector) {
            button.frame = rect
            button.title = name
            button.isBordered = false
            button.setButtonType(.momentaryPushIn)
            button.target = self
            button.action = action
            addSubview(button)
        }
        label("Còdol",NSRect(x:30,y:619,width:154,height:38),29,0xf3f8ff,.bold)
        label("●  Micrófono apagado",NSRect(x:248,y:625,width:184,height:20),13,0x68e4d3,.semibold)
        addSubview(face)
        // The firmware font handles A–Z only. Keep the simulated percentage
        // in an AppKit overlay, separate from the Mac's actual power state.
        label("75 % · Batería simulada",NSRect(x:130,y:540,width:170,height:20),
              13,0x68e4d3,.semibold,battery,center:true)
        battery.wantsLayer = true
        battery.layer?.backgroundColor = color(0x102331).cgColor
        battery.layer?.cornerRadius = 10
        battery.isHidden = true
        let input = MotionInput175(frame:face.frame.insetBy(dx:25,dy:25))
        input.onTilt = { [weak self] x,y in self?.simulation.lean(x:x,y:y) }
        input.onTap = { [weak self] in self?.tapScreen() }
        input.toolTip = "Arrastra para inclinar. Haz clic para tocar la pantalla."
        addSubview(input)
        label("",NSRect(x:10,y:207,width:440,height:29),22,0xf3f8ff,.semibold,title,center:true)
        label("",NSRect(x:14,y:161,width:432,height:42),14,0xb6cadd,.regular,hint,center:true)
        button(touch,NSRect(x:85,y:99,width:290,height:43),"Tocar pantalla",#selector(tapScreen))
        label("Arrastra dentro del círculo para inclinar la pantalla.\nUn clic simula un toque.",NSRect(x:18,y:32,width:424,height:46),13,0x9fe0ff,.medium,center:true)
        label("Movimientos",NSRect(x:485,y:622,width:302,height:28),20,0xf3f8ff,.semibold)
        label("AMOLED 1.75C   /   QMI8658",NSRect(x:485,y:593,width:300,height:21),12,0x9fe0ff,.semibold)
        power.frame = NSRect(x:483,y:544,width:304,height:36)
        power.segmentCount = 2
        power.controlSize = .large
        power.trackingMode = .selectOne
        for (i,s) in ["USB","Batería"].enumerated() {
            power.setLabel(s,forSegment:i)
            power.setWidth(144,forSegment:i)
        }
        power.selectedSegment = 0
        power.target = self
        power.action = #selector(changePower)
        power.setAccessibilityLabel("Alimentación simulada")
        addSubview(power)
        label("Prueba un gesto",NSRect(x:485,y:495,width:300,height:26),16,0xf3f8ff,.semibold)
        let buttons = [(DEMO_LIFT,"Levantar"),(DEMO_TABLE,"Dejar en mesa"),
                       (DEMO_LEFT,"Izquierda"),(DEMO_RIGHT,"Derecha"),
                       (DEMO_SHAKE,"Agitar"),(DEMO_DOUBLE,"Doble golpe"),
                       (DEMO_DOWN,"Boca abajo"),(DEMO_UP,"Boca arriba")]
        for (i,item) in buttons.enumerated() {
            let b = Pill()
            b.tag = Int(item.0)
            button(b,NSRect(x:485+(i%2)*155,y:441-(i/2)*53,width:145,height:43),item.1,#selector(gesture(_:)))
            choices.append(b)
        }
        label("Aceleración simulada",NSRect(x:485,y:230,width:300,height:24),16,0xf3f8ff,.semibold)
        addSubview(level)
        label("",NSRect(x:585,y:119,width:200,height:66),14,0xb6cadd,.medium,numbers)
        numbers.font = NSFont.monospacedSystemFont(ofSize:14,weight:.medium)
        numbers.setAccessibilityLabel("Aceleración en milésimas de gravedad")
        let done = Pill()
        button(done,NSRect(x:485,y:37,width:300,height:44),"Volver al simulador",#selector(close))
        done.keyEquivalent = "\u{1b}"
        done.accent = 0x9fe0ff
        refresh()
    }

    func apply(_ settings: SimSettings175) {
        simulation.settings = settings
        face.alphaValue = settings.opacity
        for button in choices where [Int(DEMO_LEFT),Int(DEMO_RIGHT),Int(DEMO_DOUBLE),Int(DEMO_SHAKE)].contains(button.tag) {
            button.isEnabled = settings.gestures
            if !button.isEnabled { button.toolTip = "Activa los gestos en Panel web." }
        }
        previousScene = nil
        refresh()
    }
    var connectedUSB:Bool { simulation.usb }
    func setManualMute(_ value:Bool) {
        simulation.setManualMute(value)
        previousScene = nil
        refresh()
    }
    func physical(_ event:button175_event) {
        previousScene = nil
        switch event {
        case BTN175_WAKE: simulation.wake()
        case BTN175_TALK: simulation.touch()
        case BTN175_SUMMARY: simulation.wake(summary:true)
        case BTN175_PANEL:
            refresh()
            hint.stringValue = "El panel necesita alimentación por USB.\nCambia a USB y mantén BOOT durante 3 s."
            return
        default: break
        }
        refresh()
    }
    @objc private func close() { onClose?() }
    @objc private func changePower() {
        simulation.setPower(usb:power.selectedSegment == 0)
        refresh()
    }
    @objc private func gesture(_ sender:Pill) {
        simulation.select(sender.tag)
        refresh()
        if simulation.scene == .off {
            if !simulation.settings.lift {
                hint.stringValue = "Despertar al levantar está desactivado.\nToca la pantalla o cambia el ajuste en Panel web."
            } else if sender.tag == Int(DEMO_DOUBLE) {
                hint.stringValue = "El doble golpe requiere la pantalla encendida.\nPrueba «Levantar» o toca la pantalla."
            } else {
                hint.stringValue = "Levanta Còdol para ver a Pelusa.\nUn toque abre la escucha simulada."
            }
        }
    }
    @objc private func tapScreen() {
        simulation.touch()
        refresh()
    }
    func tick() {
        let now = ProcessInfo.processInfo.systemUptime
        let elapsed = UInt64(max(0,now-reference)*1000)
        // Do not play back hours of samples after a Mac sleep/wake cycle.
        reference = elapsed>1000 ? now : reference+Double(elapsed)/1000
        simulation.advance(milliseconds:min(1000,elapsed))
        refresh()
    }
    private func refresh() {
        let scene = simulation.scene
        battery.isHidden = !simulation.showsBattery
        face.screenOff = scene == .off || (scene == .muted && !simulation.mutedVisible)
        if previousScene != scene {
            previousScene = scene
            face.begin(scene == .listening ? 2 : 1,simulated:scene == .listening)
            face.motionCaption = nil
            switch scene {
            case .off:
                title.stringValue = "Pantalla apagada"
                hint.stringValue = !simulation.settings.lift ? "Despertar al levantar está desactivado.\nToca la pantalla o cambia el ajuste en Panel web." : "Levanta Còdol para ver a Pelusa.\nUn toque abre la escucha simulada."
            case .ready:
                face.sample = .gesture(PELUSA_RESPIRAR)
                title.stringValue = "Pelusa en espera"
                hint.stringValue = !simulation.settings.gestures ? "Gestos desactivados en el panel web.\nBoca abajo mantiene el silencio." : "Con USB, Pelusa sigue visible en la mesa.\nPrueba un doble golpe para simular la escucha."
            case .lifted:
                face.sample = .gesture(PELUSA_RESPIRAR)
                face.motionCaption = .lifted
                title.stringValue = "Pelusa se despierta"
                hint.stringValue = "La pantalla se enciende unos segundos.\nToca la pantalla para simular la escucha."
            case .angry:
                face.sample = .gesture(PELUSA_ENFADARSE)
                title.stringValue = "¡Qué mareo!"
                hint.stringValue = "Pelusa ha detectado una sacudida."
            case .summary:
                face.sample = .gesture(PELUSA_CALENDARIO)
                title.stringValue = "Resumen de ejemplo"
                hint.stringValue = "Simulación · Cita a las 12 h y dos mensajes.\nEl micrófono y la red siguen apagados."
            case .muted:
                face.sample = .gesture(PELUSA_DORMIR)
                face.motionCaption = .muted
                title.stringValue = "Escucha silenciada"
                hint.stringValue = simulation.manualMute ? "Haz doble clic en PWR para reactivar el micrófono." : "Còdol está boca abajo.\nPulsa «Boca arriba» para volver."
            case .listening:
                title.stringValue = "Escucha simulada"
                hint.stringValue = "El micrófono del Mac sigue apagado.\nEsta prueba no envía audio."
            }
            touch.title = scene == .listening ? "Cancelar escucha" : "Tocar pantalla"
            touch.isEnabled = !simulation.muted
            touch.accent = simulation.muted ? nil : 0x68e4d3
        }
        for button in choices {
            let active: UInt32? = simulation.demo == button.tag ? 0x68e4d3 : nil
            if button.accent != active { button.accent = active }
        }
        face.tilt = simulation.tilt
        face.needsDisplay = true
        level.tilt = simulation.tilt
        let a = simulation.acceleration
        let values = String(format:"X   %+5d mg\nY   %+5d mg\nZ   %+5d mg",a.0,a.1,a.2)
        if numbers.stringValue != values { numbers.stringValue = values }
    }
}
