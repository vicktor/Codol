import AppKit

// The GUI and its helper exchange one bounded JSON line per turn. No shell,
// open port, temporary config, or provider credentials in argv/environment.
final class VoiceSession {
    struct Failure: Error {
        let message: String
        init(_ text: String) { message = text }
    }
    struct Reply: Decodable {
        let ready: Bool?
        let error: String?
        let status: Int?
        let audio: Data?
        let day: String?
    }
    private let child = Process()
    private let input = Pipe(), output = Pipe()
    private let worker = DispatchQueue(label:"xyz.bauber.codol.voice")
    private static let stopped = Failure("Se cerró el servicio de voz. Pulsa Conectar IA para reintentar.")

    static func settings() -> (String,String,String)? {
        let alert = NSAlert()
        alert.messageText = "Habla con Pelusa"
        alert.informativeText = "Elige quién responderá y pega tu clave de API. Solo se usará durante esta sesión. Cada envío de voz requiere tu confirmación y puede consumir crédito."
        let form = NSView(frame:NSRect(x:0,y:0,width:340,height:144))
        let provider = NSPopUpButton(frame:NSRect(x:0,y:106,width:340,height:34))
        provider.addItems(withTitles:["OpenAI","Gemini"])
        provider.setAccessibilityLabel("Proveedor de voz")
        let key = NSSecureTextField(frame:NSRect(x:2,y:65,width:336,height:32))
        key.placeholderString = "Clave de API"
        key.setAccessibilityLabel("Clave de API")
        let personal = NSButton(checkboxWithTitle:"Incluir correo y agenda de Empremta",target:nil,action:nil)
        personal.frame = NSRect(x:0,y:32,width:340,height:26)
        let foot = NSTextField(labelWithString:"Opcional · Solo lectura · Requiere un token personal")
        foot.font = .systemFont(ofSize:12)
        foot.textColor = .secondaryLabelColor
        foot.frame = NSRect(x:2,y:9,width:336,height:18)
        for v in [provider,key,personal,foot] as [NSView] { form.addSubview(v) }
        alert.accessoryView = form
        alert.addButton(withTitle:"Conectar")
        alert.addButton(withTitle:"Cancelar").keyEquivalent = "\u{1b}"
        alert.window.initialFirstResponder = key
        defer { key.stringValue = "" }
        while alert.runModal() == .alertFirstButtonReturn {
            let value = key.stringValue.trimmingCharacters(in:.whitespacesAndNewlines)
            guard !value.isEmpty else {
                alert.informativeText = "Falta la clave de API. Pégala con ⌘V en el campo oculto o pulsa Cancelar para seguir en modo local."
                continue
            }
            var token = ""
            if personal.state == .on {
                let consent = NSAlert()
                consent.messageText = "Empremta de solo lectura"
                consent.informativeText = "Empremta recibirá las fechas y solicitudes de detalle. \(provider.titleOfSelectedItem ?? "El proveedor") podrá recibir hasta cuatro resultados con remitentes, asuntos, extractos u horarios. Cualquier persona cerca del Mac podría oír la respuesta."
                let field = NSSecureTextField(frame:NSRect(x:0,y:0,width:320,height:30))
                field.placeholderString = "Token personal de Empremta (emps_…)"
                field.setAccessibilityLabel("Token personal de Empremta")
                consent.accessoryView = field
                consent.addButton(withTitle:"Activar solo lectura")
                consent.addButton(withTitle:"Volver").keyEquivalent = "\u{1b}"
                consent.window.initialFirstResponder = field
                defer { field.stringValue = "" }
                guard consent.runModal() == .alertFirstButtonReturn else { continue }
                token = field.stringValue.trimmingCharacters(in:.whitespacesAndNewlines)
                guard !token.isEmpty else {
                    alert.informativeText = "Falta el token personal. Desmarca Empremta para hablar solo con Pelusa."
                    continue
                }
            }
            return (provider.indexOfSelectedItem == 1 ? "gemini" : "openai",value,token)
        }
        return nil
    }

    private static var python: URL? {
        let candidates = ["/opt/homebrew/bin/python3", "/usr/local/bin/python3",
                          "/Library/Frameworks/Python.framework/Versions/Current/bin/python3"]
        return candidates.first(where: { FileManager.default.isExecutableFile(atPath:$0) })
            .map { URL(fileURLWithPath:$0) }
    }

