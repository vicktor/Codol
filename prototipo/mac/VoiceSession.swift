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
        let gesture: String?
    }
    private let child = Process()
    private let input = Pipe(), output = Pipe()
    private let worker = DispatchQueue(label:"xyz.bauber.codol.voice")
    private static let stopped = Failure("Se cerró el servicio de voz. Pulsa Conectar IA para reintentar.")

    private var local: OnDeviceVoice?
    var onDevice: Bool { local != nil }

    static func onThisMac(voiceID:String,personality:String) -> VoiceSession {
        let service = VoiceSession()
        service.local = OnDeviceVoice(voiceID:voiceID,personality:personality)
        return service
    }

    private static var python: URL? {
        let candidates = ["/opt/homebrew/bin/python3", "/usr/local/bin/python3",
                          "/Library/Frameworks/Python.framework/Versions/Current/bin/python3"]
        return candidates.first(where: { FileManager.default.isExecutableFile(atPath:$0) })
            .map { URL(fileURLWithPath:$0) }
    }

    func start(provider:String, key:String, personal:String, voiceID:String? = nil, personality:String? = nil) throws {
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
            var settings = ["provider":provider,"key":key,"personal":personal]
            settings["voice"] = voiceID
            settings["personality"] = personality
            let reply = try exchange(settings,timeout:8)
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

    func send(_ pcm:Data,summary:Bool,dialogue:UUID? = nil,greeting:Bool = false,
              completion:@escaping (Reply?) -> Void) {
        if let local {
            let receive: (Data?,String?,String?) -> Void = { audio,error,gesture in
                completion(Reply(ready:nil,error:error,status:audio == nil ? 502 : 200,audio:audio,day:nil,gesture:gesture))
            }
            if greeting { local.greet(completion:receive) }
            else if !summary { local.send(pcm,dialogue:dialogue,completion:receive) }
            else { completion(nil) }
            return
        }
        worker.async { [self] in
            var payload:[String:Any]
            if greeting { payload = ["greeting":true] }
            else if summary { payload = ["summary":true] }
            else {
                payload = ["voice":pcm.base64EncodedString()]
                if let dialogue { payload["dialogue"] = dialogue.uuidString }
            }
            let result = try? exchange(payload,timeout:65)
            DispatchQueue.main.async { completion(result) }
        }
    }

    func resetDialogue() {
        if let local { local.reset(); return }
        worker.async { [self] in
            // Serialize reset before the next request. A new UUID is an
            // independent second barrier against cross-dialogue context.
            if (try? exchange(["reset":true],timeout:3))?.status != 200 { stop() }
        }
    }

    static func reason(_ result: Reply, provider:String) -> (String,String) {
        switch result.error {
        case "auth": return ("Clave rechazada","Comprueba la clave de API de \(provider). Pulsa Desconectar IA para cambiarla.")
        case "model": return ("Modelo no disponible","Comprueba que tu proyecto de \(provider) tenga acceso al modelo de voz.")
        case "billing": return ("Sin crédito de API","Revisa la facturación de la API de \(provider) y el saldo del proyecto.")
        case "quota": return ("Límite de uso","Espera un minuto y revisa la cuota de la API de \(provider).")
        case "network": return ("Sin conexión","No se pudo llegar a \(provider). Revisa Internet o la configuración de red.")
        case "certificate": return ("Certificado no válido","Revisa la fecha del Mac y los certificados de Python. No se pudo establecer una conexión segura.")
        case "request": return ("Solicitud rechazada","\(provider) no admite esta configuración de audio. Prueba otra voz o revisa el modelo.")
        case "timeout": return ("Tiempo agotado","\(provider) ha tardado demasiado en responder. Prueba otra vez.")
        case "audio": return ("Respuesta sin voz","\(provider) no devolvió un audio que se pueda reproducir.")
        case "echo": return ("Eco descartado","La respuesta coincidía con tu grabación. He descartado el audio.")
        default:
            switch result.status {
            case 400,413: return ("Grabación no válida","Haz una pregunta de entre uno y ocho segundos.")
            case 403: return ("Acceso no disponible","Conecta Empremta en modo manual para consultar la agenda y el correo.")
            case 429,503: return ("Servicio ocupado","Espera un minuto y revisa la cuota de la API antes de repetir.")
            case 504: return ("Tiempo agotado","Comprueba tu conexión e inténtalo otra vez.")
            default: return ("Sin respuesta de IA","\(provider) no ha podido responder. Prueba otra vez o cambia de proveedor.")
            }
        }
    }

    func stop() {
        if let local { local.stop(); return }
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
            let reset = try session.exchange(["reset":true],timeout:3)
            precondition(reset.status == 200)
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
