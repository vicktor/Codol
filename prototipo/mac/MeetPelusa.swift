import AppKit
import AVFoundation

/// Read-only examples. Only a selected, installed system voice can render the
/// written reply. This panel has no connection to a conversation or its keys.
final class MeetPelusa: NSObject {
    private let scenes = PelusaCharacter.shared.scenes
    private let sheet = NSPanel(contentRect:NSRect(x:0,y:0,width:748,height:534),
                                styleMask:[.titled],backing:.buffered,defer:false)
    private let face = FaceView(frame:NSRect(x:0,y:108,width:338,height:338))
    private let topic = NSPopUpButton(), voices = NSPopUpButton()
    private let count = NSTextField(labelWithString:"")
    private let question = NSTextField(wrappingLabelWithString:"")
    private let reply = NSTextField(wrappingLabelWithString:"")
    private let status = NSTextField(labelWithString:"")
    private let play = Pill(), improvise = Pill()
    private let speakerLabel = NSTextField(labelWithString:"Pelusa · Ejemplo escrito")
    private var generation: Task<Void,Never>?
    private var generated: String?
    private var cue: String? { generated.map { PelusaCharacter.shared.cue(for:$0) } ?? scenes[index].gesture }
    private var timer: Timer?
    private var ticket: UUID?
    private var synth: AVSpeechSynthesizer?
    private var player: AVAudioPlayer?
    private var mouth: PlaybackMouth?
    private var index = 0

