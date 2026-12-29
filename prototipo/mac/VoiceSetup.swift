import AppKit
import AVFoundation

// The catalogue travels with the helper. Selecting a voice never needs a
// provider request. Samples are explicit and use the same fixed greeting.
private struct VoiceCatalogue: Decodable {
    let openai, gemini: [String]
    let personality: String

    static func load() -> Self? {
        guard let url = Bundle.main.url(forResource:"voices",withExtension:"json",subdirectory:"voice"),
              let data = try? Data(contentsOf:url),
              let result = try? JSONDecoder().decode(Self.self,from:data),
              !result.openai.isEmpty, !result.gemini.isEmpty, !result.personality.isEmpty else { return nil }
        return result
    }

    var presets: [(String,String)] {
        [("Pelusa",personality),
         ("Serena","Habla de tú, con calma y frases sencillas. Escucha sin juzgar. Si hay un problema, reconoce la dificultad y propón un primer paso pequeño. Da tiempo para pensar y evita las preguntas de compromiso."),
         ("Chispeante","Habla de tú, con energía y un punto travieso. Usa comparaciones cotidianas y, cuando encaje, un chiste muy corto. Celebra las buenas noticias con entusiasmo. Si el tema es serio, deja las bromas y responde con cuidado."),
         ("Directa","Habla de tú. Empieza por la respuesta, el dato o la acción más útil. Usa palabras sencillas y cifras concretas cuando las conozcas. Evita preámbulos, elogios y despedidas de rutina.")]
    }
}

private final class VoiceFormView: NSView {
    override var isFlipped: Bool { true }
}

final class VoiceSetup: NSObject, NSTextViewDelegate, AVSpeechSynthesizerDelegate, AVAudioPlayerDelegate {
    struct Selection {
        let provider, key, personal, voiceID, personality: String
        let automatic: Bool
    }
    private struct Draft {
        var voice: String
        var style: String
        var save: Bool
    }
    private static let providers = ["openai","gemini","local"]
    private static let prefix = "pelusa.profile."
    private let catalogue: VoiceCatalogue
    private let sheet = NSPanel(contentRect:NSRect(x:0,y:0,width:604,height:612),styleMask:[.titled],
                                backing:.buffered,defer:false)
    private let form = VoiceFormView()
    private let provider = NSPopUpButton()
    private let voice = NSPopUpButton()
    private let preset = NSPopUpButton()
    private let key = NSSecureTextField()
    private let personal = NSButton(checkboxWithTitle:"Empremta de solo lectura",target:nil,action:nil)
    private let save = NSButton(checkboxWithTitle:"Guardar voz y personalidad en este Mac",target:nil,action:nil)
    private let editor = NSTextView()
    private let sample = NSButton()
    private let automatic = NSButton()
    private let manual = NSButton()
    private let detail = NSTextField(wrappingLabelWithString:"")
    private let note = NSTextField(wrappingLabelWithString:"")
    private let counter = NSTextField(labelWithString:"")
    private var drafts = [String:Draft]()
    private var source = ""
    private var selectedID: String { voice.selectedItem?.representedObject as? String ?? "" }
    private var isLocal: Bool { source == "local" }
    private var serviceName: String { provider.titleOfSelectedItem ?? "" }
    private var apiKey: String { isLocal ? "" : key.stringValue.trimmingCharacters(in:.whitespacesAndNewlines) }
    private var style: String { editor.string.trimmingCharacters(in:.whitespacesAndNewlines) }
    private var result: Selection?
    private var sampleID: UUID?
    private var synth: AVSpeechSynthesizer?
    private var player: AVAudioPlayer?
    private var service: VoiceSession?

    static func make() -> VoiceSetup? { VoiceCatalogue.load().map(VoiceSetup.init) }

    private init(_ list:VoiceCatalogue) {
        catalogue = list
        super.init()
    }

