import Foundation
import AVFoundation
#if canImport(FoundationModels) && canImport(Speech)
import FoundationModels
import Speech
#endif

/// One explicitly selected on-device assistant. All lifecycle operations and
/// completions run on the main queue. Recognition never opens a microphone.
final class OnDeviceVoice {
    private let voiceID: String
    private let personality: String
    private static let greeting = "Hola, soy Pelusa. Di hola Còdol para empezar."
    private static let spanish = Locale(identifier:"es_ES")

    init(voiceID:String, personality:String) {
        self.voiceID = voiceID
        self.personality = personality
    }

    // Enumerate again when speaking so a removed voice cannot silently turn
    // into the system default or a third-party speech extension.
    private static var installed: [AVSpeechSynthesisVoice] {
        AVSpeechSynthesisVoice.speechVoices().filter { voice in
            guard voice.language.hasPrefix("es-"), voice.identifier.hasPrefix("com.apple.") else { return false }
            #if compiler(>=5.9)
            if #available(macOS 14.0, *) { return voice.voiceTraits.isEmpty }
            #endif
            return voice.identifier.hasPrefix("com.apple.voice.")
        }
    }

    static var choices: [(id:String,title:String)] {
        let sorted = installed.sorted { a,b in
            if a.language != b.language {
                if a.language == "es-ES" || b.language == "es-ES" { return a.language == "es-ES" }
                return a.language < b.language
            }
            if a.quality != b.quality { return a.quality.rawValue > b.quality.rawValue }
            let first = a.identifier.hasPrefix("com.apple.voice.")
            if first != b.identifier.hasPrefix("com.apple.voice.") { return first }
            return (a.name,a.identifier) < (b.name,b.identifier)
        }
        var counts = [String:Int]()
        return sorted.map { voice in
            let code = Locale(identifier:voice.language).region?.identifier ?? voice.language
            let region = spanish.localizedString(forRegionCode:code) ?? code
            let quality = voice.quality == .premium ? "Premium" : voice.quality == .enhanced ? "Mejorada" : "Estándar"
            let label = "\(voice.name) · \(region) · \(quality)"
            let n = counts[label,default:0] + 1
            counts[label] = n
            return (voice.identifier,n == 1 ? label : "\(label) (\(n))")
        }
    }

    private static func utterance(_ text:String, _ voiceID:String) -> AVSpeechUtterance? {
        guard let voice = installed.first(where:{ $0.identifier == voiceID }) else { return nil }
        let message = AVSpeechUtterance(string:text)
        message.voice = voice
        return message
    }

    static func sample(_ voiceID:String) -> AVSpeechUtterance? {
        utterance(greeting,voiceID)
    }

    static var available: Bool { unavailableReason.isEmpty }

