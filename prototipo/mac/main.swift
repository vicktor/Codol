import AppKit
import AVFoundation
import UniformTypeIdentifiers

let states = [REST, READY, LISTENING, THINKING, SPEAKING, LEARNING, FAILURE]
let titles = ["Descanso", "Saludo", "Escucha", "Pensando", "Voz", "Aprendizaje", "Error"]
let palette: [UInt32] = [0x79aafb, 0x2cc8fe, 0x31ebcb, 0xc3a3ff, 0xffac63, 0xe6ca73, 0xff657a]
func color(_ hex: UInt32, _ alpha: Double = 1) -> NSColor {
    NSColor(srgbRed: CGFloat(hex >> 16) / 255, green: CGFloat((hex >> 8) & 255) / 255,
            blue: CGFloat(hex & 255) / 255, alpha: alpha)
}

typealias Gesture = (name: String, id: pelusa_gesture)
let gestureGroups: [(name: String, choices: [Gesture])] = [
    ("Conversación", [
        ("Saludar", PELUSA_SALUDAR), ("Activar", PELUSA_ACTIVAR),
        ("Escuchar", PELUSA_ESCUCHAR), ("Preguntar", PELUSA_PREGUNTAR),
        ("Pensar", PELUSA_PENSAR), ("Contestar", PELUSA_CONTESTAR),
        ("Hablar", PELUSA_HABLAR)
    ]),
    ("Emociones", [
        ("Duda", PELUSA_DUDA), ("Preocuparse", PELUSA_PREOCUPARSE),
        ("Enfadarse", PELUSA_ENFADARSE), ("Abrazo", PELUSA_ABRAZO)
    ]),
    ("Celebraciones", [
        ("Éxito", PELUSA_EXITO), ("Cumpleaños", PELUSA_CUMPLEANOS),
        ("Felicitar", PELUSA_FELICITAR), ("Regalo", PELUSA_REGALO)
    ]),
    ("Tareas", [
        ("Calendario", PELUSA_CALENDARIO), ("Correo", PELUSA_CORREO),
        ("Buscar", PELUSA_BUSCAR)
    ]),
    ("Descanso", [
        ("Parpadear", PELUSA_PARPADEAR), ("Respirar", PELUSA_RESPIRAR),
        ("Dormir", PELUSA_DORMIR)
    ])
]
let gestures = gestureGroups.flatMap { $0.choices }
let mouthLabels = ["Silencio · M, B, P", "Apertura leve", "Apertura media", "A", "E", "I", "O", "U", "F"]
extension PelusaCharacter {
    static func gesture(_ code:String?) -> pelusa_gesture? {
        switch code {
        case "hug": return PELUSA_ABRAZO
        case "celebrate": return PELUSA_FELICITAR
        case "birthday": return PELUSA_CUMPLEANOS
        case "doubt": return PELUSA_DUDA
        case "mail": return PELUSA_CORREO
        case "calendar": return PELUSA_CALENDARIO
        case "question": return PELUSA_PREGUNTAR
        default: return nil
        }
    }
}

// One brief reaction after the last audio frame. It never occupies the mouth
// while speaking, holds up microphone restart or delays the next question.
struct ReplyReaction {
    let pose: pelusa_gesture
    let began: TimeInterval
    func frame(at time:TimeInterval) -> UInt32? {
        let age = time - began
        guard age >= 0, age < 1.4 else { return nil }
        return UInt32(age * (pose == PELUSA_CUMPLEANOS ? 1500 : 1000))
    }
    static func verify() {
        let names = ["hug","celebrate","birthday","doubt","mail","calendar","question"]
        let mapped = names.compactMap { PelusaCharacter.gesture($0)?.rawValue }
        precondition(Set(mapped).count == 7)
        precondition(PelusaCharacter.gesture("mail,calendar") == nil && PelusaCharacter.gesture(nil) == nil)
        let flash = ReplyReaction(pose:PELUSA_CUMPLEANOS,began:1)
        precondition(flash.frame(at:1) == 0 && flash.frame(at:2) == 1500 && flash.frame(at:2.41) == nil)
    }
}

enum PelusaSample {
    case gesture(pelusa_gesture)
    case mouth(UInt32)
}

final class Frame {
    private var pixels = [UInt16](repeating: 0, count: 480*480)
    private lazy var gravityScratch = [UInt16](repeating:0,count:240*240)
    private var rgba = [UInt32](repeating: 0, count: 480*480)
    func draw(_ state: Int, _ ms: UInt32, _ energy: UInt32, sample: PelusaSample? = nil, viseme: UInt32? = nil,
              tilt: (Int32,Int32)? = nil, motionCaption: Motion175.Caption? = nil) -> CGImage {
        switch sample {
        case .gesture(let id):
            face_draw_gesture(&pixels, id, ms)
        case .mouth(let index):
            face_draw(&pixels, SPEAKING, 0, 0, 0)
            face_draw_mouth(&pixels, index)
        case nil:
            face_draw(&pixels, states[state], ms, energy, codol_kws_count())
            if states[state] == SPEAKING, let viseme { face_draw_mouth(&pixels, viseme) }
        }
        if let tilt {
            gravity175_draw(&pixels, &gravityScratch, tilt.0, tilt.1)
        }
        if let motionCaption {
            letters(&pixels, motionCaption.rawValue, 386, 3, 18, 0xcefc)
        }
        for i in pixels.indices {
            let p = UInt32(pixels[i])
            let r = ((p >> 11) * 255) / 31
            let g = (((p >> 5) & 63) * 255) / 63
            let b = ((p & 31) * 255) / 31
            rgba[i] = 0xff000000 | (b << 16) | (g << 8) | r
        }
        let bytes = rgba.withUnsafeBytes { Data($0) }
        let provider = CGDataProvider(data: bytes as CFData)!
        return CGImage(width: 480, height: 480, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: 1920,
                       space: CGColorSpace(name: CGColorSpace.sRGB)!,
                       bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipLast.rawValue),
                       provider: provider, decode: nil, shouldInterpolate: true, intent: .defaultIntent)!
    }
}

// Analiza 50 ms de PCM16 mono a 16 kHz alrededor del tiempo real del
// reproductor. Una pausa o un salto del reloj no desincronizan la boca.
struct PlaybackMouth {
    let pcm: Data
    func at(_ seconds: TimeInterval) -> UInt32 {
        guard seconds.isFinite, seconds >= 0, pcm.count % 2 == 0,
              seconds < Double(pcm.count) / 32000 else { return 0 }
        let center = Int(seconds * 16000)
        let start = max(0,center - 400)
        let end = min(pcm.count / 2,center + 400)
        return withUnsafeTemporaryAllocation(of: Int16.self, capacity: end-start) { samples in
            let bytes = UnsafeMutableRawBufferPointer(samples)
            let first = pcm.startIndex+start*2
            _ = pcm.copyBytes(to:bytes, from:first..<(pcm.startIndex+end*2))
            return codol_viseme(samples.baseAddress, samples.count)
        }
    }
}

func wav(_ pcm: Data) -> Data {
    var out = Data()
    func put<T: FixedWidthInteger>(_ x: T) {
        var value = x.littleEndian
        withUnsafeBytes(of: &value) { out.append(contentsOf: $0) }
    }
    out.append(contentsOf: "RIFF".utf8)
    put(UInt32(36 + pcm.count))
    out.append(contentsOf: "WAVEfmt ".utf8)
    put(UInt32(16)); put(UInt16(1)); put(UInt16(1)); put(UInt32(16000))
    put(UInt32(32000)); put(UInt16(2)); put(UInt16(16))
    out.append(contentsOf: "data".utf8)
    put(UInt32(pcm.count)); out.append(pcm)
    return out
}

// Only a user-confirmed POST to the companion process on this Mac is allowed.
final class NoRedirect: NSObject, URLSessionTaskDelegate {
    func urlSession(_ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
                    newRequest request: URLRequest, completionHandler: @escaping (URLRequest?) -> Void) {
        completionHandler(nil)
    }
}
// Only display trusted labels. Separate manual relay sessions may omit
// their provider information, so never guess the recipient in the alert.
struct VoiceDisclosure {
    let name: String?
    let personal: Bool?
    init(provider: String?, personal: String?) {
        switch provider?.lowercased() {
        case "openai": name = "OpenAI"
        case "gemini": name = "Gemini"
        case "local": name = "En este Mac"
        default: name = nil
        }
        self.personal = personal == "1" ? true : personal == "0" ? false : nil
    }
    var recipient: String { name ?? "tu proveedor de IA" }
    var title: String { "¿Enviar esta grabación a \(recipient)?" }
    var details: String {
        var message = "Se enviará la última pregunta grabada a \(recipient). Las tomas de activación quedan en el Mac. La consulta puede consumir crédito de API."
        if personal != false {
            let when = personal == true ? "Si consultas el correo o la agenda" :
                "Si el servidor tiene activado el modo personal y consultas el correo o la agenda"
            message += "\n\n\(when), Empremta recibirá las fechas y las solicitudes de detalle de correos o citas. El proveedor podrá recibir hasta cuatro resultados breves con remitentes, asuntos, extractos u horarios. El acceso es de solo lectura."
            message += "\n\nCòdol no identifica a quien habla. Cualquier persona cerca del Mac podría oír datos personales."
        }
        return message + "\n\nLa respuesta se reproducirá con voz generada por IA."
    }
    var badge: String {
        let service = name ?? "Servidor local"
        guard let personal else { return "\(service) · Sesión manual" }
        return personal ? "\(service) · Empremta de solo lectura" : "\(service) · Sin acceso a Empremta"
    }
}

