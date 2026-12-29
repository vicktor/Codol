import Foundation

// Same classifier, built-in weights, signed mono PCM and 20 ms frames as
// the USB wake-word path of the Waveshare. No learned Mac profile or network.
enum Detector175 {
    static let capacity = Int(CODOL_KWS_MAX_SAMPLES)
    static let names = ["Hola, Còdol", "Còdol", "Otra"]
    struct Result: Equatable {
        let label: Int
        let score: Float?
        var hit: Bool { label != Int(WAKE_OTHER) }
        var name: String { names[label] }
        var scoreText: String { score.map { String(format:"%.4f",$0) } ?? "     —" }
    }
    static func predict(_ pcm: [Int16]) -> Result {
        var value: Float = 0
        let label = wake175_predict(pcm,pcm.count,&value)
        // The firmware returns zero if neither target leads or extraction
        // failed. Do not represent that sentinel as a measured confidence.
        return Result(label:Int(label),score:value > 0 ? value : nil)
    }

    // Feed the reference clips using the same 4 s windows as pruebas/amoled175/flujo.c.
    static func verify(_ folder: URL? = nil) throws {
        precondition(capacity == 32000)
        let silence = [Int16](repeating:0,count:capacity)
        precondition(predict(silence) == Result(label:Int(WAKE_OTHER),score:nil))
        precondition(!predict(silence + [0]).hit)
        precondition(segment(Data(count:64000),flush:true,capacity:capacity).isEmpty)
        let stream = ActivationStream(capacity:capacity)
        stream.feed(Data(count:64000)) { _ in preconditionFailure("Silence produced an utterance") }
        guard let folder else {
            print("1.75C · Clasificador integrado, silencio y límite de dos segundos correctos.")
            return
        }
        let paths = try FileManager.default.contentsOfDirectory(at:folder,includingPropertiesForKeys:nil)
            .filter { $0.pathExtension == "s16" }.sorted { $0.lastPathComponent < $1.lastPathComponent }
        guard paths.count == 480 else { throw Problem.input }
        var direct = Array(repeating:[0,0,0],count:3), continuous = direct
        for path in paths {
            guard let truth = Int(path.lastPathComponent.prefix(1)), (0...2).contains(truth) else { throw Problem.input }
            let bytes = try Data(contentsOf:path)
            guard (9600...64000).contains(bytes.count), bytes.count.isMultiple(of:2) else { throw Problem.input }
            var pcm = [Int16](repeating:0,count:bytes.count/2)
            _ = pcm.withUnsafeMutableBytes { bytes.copyBytes(to:$0) }
            direct[truth][predict(pcm).label] += 1
            var window = Data(count:128000)
            window.replaceSubrange(32000..<(32000+bytes.count),with:bytes)
            let single = segment(window,flush:true,capacity:capacity)
            var found = [[Int16]]()
            for offset in stride(from:0,to:window.count,by:1927) {
                stream.feed(window.subdata(in:offset..<min(offset+1927,window.count))) { found.append($0) }
            }
            guard found.count == 1, single == found[0] else { throw Problem.input }
            continuous[truth][predict(found[0]).label] += 1
        }
        print("1.75C · Cortes preparados",direct)
        print("1.75C · Probar frase y escucha continua",continuous)
        precondition(direct == [[105,0,15],[0,98,22],[4,2,234]])
        precondition(continuous == [[95,0,25],[0,89,31],[2,3,235]])
    }
}