    func start(provider:String, key:String, personal:String) throws {
        guard key.utf8.count <= 512, personal.utf8.count <= 128 else {
            throw Failure("Revisa la longitud de la clave de API y del token de Empremta.")
        }
        guard let python = Self.python else {
            throw Failure("Instala Python 3.11 o posterior desde python.org o Homebrew.")
        }
        guard let script = Bundle.main.url(forResource:"session",withExtension:"py",subdirectory:"voice") else {
            throw Failure("Falta el servicio de voz. Vuelve a compilar con Abrir.command.")
        }
        child.executableURL = python
        child.arguments = ["-IB", script.path, "--gui"]
        child.environment = ["PATH":"/usr/bin:/bin", "LANG":"en_US.UTF-8"]
        child.currentDirectoryURL = script.deletingLastPathComponent()
        child.standardInput = input
        child.standardOutput = output
        child.standardError = FileHandle.nullDevice
        // A helper that dies during startup must not take down the app.
        _ = fcntl(input.fileHandleForWriting.fileDescriptor,F_SETNOSIGPIPE,1)
        do {
            try child.run()
            let reply = try exchange(["provider":provider,"key":key,"personal":personal],timeout:8)
            guard reply.ready == true else {
                throw Failure(reply.error ?? "Revisa la clave y el proveedor seleccionado.")
            }
        } catch {
            stop()
            if let error = error as? Failure, error.message != Self.stopped.message { throw error }
            throw Failure("Comprueba que Python 3.11 o posterior esté instalado y que la app incluya el servicio de voz.")
        }
    }

    private func exchange(_ payload:[String:Any],timeout:TimeInterval) throws -> Reply {
        var message = try JSONSerialization.data(withJSONObject:payload,options:.withoutEscapingSlashes)
        message.append(10)
        if payload["key"] != nil && message.count > 4096 { throw Failure("Revisa la clave de API.") }
        guard child.isRunning else { throw Self.stopped }
        try input.fileHandleForWriting.write(contentsOf:message)
        message.resetBytes(in:0..<message.count)
        let stream = output.fileHandleForReading
        var fd = pollfd(fd:stream.fileDescriptor,events:Int16(POLLIN),revents:0)
        let deadline = ProcessInfo.processInfo.systemUptime + timeout
        var line = Data()
        while line.count < 900_000 {
            let remaining = deadline - ProcessInfo.processInfo.systemUptime
            guard remaining > 0 else { throw Self.stopped }
            let rc = poll(&fd,1,Int32(remaining*1000))
            if rc < 0 && errno == EINTR { continue }
            guard rc > 0 else { throw Self.stopped }
            let chunk = stream.availableData
            guard !chunk.isEmpty else { throw Self.stopped }
            line.append(chunk)
            if line.last == 10 { return try JSONDecoder().decode(Reply.self,from:line) }
        }
        throw Self.stopped
    }

    func send(_ pcm:Data,summary:Bool,completion:@escaping (Reply?) -> Void) {
        worker.async { [self] in
            let payload:[String:Any] = summary ? ["summary":true] : ["voice":pcm.base64EncodedString()]
            let result = try? exchange(payload,timeout:65)
            DispatchQueue.main.async { completion(result) }
        }
    }

    func stop() {
        if child.isRunning { child.terminate() }
        try? input.fileHandleForWriting.close()
    }

    // Exercise both real packaged helpers. Invalid audio and a forbidden
    // summary can never reach a provider or the microphone.
    static func verify() throws {
        for name in ["openai","gemini"] {
            let session = VoiceSession()
            defer { session.stop() }
            try session.start(provider:name,key:"mock-provider-key",personal:"")
            let summary = try session.exchange(["summary":true],timeout:3)
            let audio = try session.exchange(["voice":"AA=="],timeout:3)
            precondition(summary.status == 403 && audio.status == 400)
        }
        let invalid = VoiceSession()
        do {
            try invalid.start(provider:"openai",key:"",personal:"")
            preconditionFailure("An empty API key was accepted.")
        } catch is Failure {}
        print("IA · OpenAI y Gemini preparados localmente. Clave vacía, audio inválido y resumen sin permiso rechazados.")
    }
}