func makeRequest(_ pcm: Data, _ token: String, _ port: Int, summary:Bool = false) -> URLRequest? {
    let path = summary ? "summary" : "voice"
    guard (summary ? pcm.isEmpty : (8000...256000).contains(pcm.count)), pcm.count % 2 == 0,
          (1...65535).contains(port), token.range(of: #"^[a-zA-Z0-9._~-]{32,128}$"#, options: .regularExpression) != nil,
          !token.contains("\n"), !token.contains("\r"),
          let url = URL(string: "http://127.0.0.1:\(port)/\(path)") else { return nil }
    var req = URLRequest(url: url, timeoutInterval: 65)
    req.httpMethod = "POST"
    req.setValue("Bearer " + token, forHTTPHeaderField: "Authorization")
    req.setValue("application/octet-stream", forHTTPHeaderField: "Content-Type")
    req.setValue(String(pcm.count), forHTTPHeaderField: "Content-Length")
    req.httpBody = pcm
    return req
}
func validReply(_ d: Data, _ r: HTTPURLResponse) -> Bool {
    r.statusCode == 200 && r.mimeType == "application/octet-stream" &&
    (2...640000).contains(d.count) && d.count % 2 == 0 &&
    r.value(forHTTPHeaderField: "Content-Length") == String(d.count)
}

// Tiempos relativos al inicio de cada expresión. Las pausas del volumen
// de prueba dejan que se cierre la boca entre grupos de sílabas.
enum PelusaDemo {
    static let stages: [(start: TimeInterval, state: Int, title: String)] = [
        (0, 1, "¡Hola!"), (1.5, 2, "Escuchando"), (4.5, 3, "Pensando"),
        (6, 4, "Respondiendo"), (10.5, 0, "Descansando")
    ]
    static let duration: TimeInterval = 12

    static func volume(_ ms: UInt32) -> Float {
        let t = Double(ms % 1500) * 0.001
        guard t < 1.16 else { return 0 }
        let syllable = 0.5 - 0.5 * cos(2 * Double.pi * (3.4*t + 0.55*t*t))
        let accent = 0.72 + 0.23 * sin(11*t)
        return Float(100 * accent * syllable)
    }
}

func verify() throws {
    let source = AVAudioFormat(standardFormatWithSampleRate: 48000, channels: 1)!
    let capture = try Capture(source)
    let signal = AVAudioPCMBuffer(pcmFormat: source, frameCapacity: 4800)!
    signal.frameLength = 4800
    for i in 0..<4800 { signal.floatChannelData![0][i] = sin(Float(i) * 0.052) * 0.12 }
    for _ in 0..<5 { capture.accept(signal) }
    let (data, level, failed) = capture.snapshot()
    precondition(!failed && level > 0 && (15000...16000).contains(data.count))
    let clip = wav(data)
    precondition(clip.count == data.count + 44 && clip.suffix(data.count) == data)
    let openAI = VoiceDisclosure(provider:"openai",personal:"0")
    precondition(openAI.title.contains("OpenAI") && !openAI.details.contains("Empremta"))
    let gemini = VoiceDisclosure(provider:"gemini",personal:"1")
    precondition(gemini.title.contains("Gemini") && !gemini.details.contains("OpenAI"))
    precondition(gemini.details.contains("solo lectura") && gemini.details.contains("oír datos personales"))
    let manual = VoiceDisclosure(provider:"invalid-value",personal:nil)
    precondition(manual.name == nil && !manual.details.contains("invalid-value") && manual.details.contains("Si el servidor"))
    precondition(openAI.badge == "OpenAI · Sin acceso a Empremta")
    precondition(gemini.badge == "Gemini · Empremta de solo lectura")
    precondition(manual.badge == "Servidor local · Sesión manual")
    let dummy = String(repeating: "x", count: 32)
    let req = makeRequest(data, dummy, 8787)!
    precondition(req.url!.host == "127.0.0.1" && req.httpBody == data)
    precondition(makeRequest(Data(), dummy, 8787) == nil && makeRequest(data, dummy, 0) == nil)
    let summary = makeRequest(Data(),dummy,8787,summary:true)!
    precondition(summary.url!.path == "/summary" && summary.httpMethod == "POST")
    precondition(summary.value(forHTTPHeaderField:"Content-Length") == "0")
    precondition(summary.httpBody?.isEmpty == true && makeRequest(data,dummy,8787,summary:true) == nil)
    Press175.verify()
    precondition(summaryText175("02,05,1430,0") == "Hoy · 2 citas pendientes · 5 correos\nPróxima cita a las 14:30")
    precondition(summaryText175("00,00,----,1")?.contains("parcial") == true)
    precondition(summaryText175("01,03,1234,1")?.contains("Una cita a las 12:34") == true)
    for invalid in ["15,15,1445,1","00,00,2121,1","21,00,1215,0","01,99,1721,1","13,02,0099,0","12,04,2460,0","00,00,----,A", "02,05,1430,0\n"] {
        precondition(summaryText175(invalid) == nil)
    }
    precondition(!segment(data+Data(count:16000),flush:false,question:true).isEmpty)
    precondition(segment(Data(count:32000),flush:true,question:true).isEmpty)
    let response = HTTPURLResponse(url: req.url!, statusCode: 200, httpVersion: nil,
               headerFields: ["Content-Type":"application/octet-stream","Content-Length":String(data.count)])!
    precondition(validReply(data, response) && !validReply(data + Data([1]), response))
    for _ in 0..<90 { capture.accept(signal) }
    precondition(capture.snapshot().0.count == 256000)
    precondition(segment(Data(count: 64000), flush:true).isEmpty)
    var changing = Data(count: 6400)
    for i in 0..<16000 {
        let t = Double(i)/16000
        var sample = Int16(7000*sin(6.2831853*(150*t+1150*t*t))).littleEndian
        withUnsafeBytes(of: &sample) { changing.append(contentsOf:$0) }
    }
    precondition(segment(changing, flush: false).isEmpty)
    var interrupted = Data(changing.prefix(6400+16000))
    interrupted.append(Data(count: 12800)) // 400 ms in the middle
    precondition(segment(interrupted, flush:false).isEmpty)
    interrupted.append(changing.suffix(16000))
    interrupted.append(Data(count: 19840))
    let complete = segment(interrupted,flush:false)
    precondition(complete.count >= 22000)
    var withClick = Data(changing.prefix(6400+1920))
    withClick.append(Data(count:22400))
    precondition(segment(withClick,flush:false).isEmpty)
    withClick.append(changing)
    precondition(segment(withClick,flush:true).count >= 16000)
    let example = segment(changing, flush:true)
    precondition((4800...32000).contains(example.count))
    for _ in 0..<3 { precondition(codol_kws_train(example,example.count)) }
    var score: Float = 0
    precondition(codol_kws_match(example,example.count,&score) && score > 0.99)
    precondition(codol_kws_threshold() <= CODOL_KWS_THRESHOLD)
    precondition(codol_kws_match(complete,complete.count,&score))
    codol_kws_sensitivity(CODOL_STRICT)
    precondition(codol_kws_threshold() == CODOL_KWS_THRESHOLD)
    codol_kws_sensitivity(CODOL_SENSITIVE)
    precondition(abs(codol_kws_threshold() - 0.72) < 0.001)
    codol_kws_sensitivity(CODOL_AUTO)
    // Two phrases across unaligned input blocks, including the end of one
    // and the start of the next arriving during the same timer tick.
    let stream = ActivationStream()
    let both = interrupted + changing + Data(count: 24000)
    var events = [[Int16]]()
    for pos in stride(from: 0, to: both.count, by: 3507) {
        stream.feed(both.subdata(in:pos..<min(pos+3507,both.count))) { events.append($0) }
    }
    precondition(events == [complete,example])
    precondition(capture.snapshot(drain:true).0.count == 256000 && capture.snapshot().0.isEmpty)
    precondition(codol_kws_match(example,example.count,&score))
    precondition(codol_kws_correct(false) && !codol_kws_correct(false))
    precondition(!codol_kws_match(example,example.count,&score) && codol_kws_excluded())
    precondition(codol_kws_correct(true) && codol_kws_match(example,example.count,&score))
    let variation = Array(example.reversed())
    precondition(!codol_kws_match(variation,variation.count,&score))
    let oldLimit = codol_kws_threshold()
    precondition(codol_kws_correct(true) && !codol_kws_can_review())
    precondition(codol_kws_threshold() == oldLimit)
    precondition(codol_kws_match(variation,variation.count,&score))
    precondition(codol_kws_comparison_threshold() < oldLimit && codol_kws_comparison_threshold() >= 0.74)
    precondition(codol_kws_match(example,example.count,&score) && codol_kws_comparison_threshold() == oldLimit)
    precondition(!codol_kws_match(nil,0,&score) && !codol_kws_can_review())
    codol_kws_clear()
    precondition(codol_kws_count() == 0 && !codol_kws_can_review())
    for _ in 0..<3 { precondition(codol_kws_train(example,example.count)) }
    precondition(!codol_kws_match(variation,variation.count,&score))
    codol_kws_clear()
    let frame = Frame()
    let pictures = states.indices.map { frame.draw($0, 1700, 55).dataProvider!.data! as Data }
    precondition(Set(pictures).count == 7 && pictures[1] != frame.draw(1, 2830, 0).dataProvider!.data! as Data)
    // Aislar el gesto y la boca para que el movimiento del halo no baste.
    func region(_ image: CGImage, x: Int, y: Int, width: Int, height: Int) -> Data {
        let bytes = image.dataProvider!.data! as Data
        var result = Data(capacity: width * height * 4)
        for row in y..<(y + height) {
            let start = row * image.bytesPerRow + 4 * x
            result.append(bytes[start..<(start + 4 * width)])
        }
        return result
    }
    func mouthPixels(_ image: CGImage) -> Data {
        region(image, x: Int(PELUSA_MOUTH_X), y: Int(PELUSA_MOUTH_Y),
               width: Int(PELUSA_MOUTH_W), height: Int(PELUSA_MOUTH_H))
    }
    let mouths = (0..<UInt32(PELUSA_MOUTHS)).map { mouthPixels(frame.draw(4, 0, 0, sample: .mouth($0))) }
    precondition(Set(mouths).count == 9 && mouths.count == mouthLabels.count)
    precondition(mouthPixels(frame.draw(4, 500, 0)) != mouthPixels(frame.draw(4, 500, 100)))
    for i in mouths.indices {
        precondition(mouthPixels(frame.draw(4,500,40,viseme:UInt32(i))) == mouths[i])
    }
    let sound = PlaybackMouth(pcm: Data(count:16000) + chime() + Data(count:16000))
    precondition(sound.at(0.1) == 0 && sound.at(0.52) != 0 && sound.at(1.5) == 0)
    precondition(sound.at(-1) == 0 && sound.at(.infinity) == 0 && sound.at(20) == 0)
    precondition(PlaybackMouth(pcm:Data([1])).at(0) == 0)
    precondition(gestures.count == 21 && Set(gestures.map { $0.id.rawValue }) == Set(0..<PELUSA_GESTURES.rawValue))
    for gesture in gestures {
        func pixels(_ ms: UInt32) -> Data {
            region(frame.draw(1, ms, 0, sample: .gesture(gesture.id)),
                   x: Int(PELUSA_X), y: Int(PELUSA_Y), width: Int(PELUSA_SIZE), height: Int(PELUSA_SIZE))
        }
        // El parpadeo termina en 280 ms. Respirar empieza con una pausa de 600 ms.
        let first = pixels(0)
        precondition([130, 300, 800].contains { pixels($0) != first }, gesture.name)
    }
    let centered = region(frame.draw(1,0,0,sample:.gesture(PELUSA_RESPIRAR)),x:120,y:120,width:240,height:240)
    let tilted = region(frame.draw(1,0,0,sample:.gesture(PELUSA_RESPIRAR),tilt:(760,0)),x:120,y:120,width:240,height:240)
    precondition(centered != tilted)
    Motion175.verify()
    let volumes = stride(from: UInt32(0), to: 1500, by: 33).map(PelusaDemo.volume)
    precondition(volumes.min() == 0 && volumes.max()! > 80 && volumes.max()! <= 100)
    precondition(PelusaDemo.stages.map { states[$0.state] } == [READY, LISTENING, THINKING, SPEAKING, REST])
    print("Còdol OK · Pelusa v2, 7 expresiones, 21 gestos, 9 bocas, demo, PCM a 16 kHz, límite de 8 s, VAD, tres tomas, escucha continua, correcciones, borrado, WAV y contrato del relay. Sin micrófono ni red.")
}

final class FaceView: NSView {
    let frameSource = Frame()
    private(set) var state = 1
    private var started = ProcessInfo.processInfo.systemUptime
    var energy: UInt32 = 0
    var tilt: (Int32,Int32)?
    var motionCaption: Motion175.Caption?
    var screenOff = false
    var simulate = false
    var sample: PelusaSample?
    var viseme: UInt32?
    var reaction: ReplyReaction?
    private var level: Float = 0
    func begin(_ state: Int, simulated: Bool) {
        self.state = state
        started = ProcessInfo.processInfo.systemUptime
        simulate = simulated
        sample = nil
        reaction = nil
        viseme = nil
        level = 0
        energy = 0
        needsDisplay = true
    }
    var onClick: (() -> Void)?
    override func resetCursorRects() { addCursorRect(bounds, cursor: .pointingHand) }
    override func mouseDown(with event: NSEvent) {
        if event.modifierFlags.contains(.control), let menu {
            NSMenu.popUpContextMenu(menu, with: event, for: self)
        } else { onClick?() }
    }
    override func draw(_ dirtyRect: NSRect) {
        if screenOff {
            let circle = NSBezierPath(ovalIn:bounds.insetBy(dx:25,dy:25))
            NSColor.black.setFill()
            circle.fill()
            color(0x26374d).setStroke()
            circle.lineWidth = 2
            circle.stroke()
            return
        }
        let elapsed = ProcessInfo.processInfo.systemUptime - started
        let ms = UInt32(truncatingIfNeeded: UInt64(elapsed * 1000))
        let voice = [LISTENING, SPEAKING, LEARNING].contains(states[state])
        let target = voice ? (simulate ? PelusaDemo.volume(ms) : Float(energy)) : 0
        level += (target - level) * (target > level ? 0.65 : 0.25)
        let image: CGImage
        if let reaction, let instant = reaction.frame(at:ProcessInfo.processInfo.systemUptime) {
            image = frameSource.draw(state,instant,0,sample:.gesture(reaction.pose))
        } else {
            reaction = nil
            image = frameSource.draw(state, ms, UInt32(level), sample: sample, viseme: viseme, tilt: tilt, motionCaption: motionCaption)
        }
        let circle = bounds.insetBy(dx: 25, dy: 25)
        let ctx = NSGraphicsContext.current!.cgContext
        let strength = voice ? 0.09 + 0.14 * Double(level) / 100 : 0.10
        ctx.saveGState()
        ctx.setShadow(offset: .zero, blur: 25, color: color(palette[state],strength).cgColor)
        ctx.setFillColor(color(0x040a14).cgColor)
        ctx.fillEllipse(in: circle)
        ctx.restoreGState()
        ctx.addEllipse(in: circle); ctx.clip()
        ctx.draw(image, in: circle)
    }
}

final class Pill: NSButton {
    var accent: UInt32? { didSet { needsDisplay = true } }
    override func resetCursorRects() {
        if isEnabled { addCursorRect(bounds, cursor: .pointingHand) }
    }
    override func draw(_ dirtyRect: NSRect) {
        let radius = bounds.height / 2
        let shape = NSBezierPath(roundedRect: bounds, xRadius: radius, yRadius: radius)
        let base = color(accent ?? 0x20324a)
        base.withAlphaComponent(isHighlighted ? 0.75 : (isEnabled ? 1 : 0.45)).setFill()
        shape.fill()
        let ink = color(accent == nil ? 0xe9f3ff : 0x071627, isEnabled ? 1 : 0.42)
        let text = NSAttributedString(string: title, attributes: [
            .font: NSFont.systemFont(ofSize: 14, weight: .semibold), .foregroundColor: ink])
        text.draw(at: NSPoint(x: (bounds.width - text.size().width)/2, y: (bounds.height - text.size().height)/2))
    }
}

func chime() -> Data {
    var pcm = Data()
    for note in [523.25, 659.25, 783.99] {
        for i in 0..<3840 {
            let t = Double(i) / 16000
            let env = min(1.0, t * 80) * exp(-12*t) * min(1, (0.24-t)*50)
            var v = Int16(4600 * sin(t*2*Double.pi*note) * env).littleEndian
            withUnsafeBytes(of: &v) { pcm.append(contentsOf: $0) }
        }
    }
    return pcm
}

enum Mode { case recording, learn, match, live, conversation }
let failures = [
    ("Micrófono bloqueado", "Concede acceso en Privacidad y seguridad."),
    ("Silencio", "Sin actividad de voz durante la captura."),
    ("Frase muy larga", "La activación admite hasta dos segundos."),
    ("Toma rechazada", "Repite la frase sin ruido o saturación."),
    ("Sin coincidencia", "La frase no alcanza el umbral de similitud."),
    ("Sin conexión", "El servidor local no responde."),
    ("Límite de consultas", "El servidor ha rechazado la petición por cuota."),
    ("Tiempo agotado", "El proveedor no respondió a tiempo."),
    ("Audio inválido", "Respuesta vacía o con formato incorrecto.")
]

final class Preview: NSObject, NSApplicationDelegate, NSWindowDelegate {
    private var window: NSWindow!
    private let face = FaceView(frame: NSRect(x: 15, y: 224, width: 400, height: 400))
    private let buttons = Buttons175()
    private let isPreview = CommandLine.arguments.contains("--preview")
    private var manualMute = false, powered = true, direct = false
    private var permissionTicket = UUID()
    private var pending:(kind:Confirmation,deadline:Date)?
    private let status = NSTextField(labelWithString: "")
    private let detail = NSTextField(labelWithString: "")
    private let privacy = NSTextField(labelWithString: "")
    private let record = Pill(), replay = Pill(), erase = Pill(), send = Pill(), tone = Pill()
    private let learn = Pill(), match = Pill(), reset = Pill()
    private let live = Pill(), correct = Pill(), demo = Pill(), movements = Pill()
    private var motionPanel: MotionPanel175?
    private let maintenance = Pill(), meet = Pill()
    private var examples: MeetPelusa?
    private var replyPose: pelusa_gesture?
    private let simulatedBoard = SimBoard175()
    private var webPanel: Maintenance175?
    private var previousPage: NSView?
    private var stream: ActivationStream?
    private var lastHit = false
    private var liveSawPhrase = false
    // Keep counters and diagnostics independent as the user changes phrase.
    // Only numeric results and the decision live in this list, never audio.
    private struct Profile {
        struct Row {
            let text: String
            let id: Int?
            let prediction: Int?
            var truth: Int?
        }
        var sensitivity = 0, hits = 0, attempts = 0
        var recent: [Row] = []
        var lastFailure: String?
        mutating func add(_ row: String, id: Int? = nil, prediction: Int? = nil) {
            if recent.count == 12 { recent.removeFirst() }
            recent.append(Row(text:row, id:id, prediction:prediction))
            lastFailure = nil
        }
    }
    private let phrases = ["Hola, Còdol","Còdol","Ambas","IA Mac","AMOLED 1.75C"]
    private let neural = LocalDetector.load()
    private let phrasePicker = NSPopUpButton()
    private let history = NSButton()
    private var selected = 4
    private var phrase: String { phrases[selected] }
    private var paired: Bool { selected == 2 }
    private var usingAI: Bool { selected == 3 }
    private var board: Bool { selected == 4 }
    private var builtIn: Bool { board || usingAI }
    private var twoPhrases: Bool { paired || builtIn }
    private var captureLimit: Int { board ? Detector175.capacity : 128000 }
    private var canTest: Bool { board || (usingAI ? neural != nil : codol_kws_count() == 3) }
    private var canReview: Bool {
        if board {
            let profile = profiles[selected]
            return profile.lastFailure == nil && !profile.recent.isEmpty && profile.recent.last?.truth == nil
        }
        guard usingAI else { return codol_kws_can_review() }
        guard let neural, neural.canReview, let id = profiles[selected].recent.last?.id else { return false }
        return neural.annotation(id:id) == nil
    }
    private func discardReview() {
        codol_kws_discard_review()
        neural?.discardReview()
    }
    private var profiles = [Profile](repeating:Profile(), count:5)
    private var prompt: String { twoPhrases ? "Di «Hola, Còdol» o «Còdol»" : "Di «\(phrase)»" }
    private let boardHint = "Pulsa «Probar frase» y di «Hola, Còdol» o «Còdol».\nEl detector de la placa funciona sin tomas previas."
    private let aiHint = "Pulsa «Probar frase» y di «Hola, Còdol» o «Còdol».\nNo hacen falta tomas previas."
    private var demoStart: TimeInterval?
    private var resumeAt: Date?
    private var listening: Bool { mode == .live && engine != nil }
    private let mood = NSPopUpButton(), fault = NSPopUpButton()
    private let gesturePicker = NSPopUpButton(), mouthPicker = NSPopUpButton()
    private let previousSample = Pill(), nextSample = Pill()
    private var galleryIndex: Int?
    private var sampleCount: Int { gestures.count + mouthLabels.count }
    private let takes = NSTextField(labelWithString: "")
    private let sensitivity = NSPopUpButton()
    private let stats = NSTextField(labelWithString:"")
    private func showStats() {
        let fraction = "\(profiles[selected].hits)/\(profiles[selected].attempts)"
        let score = "Aciertos " + fraction
        stats.stringValue = builtIn ? "Activaciones " + fraction : paired ? "Ambas  ·  " + score : codol_kws_count() < 3 ?
            "El perfil se borra al salir." : String(format:"Base %.3f  ·  ", codol_kws_threshold()) + score
        history.isEnabled = idle && canTest
    }
    @objc private func changePhrase() {
        let next = phrasePicker.indexOfSelectedItem
        guard idle, phrases.indices.contains(next), selected != next else { return }
        let available = next == 4 ? true : next == 3 ? neural != nil : next == 2 ? codol_kws_both_ready() :
            codol_kws_select_profile(UInt32(next))
        guard available else { phrasePicker.selectItem(at:selected); return }
        discardReview()
        selected = next
        lastHit = false
        sensitivity.selectItem(at:board ? 5 : usingAI ? 4 : paired ? 3 : profiles[next].sensitivity)
        if board {
            update(1,"AMOLED 1.75C",boardHint)
            return
        }
        if usingAI {
            update(1,"IA local en el Mac",aiHint)
            return
        }
        if paired {
            update(1,"Dos frases activas","Di «Hola, Còdol» o solo «Còdol» en cada prueba.")
            return
        }
        let line = codol_kws_count() == 3 ? "Perfil listo. Prueba la frase o activa la escucha continua." :
            "Graba las tomas de este perfil. El otro se conserva."
        update(1,phrase,line)
    }
    private var aiLabels: [String] { [phrases[0], phrases[1], "Otra"] }
    private let aiColumns = " Nº  Seg.    Hola  Còdol   Otra   Sim.  Resultado"
    private var boardSummary: String {
        let marked = profiles[selected].recent.filter { $0.truth != nil }
        guard !marked.isEmpty else { return "Dos frases  ·  Sin entrenamiento" }
        let right = marked.filter { $0.truth == $0.prediction }.count
        return "Aciertos en pruebas marcadas  \(right)/\(marked.count)"
    }
    private func reportText() -> String {
        if board {
            return [boardSummary,profiles[selected].lastFailure ?? "Aún no has probado la frase."].joined(separator:"\n")
        }
        let rows = profiles[selected].recent.map { row -> String in
            guard let id = row.id, let truth = neural?.annotation(id:id) else { return row.text }
            return row.text + "  → " + aiLabels[truth]
        }
        let body = rows.isEmpty ? "Aún no has probado la frase." : rows.joined(separator:"\n")
        if usingAI {
            return ["Puntuaciones del detector local para cada frase.",
                    "Correcciones en memoria · \(neural?.count ?? 0)", "",
                    aiColumns, body, "",
                    "* Se aplicó un ajuste.    → Tu corrección",
                    "Las correcciones se borran al cerrar Còdol."].joined(separator:"\n")
        }
        let heading = paired ? "Cada frase usa su propio perfil y umbral." :
            String(format:"Parecido entre tomas %.3f    ·    Umbral base %.3f",
                             codol_kws_consistency(),codol_kws_threshold())
        let counts = paired ? "Cada fila muestra el perfil más afín y su decisión." :
            String(format:"Ejemplos guardados   %d a favor   ·   %d en contra",
                            codol_kws_corrections(true),codol_kws_corrections(false))
        return [heading,counts,"","Duración  Mejor  Segunda  Umbral  Resultado", body,
                "","* El aprendizaje cambió la decisión.",
                paired ? "+ Perfil confirmado    − Ninguna de las dos" :
                    "+ Frase confirmada    − Otra frase"].joined(separator:"\n")
    }
    @objc private func showHistory() {
        guard idle && history.isEnabled else { return }
        let sheet = NSAlert()
        sheet.messageText = "Últimas pruebas · " + phrase
        if builtIn && !profiles[selected].recent.isEmpty {
            showDetectorHistory(sheet)
            return
        }
        sheet.informativeText = "Hasta 12 intentos de este perfil. Solo se muestran resultados locales."
        let field = NSTextField(labelWithString:profiles[selected].lastFailure ?? reportText())
        field.font = NSFont.monospacedSystemFont(ofSize:12, weight:.regular)
        field.isSelectable = true
        field.maximumNumberOfLines = 0
        field.sizeToFit()
        sheet.accessoryView = field
        sheet.addButton(withTitle:"Cerrar")
        sheet.beginSheetModal(for: window, completionHandler:nil)
    }
    // Keep the original prediction and scores visible when revising a label.
    // The detector owns annotations, including those made via the last-try button.
    private func showDetectorHistory(_ sheet: NSAlert) {
        let profile = profiles[selected]
        sheet.informativeText = (board ? """
        Marca lo que dijiste para medir los aciertos sin modificar el detector.
        Umbral de la placa 0,95. El guion indica que no hubo una puntuación de activación.
        """ : """
        Marca lo que dijiste en cada intento. «Hola» indica «Hola, Còdol».
        «Sim.» mide el parecido con tus ejemplos de 0 a 1. El asterisco indica un ajuste.
        """) + (profile.lastFailure.map { "\n" + $0 } ?? "")
        let height = CGFloat(profile.recent.count) * 28
        let panel = NSView(frame:NSRect(x:0,y:0,width:564,height:height+26))
        func label(_ text:String, x:CGFloat, y:CGFloat, heading:Bool = false) {
            let field = NSTextField(labelWithString:text)
            field.font = NSFont.monospacedSystemFont(ofSize:12, weight:heading ? .semibold : .regular)
            field.textColor = heading ? .secondaryLabelColor : .labelColor
            field.sizeToFit()
            field.setFrameOrigin(NSPoint(x:x,y:y+6))
            panel.addSubview(field)
        }
        label(board ? " Nº  Seg.   Puntuación   Resultado" : aiColumns,x:0,y:height,heading:true)
        label("Lo que dije",x:432,y:height,heading:true)
        var choices: [(id:Int, picker:NSPopUpButton)] = []
        for (index,row) in profile.recent.enumerated() {
            guard let id = row.id else { continue }
            let y = height - CGFloat(index + 1) * 28
            label(row.text,x:0,y:y)
            label("→",x:404,y:y)
            let picker = NSPopUpButton(frame:NSRect(x:424,y:y,width:140,height:26),pullsDown:false)
            picker.autoenablesItems = false
            picker.addItems(withTitles:["Sin marcar"] + aiLabels)
            if let truth = board ? row.truth : neural?.annotation(id:id) {
                picker.selectItem(at:truth+1)
                picker.item(at:0)?.isEnabled = board
            }
            picker.setAccessibilityLabel("Lo que dije en el intento \(profile.attempts-profile.recent.count+index+1)")
            choices.append((id,picker))
            panel.addSubview(picker)
        }
        sheet.accessoryView = panel
        sheet.addButton(withTitle:"Aplicar")
        sheet.addButton(withTitle:"Cancelar").keyEquivalent = "\u{1b}"
        sheet.beginSheetModal(for:window) { [weak self] response in
            guard response == .alertFirstButtonReturn else { return }
            self?.applyLabels(choices.map { ($0.id, $0.picker.indexOfSelectedItem - 1) })
        }
    }
    private func applyLabels(_ labels: [(id:Int, truth:Int)]) {
        guard idle else { return }
        if board {
            for (id,truth) in labels where (-1...2).contains(truth) {
                if let i = profiles[selected].recent.firstIndex(where:{ $0.id == id }) {
                    profiles[selected].recent[i].truth = truth < 0 ? nil : truth
                }
            }
            update(1,"Pruebas de la 1.75C",boardSummary + "\nLas etiquetas no cambian el detector de la placa.")
            return
        }
        guard usingAI, let neural else { return }
        var applied = 0, failed = 0
        for (id,truth) in labels where (0...2).contains(truth) && neural.annotation(id:id) != truth {
            if neural.correct(id:id,truth:truth) { applied += 1 }
            else { failed += 1 }
        }
        if failed > 0 {
            update(6,"Revisa el historial","Cambios aplicados · \(applied). No pude aplicar \(failed).")
        } else if applied > 0 {
            update(1,applied == 1 ? "Una corrección aplicada" : "\(applied) correcciones aplicadas",
                   "La siguiente prueba usará tus correcciones. Las activaciones anteriores se conservan.")
        }
    }
    @objc private func changeSensitivity() {
        guard idle && !twoPhrases else { return }
        let choice = sensitivity.indexOfSelectedItem
        codol_kws_sensitivity(choice == 1 ? CODOL_SENSITIVE : choice == 2 ? CODOL_STRICT : CODOL_AUTO)
        profiles[selected].sensitivity = choice
        profiles[selected].hits = 0; profiles[selected].attempts = 0
        update(1,"Sensibilidad actualizada","Prueba la misma frase y después otra distinta.")
    }
    private var mode = Mode.recording
    private var engine: AVAudioEngine?
    private var capture: Capture?
    private var player: AVAudioPlayer?
    private var playbackMouth: PlaybackMouth?
    private var clip = Data()
    private var timer: Timer?
    private var waiting = false
    private var request: (() -> Void)?
    private var voice: VoiceSession?
    private var voiceStarting = false
    private var voiceSetup: VoiceSetup?
    private var hasVoice: Bool { voice != nil || !token.isEmpty }
    private let voiceNotice = NSTextField(labelWithString:"")
    private let disconnect = NSButton()
    private var began = Date()
    private lazy var gestureMenu: NSMenu = {
        let menu = NSMenu(title: "Gestos de Pelusa")
        var tag = 0
        func addGroup(_ name: String, options: [String]) {
            let group = NSMenu(title: name)
            menu.addItem(withTitle: name, action: nil, keyEquivalent: "").submenu = group
            for title in options {
                let item = group.addItem(withTitle: title, action: #selector(pickSample(_:)), keyEquivalent: "")
                item.target = self
                item.tag = tag
                tag += 1
            }
        }
        for group in gestureGroups { addGroup(group.name, options: group.choices.map { $0.name }) }
        menu.addItem(.separator())
        addGroup("Bocas", options: mouthLabels.enumerated().map { "\($0.offset + 1) · \($0.element)" })
        return menu
    }()
    private var disclosure = VoiceDisclosure(provider:ProcessInfo.processInfo.environment["CODOL_PROVIDER"],
                                             personal:ProcessInfo.processInfo.environment["CODOL_PERSONAL"])
    private let token = ProcessInfo.processInfo.environment["CODOL_TOKEN"] ?? ""
    private let port = Int(ProcessInfo.processInfo.environment["CODOL_PORT"] ?? "8787") ?? 0
    private var idle: Bool { powered && voiceSetup == nil && examples == nil && !handsFree && !voiceStarting && pending == nil && webPanel == nil && motionPanel == nil && demoStart == nil && engine == nil && player == nil && !waiting && request == nil }

    func applicationDidFinishLaunching(_ note: Notification) {
        window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 810, height: 694),
                          styleMask: [.titled,.closable,.miniaturizable,.fullSizeContentView],
                          backing: .buffered, defer: false)
        window.title = "Còdol 1.7.1"
        window.titleVisibility = .hidden
        window.titlebarAppearsTransparent = true
        window.isMovableByWindowBackground = true
        window.isReleasedWhenClosed = false
        window.appearance = NSAppearance(named: .darkAqua)
        window.backgroundColor = color(0x0b1626)
        window.delegate = self
        let page = window.contentView!
        func label(_ field: NSTextField, _ rect: NSRect, _ size: CGFloat, _ weight: NSFont.Weight,
                   _ paint: UInt32, _ align: NSTextAlignment = .center) {
            field.frame = rect; field.font = NSFont.systemFont(ofSize: size, weight: weight)
            field.textColor = color(paint); field.alignment = align
            field.maximumNumberOfLines = 2; field.lineBreakMode = .byWordWrapping
            page.addSubview(field)
        }
        label(NSTextField(labelWithString: "Còdol"), NSRect(x: 30,y: 619,width: 152,height: 38), 29, .bold, 0xf3f8ff, .left)
        label(privacy, NSRect(x: 180,y: 625,width: 250,height: 19), 13,.semibold,0x68e4d3,.right)
        page.addSubview(face)
        face.onClick = { [weak self] in
            if self?.pending != nil { self?.resolveConfirmation(false) }
            else { self?.nextState() }
        }
        face.setAccessibilityLabel("Pelusa. Clic para cambiar de expresión y clic derecho para explorar los gestos.")
        label(status, NSRect(x: 10,y: 207,width: 440,height: 29), 22,.semibold,0xf3f8ff)
        label(detail, NSRect(x: 14,y: 163,width: 432,height: 40), 14,.regular,0xb6cadd)
        func control(_ button: Pill, _ title: String, _ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ action: Selector) {
            button.frame = NSRect(x:x,y:y,width:w,height:43)
            button.isBordered = false; button.setButtonType(.momentaryPushIn)
            button.title = title; button.target = self; button.action = action
            page.addSubview(button)
        }
        control(record,"Manos libres…",30,115,192,#selector(mic))
        control(replay,"Grabar prueba",232,115,198,#selector(repeatClip))
        control(tone,"Probar audio",30,61,126,#selector(testSound))
        control(erase,"Borrar",166,61,85,#selector(clear))
        control(send,"Conectar IA…",261,61,169,#selector(ask))
        // Dos listas planas para acceder a cada gesto y boca sin el menú contextual.
        for (box, x, name, options) in [
            (gesturePicker, 72, "Gestos", gestures.map { $0.name }),
            (mouthPicker, 234, "Bocas", mouthLabels)
        ] {
            box.frame = NSRect(x:x, y:13, width:154, height:34)
            box.controlSize = .large
            box.addItems(withTitles: ["\(options.count) " + name.lowercased()] + options)
            box.setAccessibilityLabel(name + " de Pelusa")
            box.target = self
            box.action = #selector(pickGalleryItem(_:))
            page.addSubview(box)
        }
        control(previousSample, "←", 30, 12, 36, #selector(moveGallery(_:)))
        control(nextSample, "→", 394, 12, 36, #selector(moveGallery(_:)))
        for (button, name) in [(previousSample, "Anterior"), (nextSample, "Siguiente")] {
            button.frame.size.height = 36
            button.toolTip = name + " · Recorrer los 21 gestos y las 9 bocas"
            button.setAccessibilityLabel(name + " en la galería de Pelusa")
        }
        let sidebar = NSView(frame: NSRect(x:460, y:0, width:350, height:694))
        sidebar.wantsLayer = true; sidebar.layer?.backgroundColor = color(0x101f33).cgColor
        page.addSubview(sidebar)
        func caption(_ text: String, y: CGFloat, heading: Bool = false) {
            label(NSTextField(labelWithString:text), NSRect(x:485,y:y,width:302,height:heading ? 28 : 42),
                  heading ? 18 : 13,heading ? .semibold : .regular,heading ? 0xf3f8ff : 0xb6cadd,.left)
        }
        caption("Pruebas del detector",y:622,heading:true)
        phrasePicker.frame = NSRect(x:483,y:578,width:304,height:36)
        phrasePicker.controlSize = .large
        phrasePicker.autoenablesItems = false
        phrasePicker.addItems(withTitles:["Mis tomas · Hola, Còdol","Mis tomas · Còdol","Ambas · Mis tomas",
                                          "IA Mac · Whisper","AMOLED 1.75C · ESP32-S3"])
        phrasePicker.selectItem(at:selected)
        phrasePicker.setAccessibilityLabel("Detector de activación")
        phrasePicker.toolTip = "El detector de la 1.75C reconoce ambas frases sin tomas. Los perfiles personales se entrenan por separado."
        phrasePicker.target = self; phrasePicker.action = #selector(changePhrase)
        page.addSubview(phrasePicker)
        label(takes, NSRect(x:485,y:548,width:300,height:24),14,.semibold,0x68e4d3,.left)
        control(learn,"Grabar toma 1",485,497,194,#selector(trainMode))
        control(reset,"Borrar",687,497,98,#selector(requestForget))
        control(match,"Probar frase",485,445,129,#selector(matchMode))
        control(live,"Probar un minuto",622,445,163,#selector(liveMode))
        live.toolTip = "Un minuto de pruebas seguidas en este Mac. Pulsa de nuevo para parar."
        erase.toolTip = "Borra la última grabación de voz."
        sensitivity.frame = NSRect(x:483, y:398, width:304, height:34)
        sensitivity.addItems(withTitles:["Sensibilidad automática","Sensible · hasta 0,72","Estricta · 0,84",
                                         "Sensibilidad de cada perfil","Detección local · IA Mac","Umbral fijo de la placa · 0,95"])
        for i in [3,4,5] { sensitivity.item(at:i)?.isHidden = true }
        sensitivity.selectItem(at:5)
        sensitivity.controlSize = .large
        sensitivity.target = self; sensitivity.action = #selector(changeSensitivity)
        page.addSubview(sensitivity)
        label(stats,NSRect(x:485,y:367,width:207,height:23),13,.medium,0x9fe0ff,.left)
        history.title = "Historial"
        history.frame = NSRect(x:693,y:363,width:94,height:30)
        history.bezelStyle = .rounded
        history.target = self; history.action = #selector(showHistory)
        page.addSubview(history)
        control(correct,"Corregir último intento",485,314,300,#selector(feedback))
        correct.toolTip = "Usa el último intento como ejemplo o contraejemplo en este Mac."
        let separator = NSBox(frame:NSRect(x:485,y:296,width:300,height:1))
        separator.boxType = .separator; page.addSubview(separator)
        caption("Simulaciones",y:258,heading:true)
        control(meet,"Conoce a Pelusa",485,209,164,#selector(showExamples))
        meet.toolTip = "Seis conversaciones de ejemplo con sus gestos. Sin micrófono."
        control(demo,"Ver demo",658,209,127,#selector(showDemo))
        demo.toolTip = "Doce segundos de animación sin micrófono ni sonido."
        for (box, y, options, action) in [
            (mood, 168, ["Elegir expresión"] + titles, #selector(pickMood)),
            (fault, 131, ["Simular error"] + failures.map { $0.0 }, #selector(pickFault))] {
            box.frame = NSRect(x:483, y:y, width:304, height:34)
            box.addItems(withTitles:options); box.target = self; box.action = action
            box.controlSize = .large; page.addSubview(box)
        }
        control(movements,"Simular movimientos",485,82,176,#selector(openMotionPanel))
        control(maintenance,"Panel web",670,82,115,#selector(openWebPanel))
        maintenance.frame.size.height = 39
        maintenance.toolTip = "Prueba el panel y las actualizaciones de la 1.75C en este Mac."
        movements.frame.size.height = 39
        movements.toolTip = "Inclina la 1.75C y prueba el modo batería sin usar el micrófono."
        label(voiceNotice, NSRect(x:485,y:33,width:300,height:42),13,.regular,0xb6cadd,.left)
        disconnect.title = "Desconectar IA"
        disconnect.frame = NSRect(x:662,y:3,width:130,height:29)
        disconnect.bezelStyle = .rounded
        disconnect.target = self
        disconnect.action = #selector(endVoice)
        page.addSubview(disconnect)
        label(NSTextField(labelWithString:"CÒDOL    /    MAC  1.7.1"),NSRect(x:485,y:7,width:170,height:22),
              11,.semibold,0x92abc5,.left)
        buttons.perform = { [weak self] event in self?.physical(event) }
        buttons.rehearse = { [weak self] sample in self?.beginConfirmation(.rehearse(sample)) }
        buttons.attach(to:page,page:.home)
        manualMute = !isPreview && UserDefaults.standard.bool(forKey:"manualMute175")
        if manualMute { showPrivacy() }
        else { update(1,"Hola, soy Pelusa",hasVoice ? "Pulsa BOOT para hacer una pregunta." : "Pulsa «Manos libres» para hablar conmigo.\nLas pruebas del detector son independientes.") }
        if !isPreview {
            for event in [NSWorkspace.willSleepNotification, NSWorkspace.screensDidSleepNotification,
                          NSWorkspace.sessionDidResignActiveNotification] {
                NSWorkspace.shared.notificationCenter.addObserver(self,selector:#selector(sleepOrLock(_:)),name:event,object:nil)
            }
        }
        timer = Timer.scheduledTimer(withTimeInterval: 1.0 / 30.0, repeats: true) { [weak self] _ in self?.tick() }
        if let timer { RunLoop.main.add(timer,forMode:.eventTracking) }
        let menu = NSMenu(), appItem = NSMenuItem(), submenu = NSMenu()
        submenu.addItem(withTitle: "Cerrar Còdol", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        appItem.submenu = submenu; menu.addItem(appItem)
        let edit = NSMenu(title:"Edición"), editItem = NSMenuItem()
        edit.addItem(withTitle:"Cortar",action:#selector(NSText.cut(_:)),keyEquivalent:"x")
        edit.addItem(withTitle:"Copiar",action:#selector(NSText.copy(_:)),keyEquivalent:"c")
        edit.addItem(withTitle:"Pegar",action:#selector(NSText.paste(_:)),keyEquivalent:"v")
        edit.addItem(withTitle:"Seleccionar todo",action:#selector(NSText.selectAll(_:)),keyEquivalent:"a")
        editItem.submenu = edit; menu.addItem(editItem)
        NSApp.mainMenu = menu
        if CommandLine.arguments.contains("--preview") {
            window.setFrameOrigin(NSPoint(x:-30000,y:-30000))
            window.orderBack(nil)
            page.layoutSubtreeIfNeeded(); page.display()
            let shot = page.bitmapImageRepForCachingDisplay(in:page.bounds)!
            page.cacheDisplay(in:page.bounds,to:shot)
            try! shot.representation(using:.png,properties:[:])!.write(to:Bundle.main.bundleURL.deletingLastPathComponent().appendingPathComponent("preview.png"))
            precondition(board && canTest && match.isEnabled && live.isEnabled && learn.isEnabled)
            precondition(!hasVoice && send.isEnabled && send.title == "Conectar IA…" && disconnect.isHidden)
            precondition(!sensitivity.isEnabled && !correct.isEnabled && !reset.isEnabled && !canReview)
            phrasePicker.selectItem(at:0); changePhrase()
            for i in states.indices {
                mood.selectItem(at:i+1); pickMood(); precondition(face.state == i)
            }
            for i in failures.indices {
                fault.selectItem(at:i+1); pickFault(); precondition(face.state == 6)
            }
            for i in [2,1,0] {
                sensitivity.selectItem(at:i); changeSensitivity()
            }
            // Exercise the same handlers as a real profile switch without
            // activating the microphone or calling a network service.
            let trial = (0..<16000).map { i -> Int16 in
                let t = Double(i)/16000
                return Int16(7000*sin(6.2831853*(150*t+1150*t*t)))
            }
            mode = .learn
            for _ in 0..<3 { evaluate(trial) }
            precondition(codol_kws_count()==3 && history.isEnabled)
            mode = .match
            for _ in 0..<13 { evaluate(trial) }
            precondition(profiles[0].recent.count == 12 && profiles[0].hits == 13)
            evaluate(Array(trial.reversed()))
            precondition(correct.isEnabled && !lastHit)
            feedback()
            precondition(reportText().contains("1 a favor") && !correct.isEnabled)
            phrasePicker.selectItem(at:1); changePhrase()
            precondition(codol_kws_count()==0 && profiles[1].recent.isEmpty && !history.isEnabled)
            precondition(!correct.isEnabled && !match.isEnabled)
            phrasePicker.selectItem(at:0); changePhrase()
            precondition(codol_kws_count()==3 && codol_kws_corrections(true)==1)
            evaluate(Array(trial.reversed()))
            precondition(lastHit && reportText().contains("Sí *"))
            forget()
            precondition(codol_kws_count()==0 && profiles[0].recent.isEmpty)
            precondition(!phrasePicker.item(at:2)!.isEnabled)
            for i in [0,1] {
                phrasePicker.selectItem(at:i); changePhrase()
                mode = .learn
                let samples = i == 0 ? trial : Array(trial.reversed())
                for _ in 0..<3 { evaluate(samples) }
            }
            precondition(phrasePicker.item(at:2)!.isEnabled)
            phrasePicker.selectItem(at:2); changePhrase()
            mode = .match
            precondition(paired && !reset.isEnabled && !learn.isEnabled && !sensitivity.isEnabled)
            for _ in 0..<5 {
                evaluate(trial)
                precondition(lastHit && status.stringValue.contains(phrases[0]))
                evaluate(Array(trial.reversed()))
                precondition(lastHit && status.stringValue.contains(phrases[1]))
            }
            precondition(profiles[2].hits==10 && profiles[0].hits==0 && profiles[1].hits==0)
            correctPair(-1)
            evaluate(Array(trial.reversed()))
            precondition(!lastHit && correct.isEnabled)
            correctPair(1)
            evaluate(Array(trial.reversed()))
            precondition(lastHit && reportText().contains("+ Còdol"))
            for i in [1,0] {
                phrasePicker.selectItem(at:i); changePhrase()
                precondition(!codol_kws_can_review())
                forget()
            }
            precondition(!codol_kws_both_ready() && !phrasePicker.item(at:2)!.isEnabled)
            if neural != nil {
                phrasePicker.selectItem(at:3); changePhrase()
                precondition(usingAI && match.isEnabled && live.isEnabled && learn.isEnabled)
                evaluate(trial)
                precondition(canReview && correct.isEnabled)
                correctAI(1)
                evaluate(trial)
                precondition(lastHit && reportText().contains("→ Còdol"))
                let firstID = profiles[3].recent[0].id!
                let hits = profiles[3].hits
                evaluate([])
                precondition(!canReview && !correct.isEnabled && profiles[3].lastFailure != nil)
                applyLabels([(firstID,2)])
                applyLabels([(firstID,2), (profiles[3].recent[1].id!,-1)])
                precondition(neural?.annotation(id:firstID) == 2 && neural?.count == 1)
                precondition(profiles[3].attempts == 2 && profiles[3].hits == hits)
                precondition(profiles[3].recent.count == 2 && reportText().contains("→ Otra"))
                forget()
                precondition(!canReview && profiles[3].recent.isEmpty)
                phrasePicker.selectItem(at:0); changePhrase()
            }
            phrasePicker.selectItem(at:4); changePhrase()
            mode = .match
            evaluate(trial)
            let first = profiles[4].recent[0]
            precondition(first.prediction == Detector175.predict(trial).label && canReview)
            applyLabels([(first.id!,first.prediction!)])
            precondition(boardSummary.contains("1/1") && !canReview)
            evaluate(trial)
            precondition(profiles[4].recent.last?.prediction == first.prediction)
            applyLabels([(2, (first.prediction! + 1) % 3)])
            precondition(boardSummary.contains("1/2"))
            evaluate([])
            precondition(!canReview && profiles[4].attempts == 2 && profiles[4].lastFailure != nil)
            phrasePicker.selectItem(at:0); changePhrase()
            precondition(profiles[0].recent.isEmpty && !canTest)
            phrasePicker.selectItem(at:4); changePhrase()
            precondition(board && boardSummary.contains("1/2"))
            forget()
            precondition(profiles[4].attempts == 0 && !reset.isEnabled && match.isEnabled)
            mode = .recording
            precondition(face.menu === gestureMenu)
            precondition(gesturePicker.numberOfItems == gestures.count + 1)
            precondition(mouthPicker.numberOfItems == mouthLabels.count + 1)
            for box in [gesturePicker, mouthPicker] {
                for i in 1..<box.numberOfItems {
                    box.selectItem(at: i)
                    pickGalleryItem(box)
                    let expected = (box === gesturePicker ? 0 : gestures.count) + i - 1
                    precondition(galleryIndex == expected && face.sample != nil && box.indexOfSelectedItem == i)
                    moveGallery(nextSample)
                    precondition(galleryIndex == (expected + 1) % sampleCount)
                    moveGallery(previousSample)
                    precondition(galleryIndex == expected)
                }
                box.selectItem(at: 0)
                pickGalleryItem(box)
                precondition(face.sample == nil && galleryIndex == nil)
            }
            moveGallery(previousSample)
            precondition(galleryIndex == sampleCount - 1)
            moveGallery(nextSample)
            precondition(galleryIndex == 0)
            let options = gestureMenu.items.compactMap { $0.submenu }.flatMap { $0.items }
            precondition(options.count == gestures.count + mouthLabels.count)
            for (index, item) in options.enumerated() {
                pickSample(item)
                switch face.sample {
                case .gesture(let id): precondition(index < gestures.count && gestures[index].id == id)
                case .mouth(let mouth): precondition(index == gestures.count + Int(mouth))
                case nil: preconditionFailure("No se pudo seleccionar " + item.title)
                }
            }
            nextState()
            precondition(face.sample == nil)
            pickSample(options.last!)
            precondition(face.sample != nil)
            showDemo()
            precondition(face.state == 1 && !record.isEnabled && face.sample == nil && face.menu == nil)
            precondition(!gesturePicker.isEnabled && !mouthPicker.isEnabled && !nextSample.isEnabled && !previousSample.isEnabled)
            moveGallery(nextSample)
            precondition(galleryIndex == nil)
            for stage in PelusaDemo.stages {
                stepDemo(stage.start)
                precondition(face.state == stage.state && face.simulate)
            }
            stepDemo(PelusaDemo.duration)
            precondition(idle && !face.simulate && face.state == 1)
            precondition(gesturePicker.isEnabled && mouthPicker.isEnabled && nextSample.isEnabled && previousSample.isEnabled)
            precondition(engine == nil && player == nil && request == nil && !waiting && clip.isEmpty)
            precondition(movements.isEnabled)
            openMotionPanel()
            precondition(!idle && motionPanel != nil && previousPage === page && window.contentView === motionPanel)
            if let panel = motionPanel {
                panel.layoutSubtreeIfNeeded(); panel.display()
                let motionShot = panel.bitmapImageRepForCachingDisplay(in:panel.bounds)!
                panel.cacheDisplay(in:panel.bounds,to:motionShot)
                try! motionShot.representation(using:.png,properties:[:])!.write(to:Bundle.main.bundleURL.deletingLastPathComponent().appendingPathComponent("preview-motion.png"))
            }
            mic()
            liveMode()
            matchMode()
            ask()
            precondition(engine == nil && !waiting && request == nil && player == nil)
            closeMotionPanel()
            precondition(idle && motionPanel == nil && window.contentView === page && board)
            precondition(maintenance.isEnabled)
            openWebPanel()
            precondition(!idle && webPanel != nil && previousPage === page && window.contentView === webPanel)
            if let panel = webPanel {
                panel.layoutSubtreeIfNeeded(); panel.display()
                let panelShot = panel.bitmapImageRepForCachingDisplay(in:panel.bounds)!
                panel.cacheDisplay(in:panel.bounds,to:panelShot)
                try! panelShot.representation(using:.png,properties:[:])!.write(to:Bundle.main.bundleURL.deletingLastPathComponent().appendingPathComponent("preview-panel.png"))
            }
            mic(); liveMode(); matchMode(); ask()
            precondition(engine == nil && !waiting && request == nil && player == nil)
            closeWebPanel()
            precondition(idle && webPanel == nil && window.contentView === page)
            buttons.simulate(.mute)
            precondition(manualMute && !record.isEnabled && !live.isEnabled && !match.isEnabled)
            buttons.simulate(.talk)
            precondition(engine == nil && !waiting && request == nil)
            buttons.simulate(.powerOff)
            precondition(!powered && face.screenOff && !maintenance.isEnabled)
            buttons.simulate(.talk)
            precondition(!powered)
            buttons.simulate(.wake)
            precondition(powered && manualMute && !face.screenOff)
            buttons.simulate(.mute)
            precondition(record.isEnabled && !manualMute)
            buttons.simulate(.summary)
            precondition(status.stringValue == "Resumen de ejemplo" && request == nil)
            buttons.simulate(.gallery)
            precondition(galleryIndex == 0)
            for sample in Rehearsal175.allCases {
                buttons.rehearse?(sample)
                precondition(status.stringValue == sample.title && detail.stringValue.contains(sample.detail))
                buttons.simulate(.talk)
                precondition(pending != nil) // Too soon to confirm.
                physical(Press175.talk.event) // A classified fresh tap, tested in Press175.verify().
                precondition(idle && pending == nil && status.stringValue == "Confirmación simulada")
                precondition(detail.stringValue.contains(sample.outcome) && request == nil && engine == nil)
            }
            beginConfirmation(.erase)
            buttons.simulate(.wake)
            precondition(idle && status.stringValue == "Cancelado")
            buttons.simulate(.web)
            precondition(webPanel != nil)
            closeWebPanel()
            precondition(idle && !waiting && engine == nil && request == nil)
            print("Interfaz comprobada · PWR y BOOT, panel web, simulación de movimientos, 2 perfiles, historial, correcciones, 7 expresiones, 21 gestos, 9 bocas, demo y 9 errores.")
            NSApp.terminate(nil)
            return
        }
        window.center(); window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
        if CommandLine.arguments.contains("--ia") && !hasVoice {
            DispatchQueue.main.async { [weak self] in self?.connectVoice() }
        }
    }

    @objc private func showExamples() {
        guard idle, !isPreview, window.attachedSheet == nil else { return }
        guard !PelusaCharacter.shared.scenes.isEmpty else {
            update(6,"Faltan los ejemplos","Vuelve a compilar Còdol con Abrir.command.")
            return
        }
        let panel = MeetPelusa()
        examples = panel
        panel.show(in:window) { [weak self] in self?.examples = nil }
    }

    private func connectVoice() {
        guard idle, !hasVoice, !isPreview, window.attachedSheet == nil else { return }
        guard let setup = VoiceSetup.make() else {
            update(6,"Faltan las voces","Vuelve a compilar Còdol con Abrir.command.")
            return
        }
        voiceSetup = setup
        setup.show(in:window) { [weak self] selection in
            guard let self else { return }
            self.voiceSetup = nil
            if let selection, self.idle { self.openVoice(selection) }
        }
    }

    private func openVoice(_ selection:VoiceSetup.Selection) {
        let provider = selection.provider, key = selection.key, personal = selection.personal
        let automatic = selection.automatic
        let voiceID = selection.voiceID, personality = selection.personality
        let info = VoiceDisclosure(provider:provider,personal:personal.isEmpty ? "0" : "1")
        if provider == "local" {
            connected(VoiceSession.onThisMac(voiceID:voiceID,personality:personality),info,automatic)
            return
        }
        let service = VoiceSession()
        voiceStarting = true
        update(3,"Preparando la voz","Iniciando el servicio en el Mac. El micrófono sigue apagado.")
        DispatchQueue.global(qos:.userInitiated).async { [weak self] in
            let result = Result { try service.start(provider:provider,key:key,personal:personal,voiceID:voiceID,personality:personality) }
            DispatchQueue.main.async { [weak self] in
                guard let self, self.voiceStarting else { service.stop(); return }
                self.voiceStarting = false
                switch result {
                case .success: self.connected(service,info,automatic)
                case .failure(let error):
                    self.update(6,"No se pudo iniciar la voz",(error as? VoiceSession.Failure)?.message ?? "Vuelve a pulsar Conectar IA.")
                }
            }
        }
    }

    private func connected(_ service:VoiceSession,_ info:VoiceDisclosure,_ automatic:Bool) {
        voice = service
        disclosure = info
        clip = Data()
        if manualMute { showPrivacy(); return }
        if automatic { beginConversation() }
        else {
            let hint = automaticAvailable ? "También puedes activar el modo manos libres." : "Cada envío requiere confirmación."
            update(1,"Modo manual","Pulsa «Una pregunta» o BOOT para hablar.\n" + hint)
        }
    }

    private var conversation = Conversation()
    private var gate: HandsFreeAudio?
    private var handsFree: Bool { conversation.active }
    private var automaticAvailable: Bool { voice != nil && disclosure.personal == false }
    private var uptime:TimeInterval { ProcessInfo.processInfo.systemUptime }

    private func beginConversation() {
        guard idle, automaticAvailable, !manualMute, !isPreview else { return }
        clip = Data()
        discardReview()
        conversation.begin()
        // The greeting uses fixed text and exercises real speech output before
        // asking for microphone permission. A failure never starts capture.
        sendConfirmed(summary:false,greeting:true)
    }

    @objc private func toggleConversation() {
        if handsFree {
            stopConversation()
            update(1,"Manos libres desactivado","El micrófono está apagado. Se ha borrado el contexto del diálogo.")
            return
        }
        guard idle, !isPreview, !manualMute else { return }
        guard hasVoice else { connectVoice(); return }
        guard automaticAvailable else {
            update(1,"Sesión manual","Abre Conectar IA sin Empremta para usar manos libres.")
            return
        }
        let notice = NSAlert()
        notice.messageText = "¿Iniciar manos libres?"
        let service = voice?.onDevice == true ? "Tu voz se procesa en este Mac." :
            "El saludo y las preguntas pueden consumir crédito. Las preguntas y hasta tres turnos anteriores se enviarán automáticamente a \(disclosure.recipient)."
        notice.informativeText = "Di «Hola Còdol» y haz una pausa. Después puedes seguir preguntando sin tocar nada. \(service) Tras 15 s de silencio, Còdol borra el contexto y vuelve a esperar la frase en el Mac. Pulsa Parar para salir."
        notice.addButton(withTitle:"Iniciar manos libres")
        notice.addButton(withTitle:"Cancelar").keyEquivalent = "\u{1b}"
        if notice.runModal() == .alertFirstButtonReturn { beginConversation() }
    }

    private func stopConversation() {
        guard handsFree else { return }
        conversation.stop()
        gate = nil
        cancelInput()
        currentID = UUID()
        let cancel = request
        request = nil
        cancel?()
        player?.stop()
        player = nil
        playbackMouth = nil
        replyPose = nil
        clip = Data()
        voice?.resetDialogue()
    }

    @objc private func sleepOrLock(_ note:Notification) {
        examples?.cancel()
        voiceSetup?.cancel()
        guard handsFree else { return }
        stopConversation()
        update(1,"Escucha detenida","Se ha cerrado la conversación al suspender la sesión del Mac.")
    }

    private func awaitQuestion() {
        let continuing = face.reaction
        update(2,"Te escucho","Haz tu pregunta y deja una pausa al terminar.\nNo hace falta repetir «Hola Còdol».")
        face.reaction = continuing
    }
    private func awaitWake() {
        update(1,"Di «Hola Còdol»","Espera a ver «Te escucho» y haz tu pregunta.\nActivación local · \(neural == nil ? "Detector 1.75C" : "IA del Mac")")
    }

    private func advanceConversation() {
        let now = uptime
        if conversation.resume(at:now) {
            start(.conversation)
            return
        }
        guard conversation.capturing, let capture, let gate else { return }
        let (bytes,level,failed) = capture.snapshot(drain:true)
        if failed || engine?.isRunning != true || bytes.count >= 256000 {
            stopConversation()
            update(6,"Micrófono interrumpido","Comprueba el dispositivo de entrada y vuelve a iniciar manos libres.")
            return
        }
        // Expire before feeding any just-arrived speech. After the deadline
        // even a buffered chunk needs a fresh wake word, never an old UUID.
        if conversation.expire(at:now,speaking:gate.isSpeaking) {
            voice?.resetDialogue()
            self.gate = HandsFreeAudio(listeningForWake:true,neural:neural)
            awaitWake()
            return
        }
        face.energy = level
        let events = gate.feed(bytes)
        if gate.isSpeaking { face.reaction = nil }
        for event in events {
            switch event {
            case .woke:
                conversation.wake(at:now)
                awaitQuestion()
            case .question(let pcm):
                guard let id = conversation.submit() else { return }
                // Stop the audio engine *before* starting the network/voice
                // request. Speaker output is never a new user turn.
                stopInput()
                self.capture = nil
                self.gate = nil
                sendConfirmed(summary:false,dialogue:id,question:pcm)
                return
            }
        }
    }

    private func dropVoice() {
        voice?.stop()
        voice = nil
        disclosure = VoiceDisclosure(provider:nil,personal:nil)
    }
    @objc private func endVoice() {
        guard idle, voice != nil else { return }
        dropVoice()
        update(1,"Sesión de IA cerrada","Pulsa «Conectar IA» para iniciar otra sesión.")
    }

    private func cancelInput() {
        waiting = false
        permissionTicket = UUID()
        direct = false
        stopInput()
        capture = nil
        stream = nil
        resumeAt = nil
    }

    private func switchOff() {
        stopConversation()
        if webPanel != nil { closeWebPanel() }
        if motionPanel != nil { closeMotionPanel() }
        pending = nil
        powered = false
        cancelInput()
        demoStart = nil
        request?()
        request = nil
        player?.stop()
        player = nil
        playbackMouth = nil
        replyPose = nil
        clip = Data()
        buttons.configure(.off)
        update(0,"Còdol apagado","Pulsa PWR para encenderlo.")
    }

    private func showPrivacy() {
        let title = manualMute ? "Micrófono silenciado" : "Pelusa en espera"
        let line = manualMute ? "Haz doble clic en PWR para reactivar el micrófono." :
                                "Un clic en BOOT para hablar, dos para el resumen."
        update(1,title,line)
        face.sample = .gesture(manualMute ? PELUSA_DORMIR : PELUSA_RESPIRAR)
    }

    private func changeMute() {
        stopConversation()
        manualMute.toggle()
        if !isPreview { UserDefaults.standard.set(manualMute,forKey:"manualMute175") }
        cancelInput()
        if let motionPanel {
            motionPanel.setManualMute(manualMute)
            return
        }
        // A microphone mute cannot undo a request which was already sent.
        if request == nil && player == nil {
            demoStart = nil
            showPrivacy()
        } else {
            privacy.stringValue = manualMute ? "●  Micro silenciado" : "●  Micrófono apagado"
        }
    }

    private func physical(_ event:button175_event) {
        guard !voiceStarting, window.attachedSheet == nil else { return }
        if !powered {
            if event == BTN175_WAKE {
                powered = true
                buttons.configure(.home)
                showPrivacy()
            }
            return
        }
        if event == BTN175_OFF { switchOff(); return }
        if let panel = webPanel {
            if event == BTN175_TALK { panel.confirmFromKey() }
            if event == BTN175_WAKE && panel.pendingUpdate { closeWebPanel() }
            return
        }
        if let pending {
            if pending.deadline <= Date() { resolveConfirmation(false); return }
            resolveConfirmation(event == BTN175_TALK)
            return
        }
        if event == BTN175_MUTE { changeMute(); return }
        if handsFree {
            if event == BTN175_TALK || event == BTN175_WAKE { toggleConversation() }
            return
        }
        if let motionPanel {
            if event == BTN175_PANEL && motionPanel.connectedUSB {
                closeMotionPanel()
                openWebPanel()
            } else { motionPanel.physical(event) }
            return
        }
        switch event {
        case BTN175_WAKE:
            if idle { showPrivacy() }
        case BTN175_TALK:
            if engine != nil || player != nil || request != nil { mic(); return }
            guard idle else { return }
            if manualMute { showPrivacy(); return }
            guard !isPreview else { return }
            if hasVoice { start(.recording, direct:true) } else { connectVoice() }
        case BTN175_SUMMARY:
            if idle { summary() }
        case BTN175_GALLERY:
            if idle { moveGallery(nextSample) }
        case BTN175_PANEL:
            if idle { openWebPanel() }
        default: break
        }
    }

    private enum Confirmation { case rehearse(Rehearsal175), erase }
    private func beginConfirmation(_ operation:Confirmation) {
        guard idle && window.attachedSheet == nil else { return }
        pending = (operation,Date().addingTimeInterval(15))
        buttons.configure(.pending)
        let instructions = "\nBOOT confirma · PWR o un toque cancela · 15 s"
        switch operation {
        case .rehearse(let sample):
            update(1,sample.title,sample.detail + instructions)
            face.sample = .gesture(sample == .email ? PELUSA_CORREO : PELUSA_CALENDARIO)
        case .erase:
            let effect = board ? "Historial de la 1.75C" : usingAI ? "Correcciones de IA Mac" : "Perfil y tomas de «\(phrase)»"
            update(1,"¿Borrar los datos locales?",effect + instructions)
            face.sample = .gesture(PELUSA_PREGUNTAR)
        }
    }
    private func resolveConfirmation(_ approve:Bool) {
        guard let action = pending else { return }
        pending = nil
        buttons.configure(.home)
        guard approve && Date() < action.deadline else {
            update(1,Date() < action.deadline ? "Cancelado" : "Confirmación caducada","No se ha hecho ningún cambio.")
            return
        }
        switch action.kind {
        case .erase: forget()
        case .rehearse(let sample):
            update(1,"Confirmación simulada","Prueba local completada. " + sample.outcome)
            face.sample = .gesture(PELUSA_EXITO)
        }
    }
    @objc private func requestForget() { beginConfirmation(.erase) }
    func windowDidResignKey(_ notification: Notification) { buttons.reset() }

    private func summary() {
        guard disclosure.personal == true, hasVoice, !isPreview else {
            update(1,"Resumen de ejemplo","Simulación · Cita a las 12 h y dos mensajes.\nPara usar tu cuenta, conecta la IA con Empremta.")
            face.sample = .gesture(PELUSA_CALENDARIO)
            return
        }
        let confirm = NSAlert()
        confirm.messageText = "¿Escuchar tu resumen de Empremta?"
        confirm.informativeText = "Se consultará el correo y la agenda de hoy sin abrir el micrófono. \(disclosure.recipient) recibirá recuentos y horarios para generar voz. Podría consumir crédito y otras personas podrían oír la respuesta."
        confirm.addButton(withTitle:"Cancelar")
        confirm.addButton(withTitle:"Escuchar resumen")
        guard confirm.runModal() == .alertSecondButtonReturn else { return }
        sendConfirmed(summary:true)
    }

    @objc private func openWebPanel() {
        guard idle, window.attachedSheet == nil, let page = window.contentView else { return }
        let panel = Maintenance175(frame:page.frame,board:simulatedBoard,preview:CommandLine.arguments.contains("--preview"))
        panel.onClose = { [weak self] in self?.closeWebPanel() }
        previousPage = page
        webPanel = panel
        buttons.attach(to:panel,page:.panel)
        panel.onStagingChanged = { [weak self] pending in self?.buttons.configure(pending ? .ota : .panel) }
        window.contentView = panel
        window.makeFirstResponder(panel)
    }
    private func closeWebPanel() {
        guard let page = previousPage else { return }
        webPanel?.stop()
        webPanel = nil
        window.contentView = page
        previousPage = nil
        buttons.attach(to:page,page:.home)
        face.alphaValue = simulatedBoard.settings.opacity
        face.needsDisplay = true
    }
    @objc private func openMotionPanel() {
        guard idle, window.attachedSheet == nil, let page = window.contentView else { return }
        let panel = MotionPanel175(frame:page.frame)
        panel.apply(simulatedBoard.settings)
        panel.onClose = { [weak self] in self?.closeMotionPanel() }
        previousPage = page
        motionPanel = panel
        panel.setManualMute(manualMute)
        buttons.attach(to:panel,page:.motion)
        window.contentView = panel
        window.makeFirstResponder(panel)
    }
    private func closeMotionPanel() {
        guard let page = previousPage else { return }
        window.contentView = page
        previousPage = nil
        motionPanel = nil
        buttons.attach(to:page,page:.home)
        showPrivacy()
    }

    private func update(_ state: Int, _ title: String, _ line: String) {
        face.screenOff = !powered
        face.begin(state, simulated: demoStart != nil)
        face.menu = idle ? gestureMenu : nil
        status.stringValue = title; detail.stringValue = line
        let thinking = voice?.onDevice == true ? "●  IA en el Mac" : "●  Consulta en red"
        privacy.stringValue = engine != nil ? (conversation.phase == .wake ? "●  Activación local" : "●  Micrófono activo") : (request != nil ? thinking : "●  Micrófono apagado")
        privacy.textColor = color(engine != nil ? 0xff8292 : request != nil ? 0xc3a3ff : 0x68e4d3)
        if !powered { privacy.stringValue = "●  Apagado" }
        else if manualMute && request == nil { privacy.stringValue = "●  Micro silenciado" }
        record.isEnabled = powered && pending == nil && !voiceStarting && !waiting && demoStart == nil &&
            (!manualMute || request != nil || player != nil)
        record.title = idle ? (hasVoice && !automaticAvailable ? "Una pregunta" : "Manos libres…") :
            waiting ? "Permiso…" : request != nil ? "Cancelar espera" : "Detener"
        if handsFree { record.title = "Parar"; record.isEnabled = true }
        else if voiceStarting { record.title = "Preparando…" }
        else if !powered || pending != nil { record.title = "Manos libres…" }
        else if manualMute && idle { record.title = "Micro silenciado" }
        record.accent = !record.isEnabled ? nil : idle ? 0x60e5d6 : 0xff8696
        let single = automaticAvailable
        replay.title = single ? "Una pregunta" : !clip.isEmpty ? "Oír mi grabación" : "Grabar prueba"
        replay.isEnabled = idle && (single ? !manualMute : !clip.isEmpty || (!hasVoice && !manualMute))
        if hasVoice && !single && clip.isEmpty { replay.title = "Oír mi grabación" }
        replay.toolTip = single ? "Haz una pregunta sin la frase de activación." : "Prueba de micrófono local. La reproducción solo se inicia al pedirla."
        tone.isEnabled = idle; erase.isEnabled = idle && !clip.isEmpty
        send.isEnabled = idle && (!hasVoice || !clip.isEmpty)
        send.title = hasVoice ? (voice?.onDevice == true ? "Preguntar al Mac" : disclosure.name.map { "Enviar a \($0)…" } ?? "Enviar a la IA…") : "Conectar IA…"
        send.accent = !hasVoice && idle ? 0x9fe0ff : nil
        send.toolTip = !hasVoice ? "Elige proveedor, voz y personalidad de Pelusa." : voice?.onDevice == true ? "Consulta en este Mac." : disclosure.details
        if handsFree {
            voiceNotice.stringValue = "Manos libres · \(disclosure.recipient)\n" +
                (voice?.onDevice == true ? "La voz se procesa en este Mac." :
                    conversation.phase == .wake ? "En espera · Detección local" : "Envío automático tras la activación")
        } else {
            voiceNotice.stringValue = !hasVoice ? "Sin IA · Las pruebas son locales.\nElige Manos libres para empezar." :
                voice?.onDevice == true ? "En este Mac · Sin conexión a la nube" :
                disclosure.badge + "\nModo manual · Confirma cada envío."
        }
        disconnect.isHidden = voice == nil
        disconnect.isEnabled = idle
        let n = Int(codol_kws_count())
        let pos = codol_kws_corrections(true), neg = codol_kws_corrections(false)
        takes.stringValue = String(repeating:"●  ",count:n) + String(repeating:"○  ",count:3-n) + "   " + String(n) + " de 3 tomas"
        learn.toolTip = nil
        learn.title = n == 3 ? "Perfil listo" : "Grabar toma " + String(n + 1)
        learn.isEnabled = idle && !manualMute && !twoPhrases && n < 3
        learn.accent = learn.isEnabled ? 0x9fe0ff : nil
        match.isEnabled = idle && !manualMute && canTest
        reset.isEnabled = idle && !paired && n > 0
        reset.toolTip = "Borra las tomas, las correcciones y el historial de la frase seleccionada."
        if pos + neg > 0 { takes.stringValue += "  ·  +\(pos)  −\(neg)" }
        takes.toolTip = "Ejemplos activos en memoria. + confirma la frase y − descarta otra."
        phrasePicker.isEnabled = idle
        phrasePicker.item(at:2)?.isEnabled = codol_kws_both_ready()
        phrasePicker.item(at:3)?.isEnabled = neural != nil
        if builtIn {
            let count = board ? 0 : (neural?.count ?? 0)
            takes.stringValue = board ? boardSummary : "Dos frases  ·  \(count) " + (count == 1 ? "corrección" : "correcciones")
            takes.toolTip = board ? "Aciertos entre las últimas 12 pruebas que has marcado. El modelo no cambia." :
                "Las correcciones son locales y se borran al cerrar Còdol."
            learn.isEnabled = idle
            learn.title = "Probar nota de voz…"
            learn.toolTip = "Analiza hasta doce frases de un archivo de audio local. No se envía al servidor."
            reset.isEnabled = idle && (count > 0 || !profiles[selected].recent.isEmpty || profiles[selected].lastFailure != nil)
            reset.toolTip = board ? "Borra solo el historial y los contadores de la 1.75C." :
                "Borra las correcciones y el historial de IA Mac. Los otros perfiles se conservan."
        } else if paired {
            takes.stringValue = "●  ●  ●     Dos perfiles completos"
            takes.toolTip = "Cada frase conserva sus propias tomas y correcciones."
            learn.title = "Dos frases activas"
        }
        match.accent = match.isEnabled ? 0x9fe0ff : nil
        live.isEnabled = listening || (idle && !manualMute && canTest)
        live.title = listening ? "Parar escucha" : "Probar un minuto"
        live.accent = listening ? 0xff8696 : nil
        maintenance.isEnabled = idle
        maintenance.accent = idle ? 0x68e4d3 : nil
        movements.isEnabled = idle
        movements.accent = idle ? 0x9fe0ff : nil
        demo.isEnabled = idle || demoStart != nil
        demo.title = demoStart != nil ? "Salir" : "Ver demo"
        meet.isEnabled = idle
        meet.accent = idle ? 0xffd69f : nil
        correct.isEnabled = idle && canReview
        correct.title = correct.isEnabled ? (twoPhrases ? "Indicar qué dije…" :
            (lastHit ? "Era otra frase" : "Sí, dije «\(phrase)»")) : "Corregir último intento"
        if board {
            correct.title = "Indicar qué dije…"
            correct.toolTip = "Permite medir aciertos sin cambiar el detector que lleva la 1.75C."
        } else {
            correct.toolTip = "Usa el último intento como ejemplo o contraejemplo en este Mac."
        }
        correct.accent = correct.isEnabled && !lastHit ? 0x60e5d6 : nil
        sensitivity.isEnabled = idle && !twoPhrases && n == 3
        showStats()
        galleryIndex = nil
        for picker in [mood, fault, gesturePicker, mouthPicker] {
            picker.isEnabled = idle
            picker.selectItem(at: 0)
        }
        previousSample.isEnabled = idle
        nextSample.isEnabled = idle
        if engine != nil && (mode == .learn || mode == .match) { record.title = "Terminar toma" }
        if demoStart != nil { record.title = "Manos libres…" }
    }
    @objc private func pickSample(_ item: NSMenuItem) {
        showSample(item.tag)
    }
    @objc private func pickGalleryItem(_ sender: NSPopUpButton) {
        guard idle else { return }
        let selection = sender.indexOfSelectedItem
        if selection > 0 {
            showSample((sender === gesturePicker ? 0 : gestures.count) + selection - 1)
        } else if face.sample != nil {
            nextState()
        }
    }
    @objc private func moveGallery(_ sender: Pill) {
        guard idle else { return }
        let forward = sender === nextSample
        let current = galleryIndex ?? (forward ? -1 : 0)
        showSample((current + (forward ? 1 : -1) + sampleCount) % sampleCount)
    }
    private func showSample(_ index: Int) {
        guard idle && (0..<sampleCount).contains(index) else { return }
        let isGesture = index < gestures.count
        let picker = isGesture ? gesturePicker : mouthPicker
        let local = isGesture ? index : index - gestures.count
        let title = isGesture ? gestures[local].name : mouthLabels[local]
        let counter = isGesture ? "Gesto \(local+1) de \(gestures.count)" : "Boca \(local+1) de \(mouthLabels.count)"
        update(1, title, counter + " · Usa las flechas o toca a Pelusa para volver.")
        galleryIndex = index
        picker.selectItem(at: local + 1)
        face.sample = isGesture ? .gesture(gestures[local].id) : .mouth(UInt32(local))
    }
    private func showExpression(_ index: Int) {
        update(index, titles[index], "Prueba visual · Expresión \(index+1) de 7")
        face.simulate = true
    }
    private func nextState() {
        guard idle else { return }
        if face.sample != nil { update(1, "Listo", "Puedes probar tu voz o elegir otra expresión.") }
        else { showExpression((face.state + 1) % states.count) }
    }
    @objc private func pickMood() {
        let index = mood.indexOfSelectedItem - 1
        guard idle && titles.indices.contains(index) else { return }
        showExpression(index)
    }
    @objc private func pickFault() {
        let index = fault.indexOfSelectedItem - 1
        guard idle && failures.indices.contains(index) else { return }
        let item = failures[index]
        update(6,item.0,"Simulación · " + item.1)
    }
    private func testNote() {
        let picker = NSOpenPanel()
        picker.allowedContentTypes = [.audio]
        picker.canChooseDirectories = false
        picker.allowsMultipleSelection = false
        picker.prompt = "Analizar en el Mac"
        picker.message = board ? "Hasta 12 frases con pausas de un segundo. Usa el detector de la placa sin entrenarlo." :
            "Hasta 12 frases con pausas de un segundo. Se añaden al historial. Solo se aprende lo que marques."
        picker.beginSheetModal(for:window) { [weak self] answer in
            guard let self, answer == .OK, let url = picker.url, self.idle, self.builtIn else { return }
            self.discardReview()
            do {
                let rows = try VoiceNote.segments(url,capacity:self.captureLimit)
                let before = self.profiles[self.selected].attempts
                for pcm in rows { self.evaluate(pcm) }
                let scored = self.profiles[self.selected].attempts-before
                if scored > 0 {
                    self.update(1,"Nota analizada en el Mac",
                                "Frases evaluadas · \(scored) de \(rows.count). Revisa las etiquetas en «Historial».")
                    self.showHistory()
                }
            } catch VoiceNote.Failure.tooLong {
                self.failedAttempt("Nota demasiado larga","Selecciona un archivo de hasta un minuto.")
            } catch VoiceNote.Failure.tooMany {
                self.failedAttempt("Más de 12 frases","Selecciona una nota más corta para revisar todas las frases.")
            } catch VoiceNote.Failure.empty {
                self.failedAttempt("Sin voz detectable","Prueba otra nota de voz con pausas entre frases.")
            } catch {
                self.failedAttempt("No puedo leer la nota","Prueba un archivo WAV o M4A mono o estéreo.")
            }
        }
    }
    @objc private func trainMode() {
        if idle && builtIn { testNote(); return }
        guard idle && !twoPhrases && codol_kws_count() < 3 else { return }
        start(.learn)
    }
    @objc private func matchMode() {
        guard idle && canTest else { return }
        start(.match)
    }
    @objc private func liveMode() {
        if listening { finishRecording() }
        else if idle && canTest { start(.live) }
    }
    @objc private func feedback() {
        guard idle && canReview else { return }
        if twoPhrases {
            let choice = NSAlert()
            choice.messageText = "¿Qué dijiste en el último intento?"
            choice.informativeText = board ?
                "La etiqueta sirve para medir aciertos. El detector de la 1.75C no cambia." : usingAI ?
                "Tu corrección solo se usa en este Mac hasta que cierres Còdol. Si dijiste otra cosa, elige Ninguna." :
                "Elige la frase que pronunciaste para corregir su perfil. Si era otra cosa, elige Ninguna."
            for name in [phrases[0],phrases[1],"Ninguna","Cancelar"] { choice.addButton(withTitle:name) }
            choice.buttons.last?.keyEquivalent = "\u{1b}"
            choice.beginSheetModal(for: window) { [weak self] result in
                let index = result.rawValue - NSApplication.ModalResponse.alertFirstButtonReturn.rawValue
                guard let self, (0...2).contains(index) else { return }
                if self.board, let id = self.profiles[self.selected].recent.last?.id { self.applyLabels([(id,index)]) }
                else if self.usingAI { self.correctAI(index) }
                else { self.correctPair(index == 2 ? -1 : index) }
            }
            return
        }
        guard idle && codol_kws_correct(!lastHit) else { return }
        if var row = profiles[selected].recent.popLast()?.text {
            row += lastHit ? "  −" : "  +"
            profiles[selected].add(row)
        }
        let count = codol_kws_corrections(!lastHit)
        let label = count == 1 ? "ejemplo" : "ejemplos"
        update(1, lastHit ? "Otra frase anotada" : "Frase confirmada",
               "«\(phrase)» · \(count) \(label) \(lastHit ? "en contra" : "a favor"). Prueba otra vez.")
    }
    private func correctPair(_ intended: Int) {
        guard idle && paired && (-1...1).contains(intended) && codol_kws_correct_both(Int32(intended)) else { return }
        if var row = profiles[2].recent.popLast()?.text {
            row += intended < 0 ? "  −" : "  + " + phrases[intended]
            profiles[2].add(row)
        }
        update(1,intended < 0 ? "Otra frase anotada" : "Confirmado · " + phrases[intended],
               "Puedes seguir alternando las dos frases.")
    }
    private func correctAI(_ intended: Int) {
        guard idle && usingAI && canReview && (0...2).contains(intended),
              let id = profiles[selected].recent.last?.id else { return }
        guard neural?.correct(id:id,truth:intended) == true else {
            update(6,"No pude aplicar la corrección","Vuelve a probar la frase.")
            return
        }
        let name = aiLabels[intended]
        update(1,"Confirmado · " + name,"Prueba otra vez. La corrección se conserva hasta que cierres Còdol.")
    }
    @objc private func showDemo() {
        if demoStart != nil {
            demoStart = nil
            update(1,"Listo","La demo ha terminado. Puedes probar tu voz.")
        } else if idle {
            demoStart = ProcessInfo.processInfo.systemUptime
            stepDemo(0)
        }
    }
    private func stepDemo(_ elapsed: TimeInterval) {
        guard elapsed < PelusaDemo.duration else { showDemo(); return }
        guard let stage = PelusaDemo.stages.last(where: { elapsed >= $0.start }) else { return }
        if elapsed == 0 || face.state != stage.state {
            update(stage.state, stage.title, "Pelusa · Simulación sin micrófono ni red.")
        }
    }
    @objc private func forget() {
        guard idle && !paired else { return }
        if board {
            profiles[selected] = Profile()
            lastHit = false
            update(1,"Historial borrado",boardHint)
            return
        }
        if usingAI {
            neural?.reset()
            profiles[selected] = Profile()
            lastHit = false
            update(1,"IA Mac restablecida","Se han borrado las correcciones y el historial de IA Mac.")
            return
        }
        codol_kws_clear()
        profiles[selected] = Profile()
        profiles[2] = Profile()
        sensitivity.selectItem(at:0)
        codol_kws_sensitivity(CODOL_AUTO)
        update(1,"Perfil borrado","Puedes volver a entrenar «\(phrase)».")
    }
    private func describeTake(_ count: Int) -> (String,String) {
        let duration = String(format:"%.2f s",Double(count)/16000)
        switch codol_kws_last_reason() {
        case CODOL_KWS_QUIET: return ("Voz muy baja", "Acércate un poco al micrófono. Se captaron " + duration + ".")
        case CODOL_KWS_CLIPPED: return ("Audio saturado", "Aléjate del micrófono o baja el nivel de entrada.")
        case CODOL_KWS_SHORT_VOICE: return ("Frase incompleta", "Solo se oyó una parte. \(prompt) de una vez.")
        case CODOL_KWS_NO_SPEECH: return ("Voz poco clara", "Evita el ruido de fondo y deja una pausa al final.")
        case CODOL_KWS_MISMATCH:
            let info = String(format:"Parecido %.3f  ·  Mínimo %.3f  ·  ",codol_kws_last_score(),codol_kws_last_cutoff()) + duration
            return ("Tomas diferentes",info + "\n" + (codol_kws_pending()
                ? "Guardé la variante. Repítela para contrastar ambas."
                : "Repite la frase completa con tu ritmo habitual."))
        default: return ("Revisa la toma", "Duración de la frase detectada, " + duration + ".")
        }
    }
    private func failedAttempt(_ title:String, _ hint:String) {
        if builtIn {
            if usingAI { neural?.discardReview() }
            profiles[selected].lastFailure = "Última prueba sin resultado · " + title
        }
        update(6,title,hint)
    }
    private func evaluateBoard(_ spoken: [Int16]) {
        let result = Detector175.predict(spoken)
        lastHit = result.hit
        profiles[selected].attempts += 1
        if lastHit { profiles[selected].hits += 1 }
        let id = profiles[selected].attempts
        let seconds = Double(spoken.count)/16000
        let row = String(format:"%3d  %.2f   ",id,seconds) + result.scoreText + "       " + result.name
        profiles[selected].add(row,id:id,prediction:result.label)
        let title = lastHit ? "He oído «\(result.name)»" : (result.score == nil ? "Sin coincidencia" : "Por debajo del umbral")
        let detail = result.score == nil ? "No se identificó ninguna de las dos frases." :
            "Puntuación \(result.scoreText)  ·  Umbral 0,95"
        let action = listening ? "Sigo escuchando." : "Puedes indicar qué dijiste."
        update(lastHit ? 1 : 6,title,detail + "\n" + String(format:"%.2f s  ·  ",seconds) + action)
    }
    private func evaluateAI(_ spoken: [Int16]) {
        guard let result = neural?.predict(spoken), (0...2).contains(result.label),
              result.similarity.isFinite,
              result.scores.count == 3, result.scores.allSatisfy({ $0.isFinite }) else {
            failedAttempt("No pude analizar la frase","Acércate al micrófono y repite la frase.")
            return
        }
        let scores = result.scores
        lastHit = result.label != 2
        let name = lastHit ? phrases[result.label] : "Otra"
        profiles[selected].attempts += 1
        if lastHit { profiles[selected].hits += 1 }
        let row = String(format:"%3d  %.2f  %6.3f %6.3f %6.3f  %.3f  ",profiles[selected].attempts,
                         Double(spoken.count)/16000, scores[0], scores[1], scores[2],result.similarity)
        profiles[selected].add(row + name + (result.adjusted ? " *" : ""),id:result.id)
        let title = lastHit ? "He oído «\(name)»" : "Otra frase"
        let detail = String(format:"Hola, Còdol %.3f  ·  Còdol %.3f  ·  Otra %.3f",scores[0],scores[1],scores[2])
        let help = listening ? "Al parar, corrige tus pruebas en «Historial»." :
            "Si me he equivocado, pulsa «Indicar qué dije»."
        update(lastHit ? 1 : 6,title,detail + "\n" + help)
    }
    private func evaluate(_ spoken: [Int16]) {
        discardReview()
        if listening {
            liveSawPhrase = true
            resumeAt = Date().addingTimeInterval(1.2)
        }
        guard !spoken.isEmpty else { failedAttempt("Sin voz detectable","Prueba otra vez cerca del micrófono."); return }
        guard (4800...32000).contains(spoken.count) else {
            failedAttempt("Duración fuera de rango","Di la frase en un tiempo de 0,3 a 2 segundos.")
            return
        }
        if board {
            evaluateBoard(spoken)
        } else if usingAI {
            evaluateAI(spoken)
        } else if mode == .learn {
            guard codol_kws_train(spoken,spoken.count) else {
                let reason = describeTake(spoken.count)
                update(6,reason.0,reason.1)
                return
            }
            let n = Int(codol_kws_count())
            if n == 3 {
                let info = String(format:"Parecido entre tomas %.3f  ·  Umbral %.3f",
                                  codol_kws_consistency(),codol_kws_threshold())
                let hint = codol_kws_both_ready() ? "Elige «Ambas» para alternar las dos frases." :
                    "Para usar «Ambas», entrena también «\(phrases[1-selected])»."
                update(1,"Perfil listo",info + "\n" + hint)
            }
            else if codol_kws_recovered() {
                update(5,"Dos tomas coinciden","He sustituido la primera. Solo falta la tercera toma.")
            } else {
                let info = String(format:"%.2f s",Double(spoken.count)/16000)
                update(5,"Toma " + String(n) + " guardada",info + "  ·  Graba otra toma a tu ritmo habitual.")
            }
        } else {
            var score:Float = 0
            var winner: UInt32 = 0
            let hit = paired ? codol_kws_match_both(spoken,spoken.count,&score,&winner) :
                codol_kws_match(spoken,spoken.count,&score)
            let matchName = paired && winner < 2 ? phrases[Int(winner)] : phrase
            let limit = codol_kws_comparison_threshold()
            let other = codol_kws_runner_up()
            profiles[selected].attempts += 1
            if hit { profiles[selected].hits += 1 }
            lastHit = hit
            let reason = describeTake(spoken.count)
            let title = hit ? (paired ? "He oído «\(matchName)»" : "¡Te he oído!") : !codol_kws_can_review() ? reason.0 :
                codol_kws_excluded() ? "Se parece a otra frase" :
                codol_kws_last_reason() == CODOL_KWS_WEAK_SUPPORT ? "Solo coincide una toma" : "Sin coincidencia"
            let detail = !codol_kws_can_review() ? reason.1 :
                String(format:"Mejor %.3f   ·   Segunda %.3f   ·   Umbral %.3f",score,other,limit)
            let summary = hit ? "Sí" : codol_kws_excluded() ? "Descartada" :
                codol_kws_last_reason() == CODOL_KWS_WEAK_SUPPORT ? "Falta apoyo" :
                codol_kws_can_review() ? "No" : reason.0
            let row = String(format:"  %.2f s  %.3f    %.3f   %.3f  ",Double(spoken.count)/16000,score,other,limit)
            let suffix = paired && codol_kws_can_review() ? " · " + matchName : ""
            profiles[selected].add(row + summary + (codol_kws_review_used() ? " *" : "") + suffix)
            let help = listening ? "Sigo escuchando. Para la escucha si quieres corregirme." :
                !hit && codol_kws_can_review() ? (paired ? "Pulsa «Indicar qué dije» y elige la frase correcta." :
                    "Confirma solo si dijiste «\(phrase)».") :
                hit && codol_kws_review_used() ? "Las correcciones han ayudado a reconocer la frase." :
                String(format:"Frase de %.2f s",Double(spoken.count)/16000)
            update(hit ? 1 : 6,title,detail + "\n" + help)
        }
    }
    private func tick() {
        if examples != nil || voiceSetup != nil { return }
        if let pending, Date() >= pending.deadline { resolveConfirmation(false) }
        if !powered { return }
        if let webPanel { webPanel.tick(); return }
        if let motionPanel { motionPanel.tick(); return }
        if handsFree && conversation.phase != .playing {
            advanceConversation()
            if window.isVisible && !window.isMiniaturized { face.needsDisplay = true }
            return
        }
        if let began = demoStart {
            stepDemo(ProcessInfo.processInfo.systemUptime - began)
        } else if let source = capture {
            let (data, level, failed) = source.snapshot(drain:listening)
            if listening {
                let left = 60 - Date().timeIntervalSince(began)
                if failed || data.count >= 256000 || left <= 0 {
                    finishRecording()
                    if failed || data.count >= 256000 { update(6,"Audio interrumpido","Comprueba el dispositivo de entrada.") }
                    return
                }
                stream?.feed(data) { self.evaluate($0) }
                if let when = resumeAt, when <= Date() {
                    resumeAt = nil
                    update(2,"Escucha continua","")
                }
                if resumeAt == nil {
                    detail.stringValue = String(format:"\(prompt) y haz una pausa. Quedan %.0f s.",ceil(left))
                }
                face.energy = level
                face.needsDisplay = true
                return
            }
            if direct && !segment(data,flush:false,question:true).isEmpty { finishRecording(); return }
            if mode != .recording && (!segment(data,flush:false,capacity:captureLimit).isEmpty || Date().timeIntervalSince(began) > 5.0) {
                finishRecording(); return
            }
            if failed || data.count >= 256000 || Date().timeIntervalSince(began) > 8.0 { finishRecording(); return }
            face.energy = level
            if mode != .recording {
                face.needsDisplay = true
                detail.stringValue = String(format: "Escuchando  %.1f s   ·   Haz una pausa al terminar.", Double(data.count)/32000)
                return
            }
            detail.stringValue = String(format: direct ? "%.1f / 8 s  ·  Haz una pausa o pulsa BOOT para terminar." :
                                           "%.1f / 8 s  ·  Pulsa Detener para guardar la prueba.",Double(data.count)/32000)
        } else if let p = player {
            if !p.isPlaying { endPlayback(completed:true); return }
            face.viseme = playbackMouth?.at(p.currentTime)
            p.updateMeters()
            face.energy = UInt32(max(0,min(100, (p.averagePower(forChannel: 0) + 60)*2)))
        }
        if case .mouth = face.sample { return }  // Fotograma fijo elegido en el menú.
        if window.isVisible && !window.isMiniaturized { face.needsDisplay = true }
    }
    @objc private func mic() {
        if handsFree { toggleConversation(); return }
        if let cancel = request {
            request = nil; cancel()
            update(1,"Espera cancelada","La grabación ya pudo salir del Mac.")
        } else if player != nil { endPlayback() }
        else if engine != nil { finishRecording() }
        else if idle {
            if hasVoice && !automaticAvailable { start(.recording,direct:true) }
            else { toggleConversation() }
        }
    }
    private func start(_ selected: Mode, direct: Bool = false) {
            guard !manualMute, !isPreview, powered, !waiting, engine == nil, player == nil, request == nil,
                  selected == .conversation ? (conversation.capturing && automaticAvailable) : idle else { return }
            let ticket = UUID()
            permissionTicket = ticket
            self.direct = direct
            mode = selected
            discardReview()
            waiting = true
            if selected == .conversation && AVCaptureDevice.authorizationStatus(for:.audio) == .authorized {
                waiting = false
                beginRecording()
                return
            }
            update(1,"Permiso de micrófono",selected == .conversation ? "Permite usar el micro para iniciar la escucha." : selected == .live ? "Pruebas locales durante un minuto." : "La grabación dura como máximo ocho segundos.")
            AVCaptureDevice.requestAccess(for: .audio) { [weak self] ok in
                DispatchQueue.main.async {
                    guard let self, self.waiting, self.permissionTicket == ticket, !self.manualMute, self.powered else { return }
                    self.waiting = false
                    if ok { self.beginRecording() }
                    else { self.stopConversation(); self.update(6,"Micrófono bloqueado","Revisa Ajustes del Sistema → Privacidad y seguridad → Micrófono.") }
                }
            }
    }
    private func beginRecording() {
        let e = AVAudioEngine()
        let input = e.inputNode
        let format = input.outputFormat(forBus:0)
        var tapped = false
        do {
            let c = try Capture(format)
            #if compiler(>=6.4)
            if #available(macOS 27.0, *) {
                try input.installAudioTap(onBus:0,bufferSize:AVAudioFrameCount(format.sampleRate * 0.12),format:format) { b,_ in
                    c.accept(AVAudioPCMBuffer(copying:b))
                }
            } else {
                input.installTap(onBus:0,bufferSize:1024,format:format) { b,_ in c.accept(b) }
            }
            #else
            input.installTap(onBus:0,bufferSize:1024,format:format) { b,_ in c.accept(b) }
            #endif
            tapped = true
            e.prepare(); try e.start()
            if mode == .recording { clip = Data() }
            engine = e; capture = c; began = Date()
            if mode == .conversation {
                let wake = conversation.phase == .wake
                gate = HandsFreeAudio(listeningForWake:wake,neural:neural)
                if wake { awaitWake() } else { awaitQuestion() }
            } else if mode == .live {
                stream = ActivationStream(capacity:captureLimit)
                resumeAt = nil
                liveSawPhrase = false
                update(2,"Escucha continua","Pruebas locales durante un minuto.")
            } else if mode == .recording { update(2,"Grabando en este Mac","Máximo ocho segundos.") }
            else { update(mode == .learn ? 5 : 2,prompt,"La toma termina al detectar una pausa o a los cinco segundos.") }
        } catch {
            if tapped { input.removeTap(onBus:0) }
            e.stop()
            stopConversation()
            update(6,"No puedo grabar","Comprueba el dispositivo de entrada de sonido.")
        }
    }
    private func stopInput() {
        engine?.inputNode.removeTap(onBus:0)
        engine?.stop(); engine = nil
    }
    private func finishRecording() {
        stopInput()
        let fromButton = direct
        direct = false
        if mode == .live {
            if board, let (remaining,_,failed) = capture?.snapshot(drain:true), !failed {
                stream?.feed(remaining + Data(count:32000)) { self.evaluate($0) }
            }
            stream = nil; capture = nil; resumeAt = nil
            if builtIn {
                if !liveSawPhrase {
                    failedAttempt("Sin voz detectable","No se detectó una frase completa. Haz una pausa al terminar.")
                } else {
                    update(1,"Escucha detenida","Abre «Historial» para indicar qué dijiste en las últimas 12 pruebas.")
                }
                return
            }
            let line = twoPhrases ? "Pulsa «Indicar qué dije» para corregir el último intento." :
                (lastHit ? "El último intento coincidió. Puedes corregirlo si era otra frase." :
                    "Confirma el último intento solo si dijiste «\(phrase)».")
            update(1,"Escucha detenida",canReview ? line : "El micrófono está apagado.")
            return
        }
        let result = capture?.snapshot()
        capture = nil
        guard let (audio,_,failed) = result, !failed, audio.count >= 8000 else {
            if mode == .recording { update(6,"Sin audio suficiente","Comprueba el micrófono y graba al menos un segundo.") }
            else { failedAttempt("Sin audio suficiente","Comprueba el micrófono y repite la frase.") }
            return
        }
        if mode != .recording { evaluate(segment(audio,flush:true,capacity:captureLimit)); return }
        if fromButton {
            let question = segment(audio,flush:true,question:true)
            guard question.count >= 4000 else {
                update(6,"Sin voz suficiente","Pulsa BOOT y pronuncia la pregunta completa.")
                return
            }
            clip = question.withUnsafeBytes { Data($0) }
        } else { clip = audio }
        if fromButton && hasVoice {
            update(1,"Consulta grabada","La grabación está en el Mac. Confirma para enviarla.")
            ask()
            return
        }
        update(1,"Prueba de micrófono","Tu grabación está en este Mac. Pulsa «Oír mi grabación» para escucharla o «Manos libres» para conversar.")
    }
    @objc private func repeatClip() {
        guard idle else { return }
        if automaticAvailable { start(.recording,direct:true) }
        else if !clip.isEmpty { play(clip, name:"Tu grabación", line:"Prueba local del micrófono.") }
        else if !hasVoice { start(.recording) }
    }
    @objc private func clear() {
        guard idle else { return }
        clip = Data()
        update(0,"Grabación borrada","Puedes volver a grabar cuando quieras.")
    }
    @objc private func testSound() {
        if idle { play(chime(), name:"Prueba de sonido", line:"Tres notas generadas en este Mac.") }
    }
    private func play(_ pcm: Data, name: String, line: String, gesture:String? = nil) {
        do {
            let p = try AVAudioPlayer(data:wav(pcm), fileTypeHint: AVFileType.wav.rawValue)
            p.isMeteringEnabled = true
            guard p.prepareToPlay(), p.play() else { throw Problem.output }
            player = p
            replyPose = PelusaCharacter.gesture(gesture)
            playbackMouth = PlaybackMouth(pcm:pcm)
            update(4,name,line)
            face.viseme = playbackMouth?.at(p.currentTime)
        } catch { stopConversation(); update(6,"Salida de audio no disponible","Comprueba el dispositivo de salida del Mac.") }
    }
    private func endPlayback(completed:Bool = false) {
        let pose = replyPose
        replyPose = nil
        player?.stop(); player = nil; playbackMouth = nil
        defer {
            if completed, let pose, simulatedBoard.settings.gestures, !manualMute {
                face.reaction = ReplyReaction(pose:pose,began:uptime)
            }
        }
        if handsFree {
            conversation.played(at:uptime)
            update(1,"Un momento…","Preparando el micrófono.")
            return
        }
        if hasVoice { update(1,"Listo","Pulsa «Una pregunta» o BOOT para volver a hablar.") }
        else { update(1,"Listo","Pulsa «Manos libres» para hablar con Pelusa.") }
    }
    @objc private func ask() {
        guard idle else { return }
        guard hasVoice else { connectVoice(); return }
        guard !clip.isEmpty else { return }
        if voice?.onDevice == true { sendConfirmed(summary:false); return }
        let confirm = NSAlert()
        confirm.messageText = disclosure.title
        confirm.informativeText = disclosure.details
        confirm.addButton(withTitle:"Cancelar")
        confirm.addButton(withTitle:"Enviar una vez")
        guard confirm.runModal() == .alertSecondButtonReturn else {
            update(1,"Pregunta en el Mac","No se ha enviado. Puedes borrarla o grabar otra.")
            return
        }
        sendConfirmed(summary:false)
    }
    private func sendConfirmed(summary:Bool,greeting:Bool = false,dialogue:UUID? = nil,question:Data? = nil) {
        let data = summary || greeting ? Data() : (question ?? clip)
        guard let service = voice else {
            guard !handsFree, let req = makeRequest(data,token,port,summary:summary) else {
                stopConversation()
                update(6,"Configuración incompleta","Revisa el puerto y el token del servidor local.")
                return
            }
            sendToRelay(req,summary:summary)
            return
        }
        let id = UUID()
        currentID = id
        request = { [weak self] in self?.dropVoice() }
        let title = greeting ? "Preparando el saludo" : summary ? "Consultando Empremta" :
            service.onDevice ? "Pensando en el Mac" : "Consultando a \(disclosure.recipient)"
        update(3,title,greeting ? "Probando la voz de \(disclosure.recipient).\nEl micrófono sigue apagado." :
               "El micrófono está apagado mientras Pelusa responde.")
        service.send(data,summary:summary,dialogue:dialogue,greeting:greeting) { [weak self] result in
            guard let self, self.currentID == id, self.request != nil else { return }
            self.request = nil
            guard let reply = result else {
                self.dropVoice()
                self.stopConversation()
                self.update(6,"Sesión interrumpida","Pulsa «Conectar IA» para volver a iniciar la voz.")
                return
            }
            guard reply.status == 200, let pcm = reply.audio, (2...640000).contains(pcm.count), pcm.count % 2 == 0,
                  pcm != data else {
                let reason: (String,String)
                if service.onDevice, let hint = reply.error { reason = ("Voz local no disponible",hint) }
                else if reply.audio == data { reason = ("Eco descartado","La respuesta coincidía con tu grabación.") }
                else { reason = VoiceSession.reason(reply,provider:self.disclosure.recipient) }
                self.stopConversation()
                self.update(6,reason.0,reason.1)
                return
            }
            if self.handsFree && !self.conversation.reply() { return }
            let message = summary ? summaryText175(reply.day) : nil
            self.play(pcm,name:greeting ? "Hola, soy Pelusa" : summary ? "Resumen de Empremta" : "Pelusa · \(self.disclosure.recipient)",
                      line:message ?? (self.handsFree ? "El micrófono se activará cuando termine de hablar." : "Voz generada por inteligencia artificial."),
                      gesture:greeting || summary ? nil : reply.gesture)
        }
    }
    private func sendToRelay(_ req:URLRequest,summary:Bool) {
        let config = URLSessionConfiguration.ephemeral
        config.connectionProxyDictionary = [:]
        config.urlCache = nil; config.httpCookieStorage = nil
        config.timeoutIntervalForResource = 65
        let session = URLSession(configuration:config, delegate:NoRedirect(), delegateQueue:nil)
        let id = UUID()
        currentID = id
        let task = session.dataTask(with:req) { [weak self] bytes, reply, _ in
            DispatchQueue.main.async {
                guard let self, self.request != nil, self.currentID == id else { return }
                self.request = nil
                guard let bytes, let http = reply as? HTTPURLResponse, validReply(bytes,http) else {
                    if summary {
                        self.update(6,"Sin resumen","Comprueba el puente y la conexión de Empremta.\nNo se han podido consultar tus datos.")
                    } else {
                        self.update(6,"Sin respuesta de IA","Comprueba el servidor y su configuración.")
                    }
                    return
                }
                if !summary && bytes == req.httpBody {
                    self.update(6,"Eco descartado","El servidor devolvió tu propia grabación. Comprueba el proveedor de voz.")
                    return
                }
                let message = summary ? summaryText175(http.value(forHTTPHeaderField:"X-Codol-Day")) : nil
                self.play(bytes, name:summary ? "Resumen de Empremta" : "Respuesta de \(self.disclosure.name ?? "IA")",
                          line:message ?? "Voz generada por inteligencia artificial.",
                          gesture:summary ? nil : http.value(forHTTPHeaderField:"X-Codol-Gesture"))
            }
        }
        request = { task.cancel() }
        update(3,summary ? "Consultando Empremta" : "Consultando a \(disclosure.recipient)","La petición se ha enviado al servidor local.")
        task.resume(); session.finishTasksAndInvalidate()
    }
    private var currentID = UUID()
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
    func applicationWillTerminate(_ note: Notification) {
        NSWorkspace.shared.notificationCenter.removeObserver(self)
        stopConversation()
        examples?.cancel()
        voiceSetup?.cancel()
        voiceStarting = false; voice?.stop(); voice = nil
        buttons.reset(); webPanel?.stop(); timer?.invalidate(); waiting = false; request?(); request = nil
        stopInput(); capture = nil; stream = nil; player?.stop(); playbackMouth = nil; clip = Data(); codol_kws_clear_all()
    }
}

func writeIcon(_ source: String, _ path: String) throws {
    let sourceURL = URL(fileURLWithPath: source)
    guard let file = CGImageSourceCreateWithURL(sourceURL as CFURL, nil),
          let image = CGImageSourceCreateImageAtIndex(file,0,nil) else { throw Problem.input }
    func length(_ n: Int) -> Data {
        var big = UInt32(n).bigEndian
        return withUnsafeBytes(of: &big) { Data($0) }
    }
    var body = Data()
    for (size,normal,retina) in [(16,"icp4","ic11"), (32,"icp5","ic12"), (128,"ic07","ic13"),
                                  (256,"ic08","ic14"), (512,"ic09","ic10")] {
        for scale in [1,2] {
            let px = size * scale
            let side = CGFloat(px)
            guard let context = CGContext(data:nil,width:px,height:px,bitsPerComponent:8,bytesPerRow:4*px,
                           space:CGColorSpace(name:CGColorSpace.sRGB)!,bitmapInfo:CGImageAlphaInfo.premultipliedLast.rawValue)
            else { throw Problem.output }
            let rect = CGRect(x:0,y:0,width:side,height:side).insetBy(dx:0.045*side,dy:0.045*side)
            context.setFillColor(color(0x193855).cgColor)
            context.fillEllipse(in:rect)
            let faceRect = rect.insetBy(dx:side*0.022,dy:side*0.022)
            context.addEllipse(in:faceRect); context.clip()
            context.interpolationQuality = .high
            context.draw(image,in:faceRect)
            let bytes = NSMutableData()
            guard let result = context.makeImage(),
                  let destination = CGImageDestinationCreateWithData(bytes,"public.png" as CFString,1,nil)
            else { throw Problem.output }
            CGImageDestinationAddImage(destination,result,nil)
            if !CGImageDestinationFinalize(destination) { throw Problem.output }
            body.append(contentsOf:(scale == 1 ? normal : retina).utf8)
            body.append(length(8+bytes.length)); body.append(bytes as Data)
        }
    }
    try (Data("icns".utf8) + length(8+body.count) + body).write(to:URL(fileURLWithPath:path))
}

if CommandLine.arguments.count == 4 && CommandLine.arguments[1] == "--icon" {
    try writeIcon(CommandLine.arguments[2],CommandLine.arguments[3])
} else if CommandLine.arguments.contains("--test") {
    try verify()
    try Maintenance175.verify()
    try LocalDetector.verify()
    try Detector175.verify()
    Conversation.verify()
    PelusaCharacter.verify()
    ReplyReaction.verify()
    try HandsFreeAudio.verify()
    OnDeviceVoice.verify()
} else if CommandLine.arguments.count == 3 && CommandLine.arguments[1] == "--verify-handsfree" {
    try HandsFreeAudio.verify(URL(fileURLWithPath:CommandLine.arguments[2],isDirectory:true))
} else if CommandLine.arguments.contains("--test-ia") {
    try VoiceSetup.verify()
    try VoiceSession.verify()
} else if CommandLine.arguments.contains("--test-panel") {
    try Maintenance175.testLoopback()
} else if CommandLine.arguments.count == 3 && CommandLine.arguments[1] == "--verify-175" {
    try Detector175.verify(URL(fileURLWithPath:CommandLine.arguments[2],isDirectory:true))
} else if CommandLine.arguments.count == 3 && CommandLine.arguments[1] == "--verify-note" {
    do {
        guard let model = LocalDetector.load() else { throw Problem.input }
        let rows = try VoiceNote.segments(URL(fileURLWithPath:CommandLine.arguments[2]))
        for pcm in rows {
            if let result = model.predict(pcm) {
                print(pcm.count, result.label, result.scores)
            } else { print(pcm.count, "sin resultado") }
        }
    } catch {
        FileHandle.standardError.write(Data("No se pudo analizar la nota con IA Mac (\(error)).\n".utf8))
        exit(1)
    }
} else if CommandLine.arguments.count == 3 && CommandLine.arguments[1] == "--verify-neural" {
    do {
        let folder = URL(fileURLWithPath:CommandLine.arguments[2],isDirectory:true).resolvingSymlinksInPath()
        try LocalDetector.verify(folder)
    } catch {
        FileHandle.standardError.write(Data("No se pudo evaluar la carpeta de pruebas (\(error)).\n".utf8))
        exit(1)
    }
} else {
    let app = NSApplication.shared
    let preview = Preview()
    app.setActivationPolicy(CommandLine.arguments.contains("--preview") ? .accessory : .regular)
    app.delegate = preview
    withExtendedLifetime(preview) { app.run() }
}