    func show(in window:NSWindow,completion:@escaping (Selection?)->Void) {
        sheet.title = "Habla con Pelusa"
        sheet.isReleasedWhenClosed = false
        sheet.appearance = window.appearance
        sheet.contentView = form
        func put(_ v:NSView,_ x:Int,_ y:Int,_ w:Int,_ h:Int) {
            v.frame = NSRect(x:x,y:y,width:w,height:h)
            form.addSubview(v)
        }
        func title(_ text:String,_ x:Int,_ y:Int,_ w:Int,_ size:CGFloat = 13) {
            let item = NSTextField(labelWithString:text)
            item.font = .systemFont(ofSize:size,weight:.semibold)
            put(item,x,y,w,Int(size)+10)
        }
        func button(_ control:NSButton,_ text:String,_ action:Selector,_ x:Int,_ y:Int,_ width:Int) {
            control.title = text
            control.bezelStyle = .rounded
            control.target = self
            control.action = action
            put(control,x,y,width,34)
        }
        title("Voz y personalidad de Pelusa",26,17,550,21)
        title("Proveedor",26,62,254)
        title("Voz",300,62,270)
        provider.setAccessibilityLabel("Proveedor de voz")
        provider.addItems(withTitles:["OpenAI","Gemini","En este Mac · Apple Intelligence"])
        provider.autoenablesItems = false
        provider.item(at:2)?.isEnabled = OnDeviceVoice.available
        if !OnDeviceVoice.available { provider.item(at:2)?.toolTip = OnDeviceVoice.unavailableReason }
        provider.target = self
        provider.action = #selector(changeProvider)
        put(provider,22,82,263,32)
        voice.setAccessibilityLabel("Voz de Pelusa")
        voice.target = self
        voice.action = #selector(changeVoice)
        put(voice,296,82,286,32)
        key.setAccessibilityLabel("Clave de API")
        key.bezelStyle = .roundedBezel
        put(key,26,124,259,27)
        personal.target = self
        personal.action = #selector(privacyChanged)
        put(personal,26,159,265,24)
        button(sample,"Probar voz",#selector(playSample),294,120,143)
        let hint = NSTextField(wrappingLabelWithString:"")
        hint.textColor = .secondaryLabelColor
        hint.font = .systemFont(ofSize:12)
        hint.stringValue = "Saludo de prueba sin micrófono"
        put(hint,442,119,135,39)
        detail.font = .systemFont(ofSize:12)
        detail.textColor = .secondaryLabelColor
        put(detail,299,158,279,45)

        title("Personalidad",26,214,124,15)
        preset.setAccessibilityLabel("Estilo de Pelusa")
        preset.addItems(withTitles:catalogue.presets.map { $0.0 } + ["Personalizada"])
        preset.target = self
        preset.action = #selector(selectPreset)
        put(preset,154,207,197,32)
        counter.font = .monospacedDigitSystemFont(ofSize:11,weight:.regular)
        counter.alignment = .right
        put(counter,364,214,212,19)
        let scroll = NSScrollView()
        put(scroll,26,246,551,136)
        scroll.borderType = .bezelBorder
        scroll.hasVerticalScroller = true
        editor.frame = NSRect(origin:.zero,size:scroll.contentSize)
        editor.textContainerInset = NSSize(width:8,height:8)
        editor.isRichText = false
        editor.importsGraphics = false
        editor.isAutomaticSpellingCorrectionEnabled = false
        editor.isAutomaticTextReplacementEnabled = false
        editor.isAutomaticQuoteSubstitutionEnabled = false
        editor.isContinuousSpellCheckingEnabled = false
        editor.isHorizontallyResizable = false
        editor.isVerticallyResizable = true
        editor.autoresizingMask = [.width]
        editor.textContainer?.widthTracksTextView = true
        editor.font = .systemFont(ofSize:14)
        editor.setAccessibilityLabel("Personalidad de Pelusa")
        editor.delegate = self
        scroll.documentView = editor
        put(save,26,394,354,25)
        button(NSButton(),"Restaurar Pelusa",#selector(resetPreset),403,390,180)
        note.font = .systemFont(ofSize:13)
        put(note,26,435,551,88)
        let line = NSBox()
        line.boxType = .separator
        put(line,26,535,551,2)
        let cancelButton = NSButton()
        button(cancelButton,"Cancelar",#selector(cancel),20,555,108)
        cancelButton.keyEquivalent = "\u{1b}"
        button(manual,"Modo manual",#selector(startManual),238,555,149)
        button(automatic,"Iniciar manos libres",#selector(startAuto),389,555,194)
        automatic.bezelColor = .systemTeal
        if let previous = UserDefaults.standard.string(forKey:Self.prefix+"last"),
           let index = Self.providers.firstIndex(of:previous), provider.item(at:index)?.isEnabled == true {
            provider.selectItem(at:index)
        }
        changeProvider()
        sheet.initialFirstResponder = isLocal ? voice : key
        window.beginSheet(sheet) { [self] _ in
            let selection = result
            result = nil
            completion(selection)
        }
    }

    @objc private func changeProvider() {
        let name = Self.providers[provider.indexOfSelectedItem]
        guard source != name else { return }
        if !source.isEmpty {
            drafts[source] = Draft(voice:selectedID,style:editor.string,save:save.state == .on)
        }
        stopSample()
        source = name
        key.stringValue = ""
        key.isEnabled = !isLocal
        key.placeholderString = isLocal ? "Sin clave de API" : "Clave de API de " + serviceName
        personal.state = .off
        personal.isEnabled = !isLocal
        let choices: [(id:String,title:String)]
        if isLocal { choices = OnDeviceVoice.choices }
        else { choices = (name == "openai" ? catalogue.openai : catalogue.gemini).map { ($0,$0.capitalized) } }
        voice.removeAllItems()
        for item in choices {
            voice.addItem(withTitle:item.title)
            voice.lastItem?.representedObject = item.id
        }
        let cached = UserDefaults.standard.dictionary(forKey:Self.prefix+name) as? [String:String]
        let draft = drafts[name] ?? Draft(voice:cached?["voice"] ?? "",
            style:cached?["style"] ?? catalogue.personality,save:cached != nil)
        if let index = choices.firstIndex(where:{ $0.id == draft.voice }) { voice.selectItem(at:index) }
        save.state = draft.save ? .on : .off
        editor.string = draft.style
        syncPreset()
        changeVoice()
        if sheet.isVisible { sheet.makeFirstResponder(isLocal ? voice : key) }
    }

    @objc private func changeVoice() {
        stopSample()
        sample.isEnabled = !selectedID.isEmpty
        detail.stringValue = isLocal ? "Voz instalada en el Mac. La prueba se reproduce en este dispositivo." :
            "La prueba usa la API de " + serviceName + " y puede consumir crédito."
        privacyChanged()
    }

    @objc private func privacyChanged() {
        let enabled = !selectedID.isEmpty
        automatic.isEnabled = enabled && personal.state == .off
        manual.isEnabled = enabled
        note.textColor = .secondaryLabelColor
        if !enabled { problem("Instala una voz en español desde Accesibilidad en Ajustes del Sistema."); return }
        if personal.state == .on {
            note.stringValue = "Empremta requiere el modo manual. Confirmarás cada envío de voz. " + serviceName +
                " recibirá también la personalidad. Después se pedirá tu token de solo lectura."
            return
        }
        let privacy = isLocal ? "Dictado y respuestas en este Mac. Necesitarás los permisos de voz y micrófono." :
            "El saludo y las preguntas pueden consumir crédito. " + serviceName +
            " recibirá automáticamente la voz, el estilo y hasta tres turnos anteriores. Evita incluir datos privados."
        note.stringValue = privacy + "\nTras el saludo, di «Hola Còdol» y espera a «Te escucho». Tras 15 s de silencio se olvida el diálogo y vuelve a esperar la frase. Pulsa Parar para salir."
    }

    func textDidChange(_ notification: Notification) { syncPreset() }
    private func syncPreset() {
        let index = catalogue.presets.firstIndex(where:{ $0.1 == editor.string }) ?? catalogue.presets.count
        preset.selectItem(at:index)
        counter.stringValue = "\(style.utf8.count) / 900 bytes"
        counter.textColor = (1...900).contains(style.utf8.count) ? .secondaryLabelColor : .systemOrange
    }
    @objc private func selectPreset() {
        let index = preset.indexOfSelectedItem
        if catalogue.presets.indices.contains(index) {
            editor.string = catalogue.presets[index].1
            editor.scrollToBeginningOfDocument(nil)
            syncPreset()
        }
        sheet.makeFirstResponder(editor)
    }
    @objc private func resetPreset() {
        preset.selectItem(at:0)
        selectPreset()
    }
    private func problem(_ hint:String) {
        note.textColor = .systemOrange
        note.stringValue = hint
    }
    static func validStyle(_ text:String, secrets:[String]) -> Bool {
        guard (1...900).contains(text.utf8.count),
              !text.unicodeScalars.contains(where:{ $0.value != 10 && CharacterSet.controlCharacters.contains($0) }),
              !secrets.contains(where:{ !$0.isEmpty && text.contains($0) }) else { return false }
        let token = #"(?i)\b(?:sk-|aiza|aq\.|emps?_|bearer\s+)[a-z0-9._~-]+"#
        return text.range(of:token,options:.regularExpression) == nil
    }
    private func checkKey() -> Bool {
        guard !isLocal else { return true }
        guard !apiKey.isEmpty && apiKey.utf8.count <= 512 else {
            problem("Introduce tu clave de API de " + serviceName + " en el campo oculto.")
            sheet.makeFirstResponder(key)
            return false
        }
        return true
    }

    @objc private func startManual() { start(false) }
    @objc private func startAuto() { start(true) }

    private func start(_ handsFree:Bool) {
        stopSample()
        guard !selectedID.isEmpty, checkKey() else { return }
        var token = ""
        if personal.state == .on {
            guard !handsFree && !isLocal else { return }
            let consent = NSAlert()
            consent.messageText = "Empremta de solo lectura"
            consent.informativeText = "Empremta recibirá las fechas y solicitudes de detalle. " + serviceName +
                " podrá recibir hasta cuatro resultados con remitentes, asuntos, extractos u horarios. Cualquier persona cerca del Mac podría oír la respuesta."
            let field = NSSecureTextField(frame:NSRect(x:0,y:0,width:320,height:30))
            field.placeholderString = "Token personal de Empremta (emps_…)"
            field.setAccessibilityLabel("Token personal de Empremta")
            consent.accessoryView = field
            consent.addButton(withTitle:"Activar solo lectura")
            consent.addButton(withTitle:"Volver").keyEquivalent = "\u{1b}"
            consent.window.initialFirstResponder = field
            defer { field.stringValue = "" }
            guard consent.runModal() == .alertFirstButtonReturn else { return }
            token = field.stringValue.trimmingCharacters(in:.whitespacesAndNewlines)
            guard !token.isEmpty else { problem("Falta el token personal de Empremta."); return }
        }
        guard Self.validStyle(style,secrets:[apiKey,token]) else {
            problem("Escribe una personalidad de hasta 900 bytes, sin claves, tokens ni caracteres de control.")
            sheet.makeFirstResponder(editor)
            return
        }
        let defaults = UserDefaults.standard
        if save.state == .on {
            defaults.set(["voice":selectedID,"style":style],forKey:Self.prefix+source)
            defaults.set(source,forKey:Self.prefix+"last")
        } else {
            defaults.removeObject(forKey:Self.prefix+source)
            if defaults.string(forKey:Self.prefix+"last") == source { defaults.removeObject(forKey:Self.prefix+"last") }
        }
        result = Selection(provider:source,key:apiKey,personal:token,voiceID:selectedID,
                           personality:style,automatic:handsFree)
        close()
    }
    @objc func cancel() { result = nil; close() }
    private func close() {
        stopSample()
        key.stringValue = ""
        drafts.removeAll()
        sheet.sheetParent?.endSheet(sheet)
    }

    // One isolated preview at a time. Never use the active dialogue, arbitrary
    // text, microphone, personal token or history for a voice comparison.
    private func stopSample() {
        sampleID = nil
        synth?.stopSpeaking(at:.immediate)
        synth = nil
        player?.stop()
        player = nil
        service?.stop()
        service = nil
        sample.title = "Probar voz"
    }

    @objc private func playSample() {
        if sampleID != nil { stopSample(); privacyChanged(); return }
        guard checkKey(), !selectedID.isEmpty else { return }
        privacyChanged()
        let id = UUID()
        sampleID = id
        sample.title = "Detener"
        if isLocal {
            guard let phrase = OnDeviceVoice.sample(selectedID) else {
                stopSample()
                problem("Esta voz ya no está disponible en el Mac.")
                return
            }
            let speaker = AVSpeechSynthesizer()
            speaker.delegate = self
            synth = speaker
            speaker.speak(phrase)
            DispatchQueue.main.asyncAfter(deadline:.now()+12) { [weak self] in
                guard let self, self.sampleID == id else { return }
                self.stopSample()
            }
            return
        }
        let provider = source, voiceID = selectedID, secret = apiKey
        let session = VoiceSession()
        DispatchQueue.global(qos:.userInitiated).async { [self] in
            let startup = Result { try session.start(provider:provider,key:secret,personal:"",voiceID:voiceID) }
            DispatchQueue.main.async { [weak self] in
                guard let self, self.sampleID == id else { session.stop(); return }
                guard case .success = startup else {
                    session.stop()
                    self.stopSample()
                    if case .failure(let error) = startup {
                        self.problem((error as? VoiceSession.Failure)?.message ?? "No se pudo iniciar la muestra.")
                    }
                    return
                }
                self.service = session
                session.send(Data(),summary:false,greeting:true) { [weak self] reply in
                    guard let self, self.sampleID == id else { return }
                    session.stop()
                    self.service = nil
                    guard let reply else { self.stopSample(); self.problem("Se interrumpió la prueba de voz."); return }
                    guard reply.status == 200, let pcm = reply.audio, (2...640000).contains(pcm.count), pcm.count % 2 == 0 else {
                        self.stopSample()
                        let error = VoiceSession.reason(reply,provider:self.serviceName)
                        self.problem(error.0 + ". " + error.1)
                        return
                    }
                    guard let audio = try? AVAudioPlayer(data:wav(pcm),fileTypeHint:AVFileType.wav.rawValue),
                          audio.prepareToPlay() else {
                        self.stopSample()
                        self.problem("Comprueba la salida de audio del Mac.")
                        return
                    }
                    self.player = audio
                    audio.delegate = self
                    if !audio.play() { self.stopSample(); self.problem("No se pudo reproducir el saludo.") }
                }
            }
        }
    }

    func speechSynthesizer(_ synthesizer: AVSpeechSynthesizer, didFinish utterance: AVSpeechUtterance) {
        if synth === synthesizer { stopSample() }
    }
    func audioPlayerDidFinishPlaying(_ audio: AVAudioPlayer, successfully flag: Bool) {
        if player === audio { stopSample() }
    }

    static func verify() throws {
        guard let catalogue = VoiceCatalogue.load() else { throw VoiceSession.Failure("Falta voices.json") }
        precondition(Set(catalogue.openai).count == 10 && Set(catalogue.gemini).count == 30)
        for (_,text) in catalogue.presets { precondition(validStyle(text,secrets:[])) }
        precondition(!validStyle("Prueba con un secreto",secrets:["secreto"]))
        precondition(!validStyle("sk-1234567",secrets:[]))
        precondition(!validStyle(String(repeating:"á",count:451),secrets:[]))
        precondition(validStyle("Soy Pelusa.\nHabla con energía.",secrets:[]))
        print("Pelusa · Catálogo, cuatro estilos, límites y exclusión de claves correctos.")
    }
}
