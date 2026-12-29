import AppKit
import CryptoKit
import Network

// The simulated board survives opening/closing maintenance, but not quitting
// Còdol. There is no connection to real flash, Wi-Fi settings or audio input.
struct SimSettings175: Codable, Equatable {
    var brightness = 56
    var volume = 50
    var lift = true
    var gestures = true
    var opacity: CGFloat { (CGFloat(brightness)/100).squareRoot() }
}

final class SimBoard175 {
    var settings = SimSettings175()
    var version = 2026122901
}

private struct PanelReply {
    var code: Int
    var mime: String
    var bytes: Data
    init(_ code: Int, _ mime: String, _ bytes: Data) {
        self.code = code
        self.mime = mime
        self.bytes = bytes
    }
    static func json(_ value: [String:Any], code: Int = 200) -> PanelReply {
        PanelReply(code, "application/json; charset=utf-8", (try? JSONSerialization.data(withJSONObject:value)) ?? Data())
    }
    static func error(_ code: Int, _ message: String) -> PanelReply {
        json(["error":message],code:code)
    }
    static var ok: PanelReply { json(["ok":true]) }
    var wire: Data {
        let reason = HTTPURLResponse.localizedString(forStatusCode:code)
        let ascii = reason.utf8.allSatisfy { (32...126).contains($0) } ? reason : "Response"
        let headers = [
            "HTTP/1.1 \(code) \(ascii)", "Content-Type: \(mime)", "Content-Length: \(bytes.count)",
            "Connection: close", "Cache-Control: no-store", "X-Content-Type-Options: nosniff",
            "X-Frame-Options: DENY", "Referrer-Policy: same-origin",
            "Permissions-Policy: microphone=(), camera=(), geolocation=()",
            "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'"
        ]
        return Data((headers.joined(separator:"\r\n")+"\r\n\r\n").utf8) + bytes
    }
}

// One bounded HTTP/1.x request per socket. No path-to-file mapping, redirects,
// persistent connections or cross-origin permissions.
private struct PanelRequest {
    let path: String
    let credential: String
    let body: Data
    enum Result {
        case more
        case reject(PanelReply)
        case request(PanelRequest)
    }
    static let maxBody = 6*1024*1024 + 64
    static let maxHeader = 8192
    private static let divider = Data("\r\n\r\n".utf8)
    static func parse(_ data: Data, host: String) -> Result {
        let invalid = Result.reject(.error(400,"Petición no válida."))
        guard let split = data.prefix(maxHeader).range(of:divider) else {
            return data.count >= maxHeader ? invalid : .more
        }
        guard let text = String(data:data[..<split.lowerBound],encoding:.utf8) else { return invalid }
        let lines = text.components(separatedBy:"\r\n")
        let first = lines[0].components(separatedBy:" ")
        guard first.count == 3, ["HTTP/1.0","HTTP/1.1"].contains(first[2]) else { return invalid }
        let method = first[0], path = first[1]
        var fields = [String:String]()
        for line in lines.dropFirst() {
            guard let sep = line.firstIndex(of:":") else { return invalid }
            let key = line[..<sep].lowercased()
            guard !key.isEmpty, fields[key] == nil,
                  key.utf8.allSatisfy({ (97...122).contains($0) || (48...57).contains($0) || $0 == 45 }) else { return invalid }
            fields[key] = line[line.index(after:sep)...].trimmingCharacters(in:.whitespaces)
        }
        guard fields["host"] == host, fields["origin"].map({ $0 == "http://"+host }) ?? (method=="GET"),
              fields["sec-fetch-site"] != "cross-site" else { return .reject(.error(403,"Origen no permitido.")) }
        let count = fields["content-length"] ?? "0"
        guard fields["transfer-encoding"] == nil, count.utf8.allSatisfy({ (48...57).contains($0) }),
              let n = Int(count) else { return invalid }
        let type = fields["content-type"]?.components(separatedBy:";").first?.lowercased()
        switch (method,path) {
        case ("GET","/"),("GET","/pelusa.png"),("GET","/api/status"),("GET","/api/demo"),
             ("POST","/api/pair"),("POST","/api/logout"),("POST","/api/cancel"):
            guard n == 0 else { return invalid }
        case ("POST","/api/update"):
            guard n > 64, n <= maxBody else { return .reject(.error(413,"Tamaño de archivo no válido.")) }
            guard type == "application/octet-stream" else { return invalid }
        case ("POST","/api/settings"):
            guard type == "application/json", (1...512).contains(n) else { return invalid }
        default: return .reject(.error(404,"Recurso desconocido."))
        }
        let length = data.count - split.upperBound
        if length < n { return .more }
        guard length == n else { return invalid }
        return .request(PanelRequest(path:path,credential:fields["x-codol"] ?? "",body:Data(data.suffix(n))))
    }
}

