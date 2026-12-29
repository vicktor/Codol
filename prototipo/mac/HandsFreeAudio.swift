import Foundation

// Consume mono s16le at 16 kHz. A gate owns one wake and one question, or
// just one follow-up. It must not be fed speaker output or reused after a turn.
final class HandsFreeAudio {
    enum Event: Equatable { case woke, question(Data) }
    private static let frame = 320   // 20 ms, same alignment as the 1.75C
    private static let size = frame * 2
    private static let limit = 8 * 16000
    private let matches: ([Int16]) -> Bool
    private var needsWake: Bool
    private var finished = false
    private var remainder = Data()
    private var samples = [Int16]()
    private var noise = 80, hot = 0, quiet = 0, peak = 0, voiced = 0
    private var minLevel = Int.max, minCrossings = Int.max, maxCrossings = 0
    private var discarding = false
    private(set) var isSpeaking = false

    convenience init(listeningForWake: Bool, neural:LocalDetector? = nil) {
        self.init(listeningForWake:listeningForWake, matches:{ pcm in
            if let neural { return neural.predict(pcm,remember:false).map { $0.label != 2 } ?? false }
            return Detector175.predict(pcm).hit
        })
    }

    private init(listeningForWake: Bool, matches: @escaping ([Int16]) -> Bool) {
        self.needsWake = listeningForWake
        self.matches = matches
        samples.reserveCapacity(listeningForWake ? Detector175.capacity+Self.frame*32 : Self.limit)
    }

    // A microphone callback need not coincide with a frame or even a sample.
    // After a hit the rest of the same callback belongs to the question.
    func feed(_ chunk: Data) -> [Event] {
        guard !finished, !chunk.isEmpty else { return [] }
        var events = [Event]()
        let data = remainder.isEmpty ? chunk : remainder + chunk
        var offset = 0
        data.withUnsafeBytes { bytes in
            var frame = [Int16](repeating:0,count:Self.frame)
            while !finished && offset + Self.size <= bytes.count {
                frame.withUnsafeMutableBytes { $0.copyMemory(from:UnsafeRawBufferPointer(rebasing:bytes[offset..<(offset+Self.size)])) }
                offset += Self.size
                if let event = step(frame) { events.append(event) }
            }
        }
        remainder = finished ? Data() : Data(data.dropFirst(offset))
        return events
    }

    private func clear() {
        samples.removeAll(keepingCapacity:true)
        hot = 0; quiet = 0; peak = 0; voiced = 0
        minLevel = Int.max; minCrossings = Int.max; maxCrossings = 0
        isSpeaking = false
    }

    private func wakeMatch() -> Bool {
        // Align the candidate using the board's actual VAD, preserving its
        // noise estimate and pre-roll. Extra room avoids passing a truncated
        // prefix of speech longer than the classifier's two-second limit.
        let data = samples.withUnsafeBytes { Data($0) }
        let candidate = segment(data,flush:true,capacity:Detector175.capacity+Self.frame*32)
        return (4800...Detector175.capacity).contains(candidate.count) && matches(candidate)
    }

    private func step(_ frame: [Int16]) -> Event? {
        var sum = 0, crossings = 0, previous = frame[0]
        for x in frame {
            sum += abs(Int(x))
            if (previous < 0) != (x < 0) { crossings += 1 }
            previous = x
        }
        let level = sum / Self.frame
        let band = (4...110).contains(crossings)
        let threshold = max(noise * 3 / 2 + min(35,max(16,noise)),peak/25)
        let loud = level > threshold
        if discarding {
            // Never scan overlapping windows of a long conversation for a
            // lucky prefix. Wait for a new utterance with a distinct onset.
            noise = (noise*31 + min(level,1600) + 16)/32
            quiet = loud ? 0 : quiet + 1
            if quiet >= 20 { discarding = false; clear() }
            return nil
        }
        samples.append(contentsOf:frame)
        if !isSpeaking {
            if !loud || !band {
                noise = (noise*7 + min(level,1600) + 4)/8
            }
            // While waiting, keep only the local VAD pre-roll. A question
            // gets 180 ms before onset to retain quiet initial consonants.
            if samples.count > Self.frame * (needsWake ? 16 : 12) { samples.removeFirst(Self.frame) }
            hot = loud && band ? hot + 1 : 0
            guard hot >= 3 else { return nil }
            isSpeaking = true
        }
        quiet = loud ? 0 : quiet + 1
        if loud && band {
            voiced += 1
            peak = max(peak,level)
            minLevel = min(minLevel,level)
            minCrossings = min(minCrossings,crossings)
            maxCrossings = max(maxCrossings,crossings)
        }
        // Reject clicks, steady test tones, hum and broadband noise. A short
        // reply like "sí" is valid, including when it starts in the first frame.
        let speech = voiced >= 5 && (peak*5 > minLevel*6 || maxCrossings-minCrossings >= 4)
        if needsWake {
            // Only classify at a real pause. Keep an unrecognised first word
            // through a longer gap so that "Hola ... Còdol" stays together.
            let end = samples.count - max(0,quiet-5)*Self.frame
            if quiet == 12 && speech && wakeMatch() {
                clear()
                needsWake = false
                return .woke
            }
            if quiet >= 38 { clear() }
            else if end > Detector175.capacity+Self.frame*16 { discarding = true; clear() }
        } else if quiet >= 36 || samples.count >= Self.limit {
            defer { clear() }
            guard speech else { return nil }
            let end = max(4000,samples.count - max(0,quiet-8)*Self.frame)
            finished = true
            return .question(samples.prefix(end).withUnsafeBytes { Data($0) })
        }
        return nil
    }
}