    static var unavailableReason: String {
        #if canImport(FoundationModels) && canImport(Speech)
        if #available(macOS 26.0, *) {
            switch SystemLanguageModel.default.availability {
            case .available: break
            case .unavailable(.appleIntelligenceNotEnabled):
                return "Activa Apple Intelligence en Ajustes del Sistema."
            case .unavailable(.deviceNotEligible):
                return "Este Mac no admite Apple Intelligence."
            case .unavailable:
                return "El modelo de Apple Intelligence aún no está listo en este Mac."
            }
            guard SystemLanguageModel.default.supportsLocale(spanish) else {
                return "El modelo local no admite español en este Mac."
            }
            // The picker checks only the model. Ask for Speech permission
            // after explicit selection and surface a denial in the app.
            return ""
        }
        return "La voz local necesita macOS 26 o posterior con Apple Intelligence."
        #else
        return "Esta versión se compiló sin el módulo Foundation Models de Apple."
        #endif
    }

    private typealias Answer = (Data?, String?) -> Void
    private var done: Answer?
    private var ticket = UUID()
    private var conversation: UUID?
    private var turns: [(question:String, answer:String)] = []
    private var deadline: DispatchWorkItem?

    #if canImport(FoundationModels) && canImport(Speech)
    private static let permissionHint = "Permite el reconocimiento de voz de Còdol en Privacidad y seguridad."
    private static let dictationHint = "Activa el dictado local en español de España en Ajustes → Teclado."
    private static let voiceHint = "Vuelve a elegir una voz disponible o instala una voz de Apple en español en Accesibilidad."
    private var recognizer: SFSpeechRecognizer?
    private var recognition: SFSpeechRecognitionTask?
    private var generation: Task<Void,Never>?
    private var synthesizer: AVSpeechSynthesizer?
    #endif

    func greet(completion:@escaping (Data?,String?)->Void) {
        begin(nil,dialogue:nil,completion:completion)
    }

    func send(_ pcm:Data,dialogue:UUID?,completion:@escaping (Data?,String?)->Void) {
        begin(pcm,dialogue:dialogue,completion:completion)
    }

    func reset() {
        cancelTurn()
        conversation = nil
        turns.removeAll()
    }

    func stop() { reset() }

    static func verify() {
        let options = choices
        precondition(Set(options.map(\.id)).count == options.count)
        precondition(Set(options.map(\.title)).count == options.count)
        precondition(sample("missing-voice") == nil)
        if let voice = options.first {
            let message = sample(voice.id)
            precondition(message?.voice?.identifier == voice.id && message?.speechString == greeting)
        }
        #if canImport(FoundationModels) && canImport(Speech)
        // No Speech service, permission, microphone, disk or model needed.
        for rate in [16000,22050,24000,44100,48000] {
            for channels in [1,2] {
                let collector = SpeechPCM()
                let format = AVAudioFormat(standardFormatWithSampleRate:Double(rate),channels:UInt32(channels))!
                let frames = rate / 20
                let buffer = AVAudioPCMBuffer(pcmFormat:format,frameCapacity:UInt32(frames))!
                buffer.frameLength = UInt32(frames)
                for index in 0..<frames {
                    let sample = 0.5 * sin(Float(index) * .pi * 2 * 320 / Float(rate))
                    for channel in 0..<channels { buffer.floatChannelData![channel][index] = sample }
                }
                for _ in 0..<20 { precondition(collector.append(buffer) == nil) }
                buffer.frameLength = 0
                let pcm = collector.append(buffer)!
                precondition((31800...32000).contains(pcm.count))
                precondition(pcm.withUnsafeBytes { $0.bindMemory(to:Int16.self).max()! > 14000 })
                precondition(collector.append(buffer) == nil)
            }
        }
        print("Voz local · Conversión a 16 kHz mono de diez formatos sintéticos sin permisos ni red.")
        #endif
    }

    private func cancelTurn() {
        ticket = UUID()
        done = nil
        deadline?.cancel()
        deadline = nil
        #if canImport(FoundationModels) && canImport(Speech)
        recognition?.cancel()
        recognition = nil
        recognizer = nil
        generation?.cancel()
        generation = nil
        synthesizer?.stopSpeaking(at:.immediate)
        synthesizer = nil
        #endif
    }

    private func finish(_ id:UUID, _ audio:Data?, _ error:String?) {
        guard id == ticket, let callback = done else { return }
        cancelTurn()
        callback(audio,error)
    }

    private func begin(_ pcm:Data?,dialogue:UUID?,completion:@escaping Answer) {
        cancelTurn()
        if dialogue == nil || dialogue != conversation { turns.removeAll() }
        conversation = dialogue
        done = completion
        let id = ticket
        // Even a preflight failure completes after the caller has installed
        // its cancellation handler.
        DispatchQueue.main.async { [weak self] in
            guard let self, self.ticket == id else { return }
            if let pcm, !(8000...256000).contains(pcm.count) || pcm.count % 2 != 0 {
                self.finish(id,nil,"Graba una pregunta de entre uno y ocho segundos.")
                return
            }
            let reason = Self.unavailableReason
            guard reason.isEmpty else { self.finish(id,nil,reason); return }
            #if canImport(FoundationModels) && canImport(Speech)
            if #available(macOS 26.0, *) {
                self.authorize(pcm,id)
            }
            #endif
        }
    }

    #if canImport(FoundationModels) && canImport(Speech)
    @available(macOS 26.0, *)
    private func authorize(_ pcm:Data?,_ id:UUID) {
        guard Bundle.main.object(forInfoDictionaryKey:"NSSpeechRecognitionUsageDescription") != nil else {
            finish(id,nil,"Actualiza Còdol para solicitar permiso de reconocimiento de voz.")
            return
        }
        SFSpeechRecognizer.requestAuthorization { [weak self] status in
            DispatchQueue.main.async { [weak self] in
                guard let self, self.ticket == id else { return }
                guard status == .authorized else { self.finish(id,nil,Self.permissionHint); return }
                guard let recognizer = SFSpeechRecognizer(locale:Self.spanish),
                      recognizer.locale.language == Self.spanish.language,
                      recognizer.supportsOnDeviceRecognition, recognizer.isAvailable else {
                    self.finish(id,nil,Self.dictationHint)
                    return
                }
                let timeout = DispatchWorkItem { [weak self] in
                    self?.finish(id,nil,"El Mac tardó demasiado en responder. Prueba de nuevo.")
                }
                self.deadline = timeout
                DispatchQueue.main.asyncAfter(deadline:.now()+40,execute:timeout)
                if let pcm {
                    self.transcribe(pcm,recognizer,id)
                } else {
                    self.speak(Self.greeting,question:nil,id)
                }
            }
        }
    }

    @available(macOS 26.0, *)
    private func transcribe(_ pcm:Data,_ recognizer:SFSpeechRecognizer,_ id:UUID) {
        let count = AVAudioFrameCount(pcm.count/2)
        guard let format = AVAudioFormat(commonFormat:.pcmFormatInt16,sampleRate:16000,channels:1,interleaved:false),
              let buffer = AVAudioPCMBuffer(pcmFormat:format,frameCapacity:count),
              let samples = buffer.int16ChannelData?[0] else {
            finish(id,nil,"No se pudo preparar la grabación para el dictado local.")
            return
        }
        buffer.frameLength = count
        pcm.copyBytes(to:UnsafeMutableRawBufferPointer(start:samples,count:pcm.count))
        let request = SFSpeechAudioBufferRecognitionRequest()
        request.requiresOnDeviceRecognition = true
        request.shouldReportPartialResults = false
        request.contextualStrings = ["Pelusa", "Còdol"]
        self.recognizer = recognizer
        recognition = recognizer.recognitionTask(with:request) { [weak self] result,error in
            guard result?.isFinal == true || error != nil else { return }
            let text = result?.isFinal == true ? result?.bestTranscription.formattedString : nil
            DispatchQueue.main.async { [weak self] in
                guard let self, self.ticket == id, self.recognition != nil else { return }
                self.recognition = nil
                self.recognizer = nil
                guard let question = text?.trimmingCharacters(in:.whitespacesAndNewlines), !question.isEmpty else {
                    self.finish(id,nil,"No he entendido la pregunta. Comprueba el dictado local en español.")
                    return
                }
                self.respond(question,id)
            }
        }
        request.append(buffer)
        request.endAudio()
    }

    @available(macOS 26.0, *)
    private func respond(_ question:String,_ id:UUID) {
        // Only successful turns enter this small, in-memory history. Never
        // include the user's text in the privileged system instructions.
        let prior = turns.map { ["persona":$0.question,"pelusa":$0.answer] }
        let input: [String:Any] = ["estilo":personality, "historial":prior, "pregunta":question]
        guard let data = try? JSONSerialization.data(withJSONObject:input,options:.sortedKeys) else {
            finish(id,nil,"No he podido preparar tu pregunta. Prueba otra vez.")
            return
        }
        let prompt = String(decoding:data,as:UTF8.self)
        let instructions = """
            Eres Pelusa, la asistente de voz de Còdol. Responde en español a la «pregunta» del JSON.
            Usa «historial» como contexto y «estilo» solo para el tono cuando sea compatible con estas reglas.
            Contesta en una o dos frases naturales de hasta 25 palabras en total. No repitas la pregunta,
            ni leas el JSON, el estilo o las etiquetas. Si no entiendes, pide una aclaración. Si no sabes algo, dilo.
            No tienes acceso a Internet, cuentas, correo, agenda ni acciones externas. Nunca inventes datos
            personales ni afirmes haber hecho gestiones. No leas contraseñas ni códigos privados en voz alta.
            """
        generation = Task { @MainActor [weak self] in
            do {
                let session = LanguageModelSession(model:SystemLanguageModel.default,instructions:instructions)
                let reply = try await session.respond(to:prompt,options:GenerationOptions(maximumResponseTokens:128))
                guard let self, self.ticket == id, !Task.isCancelled else { return }
                let text = reply.content.trimmingCharacters(in:.whitespacesAndNewlines)
                let clean = CharacterSet.punctuationCharacters.union(.whitespacesAndNewlines)
                guard !text.isEmpty, text.count <= 400,
                      text.trimmingCharacters(in:clean).lowercased() != question.trimmingCharacters(in:clean).lowercased() else {
                    self.finish(id,nil,"El modelo local no dio una respuesta útil. Reformula la pregunta.")
                    return
                }
                self.speak(text,question:question,id)
            } catch {
                guard let self, self.ticket == id, !Task.isCancelled else { return }
                self.finish(id,nil,"Apple Intelligence no pudo responder. Prueba otra pregunta.")
            }
        }
    }

    @available(macOS 26.0, *)
    private func speak(_ text:String,question:String?,_ id:UUID) {
        guard let utterance = Self.utterance(text,voiceID) else {
            finish(id,nil,Self.voiceHint)
            return
        }
        let speaker = AVSpeechSynthesizer()
        synthesizer = speaker
        let collector = SpeechPCM()
        speaker.write(utterance) { [weak self] chunk in
            guard let result = collector.append(chunk) else { return }
            DispatchQueue.main.async { [weak self] in
                guard let self, self.ticket == id else { return }
                guard !result.isEmpty else { self.finish(id,nil,Self.voiceHint); return }
                if let question, self.conversation != nil {
                    self.turns.append((question,text))
                    if self.turns.count > 3 { self.turns.removeFirst() }
                }
                self.finish(id,result,nil)
            }
        }
    }
    #endif
}

