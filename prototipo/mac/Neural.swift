import Foundation
import Accelerate

struct NeuralResult {
    let label: Int           // 0 = Hola, Còdol, 1 = Còdol, 2 = otra
    let scores: [Float]      // Linear scores, not probabilities
    let adjusted: Bool
}

// Optional local Mac experiment. Keep the ESP32 comparison and its profiles
// independent. Store only acoustic features and explicit labels in memory.
final class LocalDetector {
    private static let skip = Int(CODOL_AUDIO_BINS * CODOL_AUDIO_WIDTH)
    private static let dim = Int(CODOL_AUDIO_FEATURES) - skip
    private let encoder: [Float], head: [Float]
    private var examples: [(features: [Float], label: Int)] = []
    private var pending: [Float]?
    var count: Int { examples.count }
    var canReview: Bool { pending != nil }

    private init(_ encoder: [Float], _ head: [Float]) {
        self.encoder = encoder
        self.head = head
    }

    static func load(from folder: URL? = Bundle.main.resourceURL) -> LocalDetector? {
        guard let folder,
              let data = try? Data(contentsOf:folder.appendingPathComponent("Encoder.f16")),
              let model = try? Data(contentsOf:folder.appendingPathComponent("Frases.f32")),
              model.count == (dim * 5 + 3) * MemoryLayout<Float>.size else { return nil }
        var weights = [Float](repeating:0, count:Int(CODOL_ENCODER_WEIGHTS))
        guard data.withUnsafeBytes({ codol_acoustic_expand($0.baseAddress, $0.count, &weights) }) == 1
        else { return nil }
        var head = [Float](repeating:0, count:dim * 5 + 3)
        _ = head.withUnsafeMutableBytes { model.copyBytes(to:$0) }
        guard head.allSatisfy({ $0.isFinite }) else { return nil }
        return LocalDetector(weights, head)
    }

    private func winner(_ s: [Float]) -> Int {
        let target = s[0] > s[1] ? 0 : 1
        return s[target] > s[2] ? target : 2
    }

    func predict(_ pcm: [Int16]) -> NeuralResult? {
        discardReview()
        guard (4800...32000).contains(pcm.count) else { return nil }
        var raw = [Float](repeating:0, count:Int(CODOL_AUDIO_FEATURES))
        guard codol_acoustic_features(encoder,pcm,Int32(pcm.count),&raw) == 1 else { return nil }
        let d = Self.dim
        var z = [Float](repeating:0, count:d)
        var s = Array(head.suffix(3))
        for i in 0..<d {
            let v = min(5, max(-5, (raw[i+Self.skip]-head[i])*head[d+i]))
            z[i] = v
            for k in 0..<3 { s[k] += v*head[(k+2)*d+i] }
        }
        let norm = sqrt(vDSP.dot(z,z))
        guard norm > 0, s.allSatisfy({ $0.isFinite }) else { return nil }
        vDSP.divide(z,norm,result:&z)
        pending = z
        let base = winner(s)
        // A close correction overrides a repeat. An unrelated example has
        // no vote, and the number of copies of an example gives it no weight.
        var closest = [Float](repeating:0,count:3)
        for e in examples { closest[e.label] = max(closest[e.label],vDSP.dot(z,e.features)) }
        let best = winner(closest)
        let rival = (0..<3).filter { $0 != best }.map { closest[$0] }.max() ?? 0
        let influence = min(1,max(0,(closest[best]-0.38)/0.42),max(0,(closest[best]-rival)/0.16))
        for k in 0..<3 { s[k] = (1-influence)*s[k] + (k == best ? influence : 0) }
        let label = winner(s)
        return NeuralResult(label:label,scores:s,adjusted:label != base)
    }

    func correct(_ truth: Int) -> Bool {
        guard (0...2).contains(truth), let z = pending else { return false }
        discardReview()
        examples.removeAll { vDSP.dot(z,$0.features) > 0.995 }
        if examples.count >= 32 { examples.removeFirst() }
        examples.append((z,truth))
        return true
    }

    func discardReview() { pending = nil }
    func reset() { discardReview(); examples.removeAll() }
}

extension LocalDetector {
    // Exercise the packaged model from the CLI, without opening the microphone.
    static func verify(_ directory: URL? = nil) throws {
        guard let model = load() else {
            if directory != nil || Bundle.main.url(forResource:"Encoder",withExtension:"f16") != nil {
                throw Problem.input
            }
            print("IA Mac no incluida en esta compilación.")
            return
        }
        let quiet = [Int16](repeating:0,count:16000)
        precondition(model.predict(quiet) == nil && !model.canReview)
        let tone = (0..<16000).map { Int16(6000 * sin(Double($0) * 0.081)) }
        guard let first = model.predict(tone) else { throw Problem.input }
        let correction = (first.label + 1) % 3
        precondition(model.correct(correction) && !model.correct(1))
        precondition(model.predict(tone)?.label == correction && model.count == 1)
        precondition(model.correct(first.label) && model.count == 1)
        model.reset()
        precondition(model.count == 0 && !model.canReview && model.predict(tone)?.label == first.label)
        model.discardReview()
        precondition(!model.correct(0))
        print("IA Mac OK · silencio, análisis, correcciones, rectificación y borrado.")
        guard let folder = directory else { return }
        var matrix = Array(repeating:[0,0,0],count:3)
        let files = try FileManager.default.contentsOfDirectory(at:folder,includingPropertiesForKeys:nil)
        for file in files where file.pathExtension == "s16" {
            let name = file.lastPathComponent
            guard let truth = Int(name.prefix(1)), (0...2).contains(truth), name.hasPrefix("\(truth)-")
            else { throw Problem.input }
            let data = try Data(contentsOf:file)
            guard data.count % 2 == 0, (9600...64000).contains(data.count) else { throw Problem.input }
            var pcm = [Int16](repeating:0,count:data.count/2)
            _ = pcm.withUnsafeMutableBytes { data.copyBytes(to:$0) }
            guard let result = model.predict(pcm) else { throw Problem.input }
            matrix[truth][result.label] += 1
        }
        guard matrix.allSatisfy({ $0.reduce(0,+) > 0 }) else { throw Problem.input }
        print("IA Mac · Hola Còdol, Còdol, otra",matrix)
    }
}
