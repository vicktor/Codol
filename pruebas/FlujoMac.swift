import AVFoundation
import Foundation

enum StereoInput { case duplicate, rightOnly, antiphase, noisyRight }

func pipelineTest(_ prefix:String) throws {
    // Continuous stream as delivered by a stereo 48 kHz audio input.
    let format = AVAudioFormat(standardFormatWithSampleRate:48000,channels:2)!
    var rows = [[Int]](repeating:[0,0,0,0,0,0],count:8)
    for voice in 0..<8 {
        func convert(_ filename:String, _ input: StereoInput = .duplicate, receive: (Data) -> Void) throws {
            let wave = try Data(contentsOf:URL(fileURLWithPath: prefix + "/" + String(voice) + "-" + filename + ".s16"))
            let capture = try Capture(format)
            let pcm = wave.withUnsafeBytes { Array($0.bindMemory(to:Int16.self)) }
            var p=0
            while p<pcm.count*3 {
                let n = min(pcm.count*3-p,(voice%2==0 ? 1024 : 5760))
                let buf = AVAudioPCMBuffer(pcmFormat:format,frameCapacity:AVAudioFrameCount(n))!
                buf.frameLength=AVAudioFrameCount(n)
                for j in 0..<n {
                    let k=(p+j)/3
                    let a=Float((p+j)%3)/3
                    let value=(Float(pcm[k])*(1-a)+Float(pcm[min(k+1,pcm.count-1)])*a)/32768
                    buf.floatChannelData![0][j] = input == .rightOnly ? 0 : value
                    switch input {
                    case .antiphase: buf.floatChannelData![1][j] = -value
                    case .noisyRight: buf.floatChannelData![1][j] = j % 2 == 0 ? 0.2 : -0.2
                    default: buf.floatChannelData![1][j] = value
                    }
                }
                capture.accept(buf)
                let (data,_,failed)=capture.snapshot(drain:true)
                precondition(!failed)
                receive(data)
                p+=n
            }
        }
        codol_kws_clear()
        for i in 0..<3 {
            var data=Data()
            try convert(String(i)){ data.append($0) }
            let take=segment(data,flush:true)
            precondition(codol_kws_train(take,take.count))
            if i == 0 {
                for input in [StereoInput.rightOnly, .antiphase, .noisyRight] {
                    var converted = Data()
                    try convert("0", input) { converted.append($0) }
                    let alternative = segment(converted, flush:true)
                    // The onset of the right channel can include extra quiet
                    // frames. Check lost speech separately from extra pre-roll.
                    precondition(converted.count == data.count && alternative.count + 640 >= take.count,
                                 "Recorte en \(input), voz \(voice)")
                    if input != .rightOnly { precondition(data == converted, "Cambió el canal útil en \(input)") }
                    var score: Float = 0
                    precondition(codol_kws_match(alternative, alternative.count, &score),
                                 "Falló la voz \(voice) en \(input), similitud \(score)")
                }
            }
        }
        let stream=ActivationStream()
        var events = [[Int16]]()
        try convert("stream"){ data in stream.feed(data){ events.append($0) } }
        rows[voice][0] = events.count
        precondition(events.count == 24, "No se separaron las 24 frases del perfil \(voice)")
        var missed = [[Int16]]()
        var falseHits = [[Int16]]()
        for (i,event) in events.enumerated() {
            var score:Float=0
            let hit=codol_kws_match(event,event.count,&score)
            if hit { rows[voice][1+i/12+(i>=18 ? 1:0)]+=1 }
            if !hit && i<12 { missed.append(event) }
            if hit && i>=12 { falseHits.append(event) }
        }
        for (label,items) in [(true,missed),(false,falseHits)] {
            for event in items {
                var score: Float=0
                if codol_kws_match(event,event.count,&score)==label { continue }
                if codol_kws_correct(label) {
                    precondition(codol_kws_match(event,event.count,&score)==label)
                    rows[voice][label ? 4 : 5]+=1
                }
            }
        }
    }
    print("Estéreo correcto en ocho voces. Canal derecho solo, antifase y ruido en el canal secundario.")
    print("Frases, aciertos, falsas distintas, falsas similares, correcciones + y - al repetir")
    for r in rows { print(r) }
    print("Total",rows.reduce([0,0,0,0,0,0]){zip($0,$1).map(+)})
}

@main
struct TestStream {
    static func main() throws {
        precondition(CommandLine.arguments.count == 2)
        try pipelineTest(CommandLine.arguments[1])
    }
}