    func show(in window:NSWindow,completion:@escaping ()->Void) {
        guard !scenes.isEmpty else { completion(); return }
        sheet.title = "Conoce a Pelusa"
        sheet.isReleasedWhenClosed = false
        sheet.appearance = window.appearance
        sheet.backgroundColor = color(0x0b1626)
        let page = NSView(frame:NSRect(x:0,y:0,width:748,height:534))
        sheet.contentView = page
        func label(_ item:NSTextField, _ rect:NSRect, _ size:CGFloat, _ weight:NSFont.Weight,
                   _ paint:UInt32, _ alignment:NSTextAlignment = .left) {
            item.frame = rect
            item.font = .systemFont(ofSize:size,weight:weight)
            item.textColor = color(paint)
            item.alignment = alignment
            page.addSubview(item)
        }
        func button(_ item:Pill, _ title:String, _ frame:NSRect, _ action:Selector) {
            item.frame = frame
            item.isBordered = false
            item.setButtonType(.momentaryPushIn)
            item.title = title
            item.target = self
            item.action = action
            page.addSubview(item)
        }
        func menu(_ item:NSPopUpButton, _ name:String, _ frame:NSRect, _ action:Selector) {
            item.frame = frame
            item.controlSize = .large
            item.setAccessibilityLabel(name)
            item.target = self
            item.action = action
            page.addSubview(item)
        }
        label(NSTextField(labelWithString:sheet.title),NSRect(x:28,y:478,width:460,height:35),26,.bold,0xf3f8ff)
        label(NSTextField(labelWithString:"Seis escenas · Sin micrófono ni nube"),
              NSRect(x:29,y:453,width:470,height:21),14,.regular,0xb6cadd)
        let back = Pill(), forward = Pill()
        button(back,"←",NSRect(x:552,y:466,width:42,height:42),#selector(previous))
        button(forward,"→",NSRect(x:678,y:466,width:42,height:42),#selector(next))
        back.setAccessibilityLabel("Ejemplo anterior")
        forward.setAccessibilityLabel("Ejemplo siguiente")
        label(count,NSRect(x:596,y:475,width:80,height:22),15,.semibold,0xb6cadd,.center)
        for y in [438,100] {
            let rule = NSBox(frame:NSRect(x:28,y:y,width:692,height:2))
            rule.boxType = .separator
            page.addSubview(rule)
        }
        page.addSubview(face)
        face.onClick = { [weak self] in self?.repeatGesture() }
        face.setAccessibilityLabel("Pelusa. Pulsa para repetir el gesto.")
        button(Pill(),"Repetir gesto",NSRect(x:94,y:110,width:150,height:35),#selector(repeatGesture))
        topic.addItems(withTitles:scenes.map { $0.title })
        menu(topic,"Ejemplo de conversación",NSRect(x:340,y:380,width:385,height:38),#selector(pickScene))
        label(NSTextField(labelWithString:"Tú"),NSRect(x:345,y:344,width:370,height:20),14,.semibold,0x9fe0ff)
        label(question,NSRect(x:345,y:275,width:375,height:65),17,.regular,0xdbe7f6)
        label(speakerLabel,NSRect(x:345,y:249,width:374,height:21),14,.semibold,0x68e4d3)
        button(improvise,"Improvisar en el Mac",NSRect(x:339,y:112,width:209,height:36),#selector(improviseAnswer))
        improvise.isEnabled = OnDeviceVoice.available
        improvise.toolTip = improvise.isEnabled ? "Apple Intelligence responderá a la pregunta de ejemplo con el carácter de Pelusa." : OnDeviceVoice.unavailableReason
        label(reply,NSRect(x:345,y:149,width:375,height:94),17,.medium,0xf3f8ff)

        for choice in OnDeviceVoice.choices {
            voices.addItem(withTitle:choice.title)
            voices.lastItem?.representedObject = choice.id
        }
        menu(voices,"Voz instalada en este Mac",NSRect(x:23,y:35,width:313,height:39),#selector(repeatGesture))
        button(play,"Escuchar a Pelusa",NSRect(x:346,y:34,width:193,height:42),#selector(toggleSpeech))
        play.accent = 0x60e5d6
        if voices.numberOfItems == 0 {
            voices.addItem(withTitle:"Sin voces en español")
            voices.isEnabled = false
            play.isEnabled = false
        }
        let done = Pill()
        button(done,"Cerrar",NSRect(x:604,y:34,width:116,height:42),#selector(cancel))
        done.keyEquivalent = "\u{1b}"
        label(status,NSRect(x:29,y:7,width:690,height:20),12,.regular,0xb6cadd)
        display(0)
        let clock = Timer(timeInterval:1.0/30,repeats:true) { [weak self] _ in self?.tick() }
        timer = clock
        RunLoop.main.add(clock,forMode:.common)
        window.beginSheet(sheet) { [self] _ in
            stop()
            timer?.invalidate()
            timer = nil
            completion()
        }
    }

    @objc func cancel() {
        stop()
        timer?.invalidate()
        timer = nil
        sheet.sheetParent?.endSheet(sheet)
    }

    @objc private func next() { display((index+1) % scenes.count) }
    @objc private func previous() { display((index+scenes.count-1) % scenes.count) }
    @objc private func pickScene() { display(topic.indexOfSelectedItem) }

    private func display(_ i:Int) {
        guard scenes.indices.contains(i) else { return }
        index = i
        topic.selectItem(at:i)
        count.stringValue = "\(i+1) de \(scenes.count)"
        question.stringValue = scenes[i].user
        generated = nil
        speakerLabel.stringValue = "Pelusa · Ejemplo escrito"
        reply.stringValue = scenes[i].reply
        repeatGesture()
    }

    @objc private func improviseAnswer() {
        if generation != nil || generated != nil { display(index); return }
        guard OnDeviceVoice.available else { return }
        stop()
        let id = UUID()
        ticket = id
        let prompt = scenes[index].user
        face.begin(3,simulated:false)
        improvise.title = "Cancelar"
        play.isEnabled = false
        status.stringValue = "Apple Intelligence está preparando una respuesta en este Mac…"
        generation = Task { @MainActor [weak self] in
            let output = try? await OnDeviceVoice.responseText(prompt,style:PelusaCharacter.shared.personality)
            guard let self, self.ticket == id, !Task.isCancelled else { return }
            self.generation = nil
            if let output, self.fits(output) {
                self.generated = output
                self.reply.stringValue = output
                self.speakerLabel.stringValue = "Pelusa · Apple Intelligence"
                self.repeatGesture()
            } else {
                self.repeatGesture()
                self.status.stringValue = output == nil ? "Apple Intelligence no pudo responder. Sigue visible el ejemplo escrito." :
                    "La respuesta fue demasiado larga. Sigue visible el ejemplo escrito."
            }
        }
        DispatchQueue.main.asyncAfter(deadline:.now()+30) { [weak self] in
            guard let self, self.ticket == id, self.generation != nil else { return }
            self.repeatGesture()
            self.status.stringValue = "El modelo local tardó demasiado. Sigue visible el ejemplo escrito."
        }
    }

    private func fits(_ text:String) -> Bool {
        let size = (text as NSString).boundingRect(with:NSSize(width:reply.bounds.width-8,height:1000),
            options:[.usesLineFragmentOrigin,.usesFontLeading],
            attributes:[.font:reply.font ?? NSFont.systemFont(ofSize:17)])
        return ceil(size.height) <= reply.bounds.height
    }

    @objc private func repeatGesture() {
        stop()
        face.begin(1,simulated:false)
        face.sample = .gesture(PelusaCharacter.gesture(cue) ?? PELUSA_RESPIRAR)
        status.stringValue = play.isEnabled ? "La voz de esta prueba solo cambia aquí." :
            "Puedes instalar una voz en español en Ajustes del Sistema → Accesibilidad."
    }

    private func stop() {
        ticket = nil
        generation?.cancel()
        generation = nil
        improvise.title = generated == nil ? "Improvisar en el Mac" : "Volver al ejemplo"
        play.isEnabled = voices.isEnabled
        synth?.stopSpeaking(at:.immediate)
        synth = nil
        player?.stop()
        player = nil
        mouth = nil
        play.title = "Escuchar a Pelusa"
        play.accent = 0x60e5d6
    }

    private func failed() {
        repeatGesture()
        status.stringValue = "No se pudo reproducir el ejemplo. Prueba otra voz o revisa la salida de audio."
    }

    @objc private func toggleSpeech() {
        if ticket != nil { repeatGesture(); return }
        guard let id = voices.selectedItem?.representedObject as? String,
              let voice = OnDeviceVoice.sample(id)?.voice else { failed(); return }
        let turn = UUID()
        ticket = turn
        play.title = "Detener"
        play.accent = 0xffac86
        status.stringValue = "Preparando la voz en este Mac…"
        let line = AVSpeechUtterance(string:reply.stringValue)
        line.voice = voice
        let speaker = AVSpeechSynthesizer()
        synth = speaker
        let collector = SpeechPCM()
        speaker.write(line) { [weak self] chunk in
            guard let pcm = collector.append(chunk) else { return }
            DispatchQueue.main.async { [weak self] in
                guard let self, self.ticket == turn else { return }
                self.synth = nil
                guard !pcm.isEmpty, let audio = try? AVAudioPlayer(data:wav(pcm),fileTypeHint:AVFileType.wav.rawValue)
                else { self.failed(); return }
                audio.isMeteringEnabled = true
                guard audio.prepareToPlay(), audio.play() else { self.failed(); return }
                self.face.begin(4,simulated:false)
                self.player = audio
                self.mouth = PlaybackMouth(pcm:pcm)
                self.status.stringValue = "Pelusa habla con la voz del Mac."
            }
        }
        DispatchQueue.main.asyncAfter(deadline:.now()+12) { [weak self] in
            guard let self, self.ticket == turn, self.synth != nil else { return }
            self.failed()
        }
    }

    private func tick() {
        if let player {
            guard player.isPlaying else { repeatGesture(); return }
            player.updateMeters()
            face.energy = UInt32(max(0,min(100,(player.averagePower(forChannel:0)+60)*2)))
            face.viseme = mouth?.at(player.currentTime)
        }
        face.needsDisplay = true
    }
}