// All mutable state, network callbacks and native approval buttons run on
// the main queue. Network I/O is asynchronous and each connection is bounded.
private final class PanelSession175 {
    let board: SimBoard175
    private let signingKey = P256.Signing.PrivateKey()
    private var deadline: Date
    private var finishAt: Date?
    private var failedBoot = false
    private var attempts = 0
    private var token = ""
    private(set) var pin = String(format:"%06d",Int.random(in:0...999999))
    private(set) var next: Int?
    private(set) var revision = 0
    private(set) var stage = "idle"
    private(set) var usb = true
    private(set) var message = ""
    var seconds: Int { max(0,Int(ceil(deadline.timeIntervalSinceNow))) }
    var locked: Bool { attempts >= 5 }
    var active: Bool { usb && !locked && seconds > 0 }
    var paired: Bool { !token.isEmpty }
    init(board: SimBoard175, at: Date = Date()) {
        self.board = board
        deadline = at.addingTimeInterval(600)
    }
    private func cancel() {
        next = nil
        finishAt = nil
        stage = "idle"
        message = ""
    }
    func disconnect() {
        usb = false
        token = ""
        pin = ""
        cancel()
    }
    func approve(failure: Bool, now: Date = Date()) {
        guard active && paired && stage == "pending" && next != nil else { return }
        failedBoot = failure
        stage = "reboot"
        finishAt = now.addingTimeInterval(2)
    }
    func tick(now: Date = Date()) {
        if !active {
            token = ""
            pin = ""
            cancel()
            return
        }
        guard let finishAt, now >= finishAt, let next else { return }
        if failedBoot {
            message = "Fallo de arranque. Se recuperó la versión anterior."
            stage = "error"
        } else {
            board.version = next
            stage = "done"
        }
        self.next = nil
        self.finishAt = nil
    }
    // A simulation deliberately has its own magic, key and payload. The
    // ephemeral signing key cannot sign board firmware or other user data.
    private var payload: Data {
        Data("CODOL-SIM-175\n\(board.version + 1)\n".utf8) + Data(repeating:0x5a,count:65536)
    }
    private func demo() -> PanelReply {
        let bytes = payload
        guard let signature = try? signingKey.signature(for:bytes) else { return .error(500,"No se pudo preparar la prueba.") }
        return PanelReply(200,"application/octet-stream",signature.rawRepresentation + bytes)
    }
    private func stageUpdate(_ bytes: Data) -> PanelReply {
        guard stage != "pending", stage != "reboot" else { return .error(409,"Ya hay una actualización en curso.") }
        let data = payload
        guard bytes.count == data.count+64,
              let signature = try? P256.Signing.ECDSASignature(rawRepresentation:bytes.prefix(64)),
              signingKey.publicKey.isValidSignature(signature,for:bytes.dropFirst(64)),
              bytes.dropFirst(64) == data else {
            stage = "error"
            message = "Usa la actualización de prueba de esta sesión."
            return .error(422,message)
        }
        next = board.version + 1
        revision += 1
        stage = "pending"
        message = ""
        return .ok
    }
    func handle(_ r: PanelRequest) -> PanelReply {
        tick()
        let settings = board.settings
        if r.path == "/api/status" {
            return .json(["sim":true,"usb":usb,"version":String(board.version),
                          "brightness":settings.brightness,"volume":settings.volume,
                          "lift":settings.lift,"gestures":settings.gestures,"stage":stage,
                          "next":next.map(String.init) ?? "","seconds":seconds,"locked":locked,"error":message])
        }
        guard active else {
            if locked { return .error(429,"Cinco intentos fallidos. Vuelve a abrir el panel en el Mac.") }
            return .error(403,"La sesión ha terminado.")
        }
        switch r.path {
        case "/", "/pelusa.png":
            let html = r.path == "/"
            guard let url = Bundle.main.url(forResource:html ? "index":"pelusa",withExtension:html ? "html":"png"),
                  let bytes = try? Data(contentsOf:url) else { return .error(500,"Faltan recursos en la app.") }
            return PanelReply(200,html ? "text/html; charset=utf-8":"image/png",bytes)
        case "/api/pair":
            guard r.credential == pin else {
                attempts += 1
                if locked { tick(); return .error(429,"Cinco intentos fallidos. Vuelve a abrir el panel en el Mac.") }
                return .error(403,"PIN incorrecto. Quedan \(5-attempts) intentos.")
            }
            attempts = 0
            token = SymmetricKey(size:.bits256).withUnsafeBytes { Data($0).base64EncodedString() }
            return .json(["token":token])
        default: break
        }
        guard paired && r.credential == token else { return .error(401,"Vuelve a introducir el PIN del Mac.") }
        switch r.path {
        case "/api/demo": return demo()
        case "/api/update": return stageUpdate(r.body)
        case "/api/cancel":
            guard stage != "reboot" else { return .error(409,"Ya se está reiniciando.") }
            cancel()
        case "/api/logout":
            token = ""
            if stage != "reboot" { cancel() }
            pin = String(format:"%06d",Int.random(in:0...999999))
        case "/api/settings":
            guard stage != "pending" && stage != "reboot" else { return .error(409,"Termina primero la actualización.") }
            guard let obj = try? JSONSerialization.jsonObject(with:r.body) as? [String:Any], obj.count == 4,
                  let s = try? JSONDecoder().decode(SimSettings175.self,from:r.body),
                  (5...100).contains(s.brightness), (0...100).contains(s.volume)
            else { return .error(400,"Revisa el brillo, el volumen y los gestos.") }
            board.settings = s
        default: return .error(404,"Recurso desconocido.")
        }
        return .ok
    }
}