extension HandsFreeAudio {
    // All tests use synthetic samples, never the microphone or a service.
    static func verify(_ folder: URL? = nil) throws {
        func tone(_ frames: Int, _ hz: Double, sweep: Double = 0) -> Data {
            var pcm = [Int16]()
            for i in 0..<(frames*frame) {
                let t = Double(i)/16000
                pcm.append(Int16(5000*sin(2*Double.pi*(hz*t+sweep*t*t))))
            }
            return pcm.withUnsafeBytes { Data($0) }
        }
        func silence(_ frames: Int) -> Data { Data(count:frames*size) }
        let wake = tone(36,180,sweep:180)
        let word = tone(25,240,sweep:160)
        let question = word + silence(22) + word
        let input = silence(20) + wake + silence(13) + question + silence(40)
        let gate = HandsFreeAudio(listeningForWake:true,matches:{ _ in true })
        var events = [Event]()
        for offset in stride(from:0,to:input.count,by:1927) {
            events += gate.feed(input.subdata(in:offset..<min(offset+1927,input.count)))
        }
        guard events.count == 2, events[0] == .woke, case .question(let sent) = events[1],
              sent.range(of:question) != nil, sent.range(of:wake) == nil,
              gate.feed(input).isEmpty, !gate.isSpeaking else { throw Problem.input }
        let joined = HandsFreeAudio(listeningForWake:true,matches:{ _ in true })
        precondition(joined.feed(input) == events)
        let rejected = HandsFreeAudio(listeningForWake:true,matches:{ _ in false })
        precondition(rejected.feed(input).isEmpty && !rejected.isSpeaking)
        let long = HandsFreeAudio(listeningForWake:true,matches:{ _ in true })
        precondition(long.feed(tone(150,160,sweep:30) + silence(50)).isEmpty)
        precondition(long.feed(wake + silence(12)) == [.woke])
        let follow = HandsFreeAudio(listeningForWake:false)
        precondition(follow.feed(silence(500) + tone(50,50) + silence(50) + tone(50,250) + silence(50)).isEmpty)
        precondition(follow.feed(word).isEmpty && follow.isSpeaking)
        guard case .question(let reply) = follow.feed(silence(40)).first,
              reply.range(of:word) != nil, !follow.isSpeaking else { throw Problem.input }
        let capped = HandsFreeAudio(listeningForWake:false)
        guard case .question(let maximum) = capped.feed(tone(430,170,sweep:22)).first,
              maximum.count == 256000 else { throw Problem.input }
        print("Manos libres · activación local, turnos, pausa, límites, silencio y separación del audio.")
        guard let folder else { return }
        let files = try FileManager.default.contentsOfDirectory(at:folder,includingPropertiesForKeys:nil)
            .filter { $0.pathExtension == "s16" }
        guard files.count == 480 else { throw Problem.input }
        let model = LocalDetector.load()
        var hits = [0,0,0], neuralHits = [0,0,0], counts = [0,0,0], turns = 0
        for file in files {
            guard let label = Int(file.lastPathComponent.prefix(1)), (0...2).contains(label) else { throw Problem.input }
            let data = try Data(contentsOf:file)
            guard (9600...64000).contains(data.count) && data.count.isMultiple(of:2) else { throw Problem.input }
            let wakeGate = HandsFreeAudio(listeningForWake:true)
            let result = wakeGate.feed(silence(50) + data + silence(50))
            counts[label] += 1
            if result.contains(.woke) { hits[label] += 1 }
            precondition(!result.contains { if case .question = $0 { return true }; return false })
            if let model {
                let mac = HandsFreeAudio(listeningForWake:true,neural:model)
                let events = mac.feed(silence(50) + data + silence(50))
                if events.contains(.woke) { neuralHits[label] += 1 }
                precondition(!events.contains { if case .question = $0 { return true }; return false })
            }
            let follow = HandsFreeAudio(listeningForWake:false)
            if case .question = follow.feed(data + silence(50)).first { turns += 1 }
        }
        precondition(counts == [120,120,240])
        print("Manos libres · activaciones en Hola Còdol, Còdol y otras frases",hits,"de",counts)
        if let model {
            precondition(!model.canReview && model.count == 0)
            print("Manos libres · detector neuronal del Mac",neuralHits,"de",counts)
        }
        print("Manos libres · segmentos de voz detectados tras la activación",turns,"de",files.count)
    }
}