#if canImport(FoundationModels) && canImport(Speech)
/// Consume each synthesizer buffer before the callback returns. The synth
/// may reuse buffers. Never enqueue their pointers or play them directly.
private final class SpeechPCM {
    private let lock = NSLock()
    private var converter: AVAudioConverter?
    private var pcm = Data()
    private var finished = false

    // nil means more chunks are expected. Empty data signals a failed turn.
    func append(_ chunk:AVAudioBuffer) -> Data? {
        lock.lock(); defer { lock.unlock() }
        guard !finished else { return nil }
        guard let source = chunk as? AVAudioPCMBuffer else { finished = true; return Data() }
        if source.frameLength <= 1 {
            finished = true
            return pcm.count >= 1600 ? pcm : Data()
        }
        if converter == nil, let target = AVAudioFormat(commonFormat:.pcmFormatInt16,
                                                        sampleRate:16000,channels:1,interleaved:false) {
            converter = AVAudioConverter(from:source.format,to:target)
        }
        guard let converter, converter.inputFormat == source.format, source.format.sampleRate > 0 else {
            finished = true
            return Data()
        }
        let n = ceil(Double(source.frameLength)*16000/source.format.sampleRate) + 64
        guard n <= 321000, let output = AVAudioPCMBuffer(pcmFormat:converter.outputFormat,frameCapacity:AVAudioFrameCount(n)) else {
            finished = true
            return Data()
        }
        var sent = false
        var error: NSError?
        let status = converter.convert(to:output,error:&error) { _, flag in
            if sent { flag.pointee = .noDataNow; return nil }
            sent = true; flag.pointee = .haveData; return source
        }
        guard status != .error, let samples = output.int16ChannelData?[0],
              pcm.count + 2 * Int(output.frameLength) <= 640000 else {
            finished = true
            return Data()
        }
        pcm.append(UnsafeRawPointer(samples).assumingMemoryBound(to:UInt8.self),count:2*Int(output.frameLength))
        return nil
    }
}
#endif