private final class PanelServer175 {
    private let listener: NWListener
    private let session: PanelSession175
    private var connections = [ObjectIdentifier:NWConnection]()
    private var host = ""
    private var closed = false
    init(_ session: PanelSession175) throws {
        self.session = session
        let params = NWParameters.tcp
        params.requiredInterfaceType = .loopback
        params.requiredLocalEndpoint = .hostPort(host:.ipv4(.loopback),port:.any)
        listener = try NWListener(using:params)
    }
    func start(onReady: @escaping (URL?) -> Void) {
        listener.stateUpdateHandler = { [weak self] state in
            guard let self, !self.closed else { return }
            switch state {
            case .ready:
                guard let port = self.listener.port else { self.stop(); onReady(nil); return }
                self.host = "127.0.0.1:\(port.rawValue)"
                onReady(URL(string:"http://\(self.host)/"))
            case .failed, .waiting:
                self.stop()
                onReady(nil)
            default: break
            }
        }
        listener.newConnectionHandler = { [weak self] c in
            guard let self, case .hostPort(.ipv4(.loopback), _) = c.endpoint, !self.closed,
                  !self.host.isEmpty, self.connections.count < 8 else { c.cancel(); return }
            self.connections[ObjectIdentifier(c)] = c
            c.stateUpdateHandler = { [weak self,weak c] state in
                guard let c else { return }
                switch state {
                case .failed, .cancelled: self?.finish(c)
                default: break
                }
            }
            c.start(queue:.main)
            self.receive(c,Data())
            DispatchQueue.main.asyncAfter(deadline:.now()+20) { [weak self,weak c] in
                if let c { self?.finish(c) }
            }
        }
        listener.start(queue:.main)
    }
    private func receive(_ c: NWConnection, _ input: Data) {
        c.receive(minimumIncompleteLength:1,maximumLength:65536) { [weak self,weak c] bytes,_,eof,error in
            guard let self, let c, self.connections[ObjectIdentifier(c)] != nil else { return }
            guard error == nil, let bytes, !bytes.isEmpty else { self.finish(c); return }
            let data = input + bytes
            let reply: PanelReply
            switch PanelRequest.parse(data,host:self.host) {
            case .more:
                if eof { self.finish(c) }
                else { self.receive(c,data) }
                return
            case .reject(let reason): reply = reason
            case .request(let request): reply = self.session.handle(request)
            }
            c.send(content:reply.wire,contentContext:.finalMessage,isComplete:true,completion:.contentProcessed { [weak self, weak c] _ in
                if let c { self?.finish(c) }
            })
        }
    }
    private func finish(_ c: NWConnection) {
        if connections.removeValue(forKey:ObjectIdentifier(c)) != nil { c.cancel() }
    }
    func stop() {
        closed = true
        listener.cancel()
        for c in connections.values { c.cancel() }
        connections.removeAll()
    }
}

// A physical action belongs to the native window. There is intentionally no
// HTTP endpoint to approve a flash, request a failed boot or restore power.
final class Maintenance175: NSView {
    var onClose: (() -> Void)?
    private let face = FaceView(frame:NSRect(x:49,y:269,width:354,height:354))
    var onStagingChanged: ((Bool) -> Void)?
    private var displayedRevision: Int?
    var pendingUpdate: Bool { displayedRevision != nil }
    func confirmFromKey() {
        guard displayedRevision == session.revision, session.stage == "pending" else { return }
        session.approve(failure:false)
        tick()
    }
    private let code = NSTextField(labelWithString:"")
    private let caption = NSTextField(labelWithString:"")
    private let link = NSTextField(labelWithString:"")
    private let heading = NSTextField(labelWithString:"")
    private let message = NSTextField(labelWithString:"")
    private let version = NSTextField(labelWithString:"")
    private let values = NSTextField(labelWithString:"")
    private let interval = NSTextField(labelWithString:"")
    private let confirm = NSTextField(labelWithString:"")
    private let browse = Pill(), rollback = Pill(), cable = Pill()
    private var session: PanelSession175
    private var server: PanelServer175?
    private var address: URL?
    private var failed = false
    private var lastState = ""
    private var lastUI = ""
    private let preview: Bool
    private var lockUntil: Date?
    required init?(coder: NSCoder) { fatalError("Programmatic view") }
    override var acceptsFirstResponder: Bool { true }
    override func cancelOperation(_ sender: Any?) { close() }
    init(frame: NSRect, board: SimBoard175, preview: Bool) {
        self.preview = preview
        session = PanelSession175(board:board)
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
            field.maximumNumberOfLines = 4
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
        label("",NSRect(x:20,y:243,width:420,height:25),15,0x9fe0ff,.semibold,caption,center:true)
        label("",NSRect(x:20,y:175,width:420,height:69),48,0xf3f8ff,.medium,code,center:true)
        code.font = NSFont.monospacedDigitSystemFont(ofSize:48,weight:.medium)
        label("",NSRect(x:15,y:129,width:430,height:29),15,0xb6cadd,.regular,link,center:true)
        link.font = NSFont.monospacedSystemFont(ofSize:15,weight:.medium)
        link.isSelectable = true
        button(browse,NSRect(x:66,y:73,width:328,height:44),"Abrir en navegador",#selector(openBrowser))
        label("Solo en este Mac. La placa real usa codol.local.",NSRect(x:16,y:24,width:428,height:26),
              13,0xb6cadd,.medium,center:true)
        label("Panel web",NSRect(x:485,y:622,width:302,height:28),20,0xf3f8ff,.semibold)
        label("AMOLED 1.75C   /   SIMULACIÓN",NSRect(x:485,y:591,width:302,height:24),12,0x9fe0ff,.semibold)
        label("",NSRect(x:485,y:550,width:300,height:24),14,0xb6cadd,.medium,version)
        label("",NSRect(x:485,y:511,width:300,height:28),14,0x68e4d3,.semibold,interval)
        let divider = NSBox(frame:NSRect(x:485,y:493,width:300,height:1))
        divider.boxType = .separator
        addSubview(divider)
        label("",NSRect(x:485,y:435,width:300,height:30),18,0xf3f8ff,.semibold,heading)
        label("",NSRect(x:485,y:351,width:300,height:82),14,0xb6cadd,.regular,message)
        label("",NSRect(x:485,y:305,width:300,height:35),15,0x68e4d3,.semibold,confirm,center:true)
        button(rollback,NSRect(x:485,y:254,width:300,height:43),"Simular fallo",#selector(simulateFailure))
        label("",NSRect(x:485,y:173,width:300,height:54),13,0x9fe0ff,.medium,values)
        button(cable,NSRect(x:485,y:99,width:300,height:43),"Desconectar USB",#selector(toggleUSB))
        let done = Pill()
        button(done,NSRect(x:485,y:37,width:300,height:44),"Volver al simulador",#selector(close))
        done.keyEquivalent = "\u{1b}"
        done.accent = 0x9fe0ff
        if !preview { connect() }
        tick()
    }
    private func connect() {
        failed = false
        lockUntil = nil
        do {
            let service = try PanelServer175(session)
            server = service
            service.start { [weak self] url in
                self?.address = url
                self?.failed = (url == nil)
                self?.tick()
            }
        } catch { failed = true }
    }
    func stop() {
        server?.stop()
        server = nil
        address = nil
        session.disconnect()
    }
    @objc private func close() { stop(); onClose?() }
    @objc private func toggleUSB() {
        let resume = !session.active || failed
        stop()
        if resume {
            session = PanelSession175(board:session.board)
            connect()
        }
        tick()
    }
    @objc private func openBrowser() {
        guard session.active, let address, !preview else { return }
        if !NSWorkspace.shared.open(address) { link.isSelectable = true; link.selectText(nil) }
    }
    @objc private func simulateFailure() {
        guard displayedRevision == session.revision else { return }
        session.approve(failure:true)
        tick()
    }
    func tick() {
        session.tick()
        if !session.active && server != nil {
            if lockUntil == nil { lockUntil = Date().addingTimeInterval(1) }
            if let lockUntil, lockUntil < Date() {
                server?.stop()
                server = nil
                address = nil
            }
        }
        let board = session.board, s = board.settings
        let online = (preview || address != nil) && session.active && !failed
        let pending = online && session.stage == "pending"
        let revision = pending ? session.revision : nil
        if revision != displayedRevision {
            displayedRevision = revision
            onStagingChanged?(pending)
        }
        let scene = !session.usb ? "off" : session.locked ? "locked" :
            !session.active ? "expired" : failed ? "failed" : !online ? "connecting" :
            !session.paired ? "pin" : session.stage
        if scene != lastState {
            lastState = scene
            face.screenOff = scene == "off" || scene == "reboot"
            face.begin(1,simulated:false)
            face.sample = .gesture(PELUSA_RESPIRAR)
            switch scene {
            case "pin":
                heading.stringValue = "Enlaza el navegador"
                message.stringValue = "Abre el panel y escribe el PIN de Pelusa. Puedes cambiar los ajustes y probar una actualización sin instalar nada."
            case "idle":
                face.sample = .gesture(PELUSA_SALUDAR)
                heading.stringValue = "Panel conectado"
                message.stringValue = "Prueba los ajustes en el navegador. Para ensayar el reinicio, envía la actualización de prueba y vuelve aquí."
            case "pending":
                face.sample = .gesture(PELUSA_PREGUNTAR)
                heading.stringValue = "¿Instalar la prueba?"
                message.stringValue = "La versión \(session.next ?? 0) tiene una firma de prueba válida. Confirma la instalación o provoca un fallo de arranque."
            case "reboot":
                heading.stringValue = "Reiniciando…"
                message.stringValue = "Pelusa comprueba la nueva versión antes de activarla."
            case "done":
                face.sample = .gesture(PELUSA_EXITO)
                heading.stringValue = "Actualización completada"
                message.stringValue = "La nueva versión simulada está activa. Puedes repetir la prueba o volver a Còdol."
            case "error":
                face.sample = .gesture(PELUSA_PREOCUPARSE)
                heading.stringValue = "Versión conservada"
                message.stringValue = session.message
            case "off":
                heading.stringValue = "Solo batería"
                message.stringValue = "El servidor local se ha detenido. Vuelve a conectar el USB simulado para crear otra sesión."
            case "connecting":
                heading.stringValue = "Preparando el panel…"
                message.stringValue = "El servidor solo se abre en este Mac."
            case "failed":
                heading.stringValue = "Panel no disponible"
                message.stringValue = "No se ha podido abrir el puerto local. Reintenta la conexión o vuelve al simulador."
            default:
                heading.stringValue = session.locked ? "Demasiados intentos" : "Sesión caducada"
                message.stringValue = "Inicia otra sesión para generar un PIN nuevo y volver a abrir el panel."
            }
        }
        face.alphaValue = s.opacity
        face.needsDisplay = true
        let seconds = session.seconds
        let ui = "\(scene) \(seconds) \(session.pin) \(s.brightness) \(s.volume) \(s.lift) \(s.gestures) \(board.version)"
        guard ui != lastUI else { return }
        lastUI = ui
        caption.stringValue = !online ? "PANEL DESCONECTADO" : "PIN DE ENLACE"
        code.stringValue = !online ? "—" : preview ? "000000" : session.pin
        link.stringValue = online ? (address?.absoluteString ?? "Panel local de prueba") : ""
        browse.isEnabled = online && !preview
        browse.accent = browse.isEnabled ? 0x68e4d3 : nil
        confirm.stringValue = pending ? "Pulsa BOOT para instalar" : ""
        rollback.isEnabled = pending
        rollback.accent = pending ? 0xffbfa5 : nil
        cable.title = failed || (session.usb && !session.active) ? "Nuevo PIN y sesión" : session.usb ? "Desconectar USB" : "Conectar USB"
        version.stringValue = "Firmware   \(board.version)"
        interval.stringValue = online ? String(format:"USB   ·   Quedan %02d:%02d",seconds/60,seconds%60) : "Servidor apagado"
        values.stringValue = "Brillo \(s.brightness) %   ·   Volumen \(s.volume) %\nAl levantar \(s.lift ? "sí" : "no")   ·   Gestos \(s.gestures ? "sí" : "no")"
    }
}

extension Maintenance175 {
    static func verify() throws {
        let board = SimBoard175(), s = PanelSession175(board:board)
        let host = "127.0.0.1:23456"
        func call(_ path:String, _ credential:String = "", _ body:Data = Data()) -> PanelReply {
            s.handle(PanelRequest(path:path,credential:credential,body:body))
        }
        let header = "POST /api/pair HTTP/1.1\r\nHost: \(host)\r\nOrigin: http://\(host)\r\nX-Codol: 000000\r\n"
        for bad in ["Host: \(host)\r\n","Transfer-Encoding: chunked\r\n","Content-Length: 42\r\n"] {
            guard case .reject = PanelRequest.parse(Data((header+bad+"\r\n").utf8),host:host) else { fatalError() }
        }
        for wrong in [header.replacingOccurrences(of:"http://"+host,with:"https://example.org"),
                      header.replacingOccurrences(of:"Host: "+host,with:"Host: codol.local")] {
            guard case .reject = PanelRequest.parse(Data((wrong+"\r\n").utf8),host:host) else { fatalError() }
        }
        let fragmented = Data("POST /api/settings HTTP/1.1\r\nHost: \(host)\r\nOrigin: http://\(host)\r\nContent-Type: application/json\r\nContent-Length: 2\r\n\r\n{".utf8)
        guard case .more = PanelRequest.parse(fragmented,host:host),
              case .request(let request) = PanelRequest.parse(fragmented+Data("}".utf8),host:host),
              request.body == Data("{}".utf8) else { fatalError() }
        precondition(call("/api/demo").code == 401 && call("/api/settings").code == 401)
        let pair = call("/api/pair",s.pin)
        let token = try JSONDecoder().decode([String:String].self,from:pair.bytes)["token"]!
        let edits = SimSettings175(brightness:25,volume:0,lift:false,gestures:false)
        let patch = try JSONEncoder().encode(edits)
        precondition(call("/api/settings",token,patch).code == 200 && board.settings == edits)
        let bad = try JSONEncoder().encode(SimSettings175(brightness:0))
        precondition(call("/api/settings",token,bad).code == 400 && board.settings == edits)
        let bytes = call("/api/demo",token).bytes
        var wrong = bytes
        wrong[0] ^= 0x80
        precondition(call("/api/update",token,wrong).code == 422 && s.next == nil)
        precondition(call("/api/update",token,bytes).code == 200 && s.stage == "pending")
        precondition(call("/api/cancel",token).code == 200 && s.stage == "idle")
        let prior = board.version
        for fail in [true,false] {
            precondition(call("/api/update",token,bytes).code == 200 && s.stage == "pending")
            precondition(call("/api/confirm",token).code == 404 && board.version == prior)
            precondition(call("/api/update",token,bytes).code == 409)
            s.approve(failure:fail)
            precondition(s.stage == "reboot" && call("/api/cancel",token).code == 409)
            s.tick(now:Date().addingTimeInterval(3))
            precondition(s.stage == (fail ? "error":"done") && board.version == (fail ? prior:prior+1))
        }
        precondition(call("/api/update",token,bytes).code == 422)
        precondition(call("/api/logout",token).code == 200 && call("/api/settings",token,patch).code == 401)
        for i in 1...5 { precondition(call("/api/pair","wrong").code == (i==5 ? 429:403)) }
        precondition(s.locked && !s.paired && !s.active)
        let expired = PanelSession175(board:board,at:Date().addingTimeInterval(-601))
        precondition(!expired.active && expired.handle(PanelRequest(path:"/api/pair",credential:expired.pin,body:Data())).code == 403)
        let cable = PanelSession175(board:board)
        func apply(_ path:String,_ key:String,_ bytes:Data=Data())->PanelReply {
            cable.handle(PanelRequest(path:path,credential:key,body:bytes))
        }
        let second = try JSONDecoder().decode([String:String].self,from:apply("/api/pair",cable.pin).bytes)["token"]!
        precondition(apply("/api/update",second,apply("/api/demo",second).bytes).code == 200)
        cable.disconnect()
        cable.approve(failure:false)
        precondition(!cable.paired && !cable.active && cable.next == nil && board.version == prior+1)
        print("Panel de la 1.75C · PIN, caducidad, bloqueo, USB, ajustes, firma, confirmación y recuperación simulada correctos.")
    }

    // Optional CI test. The standard --test runner never opens a socket.
    static func testLoopback() throws {
        let session = PanelSession175(board:SimBoard175())
        let listener = try PanelServer175(session)
        let deadline = Date().addingTimeInterval(20)
        let http = URLSession(configuration:.ephemeral)
        var finished = false
        listener.start { url in
            guard let url else {
                FileHandle.standardError.write(Data("No se pudo abrir la interfaz de retorno.\n".utf8))
                exit(1)
            }
            let pin = session.pin
            Task { @MainActor in
                do {
                    func request(_ path:String, _ credential:String? = nil, _ body:Data? = nil) async throws -> Data {
                        var r = URLRequest(url:path.isEmpty ? url : url.appendingPathComponent(path))
                        r.cachePolicy = .reloadIgnoringLocalAndRemoteCacheData
                        r.timeoutInterval = 4
                        r.setValue(credential,forHTTPHeaderField:"X-Codol")
                        if let body {
                            r.httpMethod = "POST"
                            r.setValue("http://127.0.0.1:\(url.port!)",forHTTPHeaderField:"Origin")
                            r.httpBody = body
                            if !body.isEmpty { r.setValue("application/octet-stream",forHTTPHeaderField:"Content-Type") }
                        }
                        let (bytes,response) = try await http.data(for:r)
                        precondition((response as? HTTPURLResponse)?.statusCode == 200)
                        return bytes
                    }
                    let html = try await request("")
                    let picture = try await request("pelusa.png")
                    precondition(html.count > 1024 && picture.first == 137)
                    let paired = try await request("api/pair",pin,Data())
                    let key = try JSONDecoder().decode([String:String].self,from:paired)["token"]!
                    let payload = try await request("api/demo",key)
                    _ = try await request("api/update",key,payload)
                    precondition(session.stage == "pending")
                    _ = try await request("api/cancel",key,Data())
                    _ = try await request("api/logout",key,Data())
                    precondition(!session.paired && session.stage == "idle")
                    finished = true
                } catch { fatalError("Fallo en la prueba de conexión local.") }
            }
        }
        while !finished && deadline.timeIntervalSinceNow > 0 {
            RunLoop.main.run(until:Date().addingTimeInterval(0.02))
        }
        listener.stop()
        http.invalidateAndCancel()
        precondition(finished)
        print("Panel HTTP accesible en la interfaz de retorno. Recursos, emparejamiento, OTA y cierre correctos.")
    }
}
