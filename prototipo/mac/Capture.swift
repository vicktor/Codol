import AVFoundation
import Foundation

enum Problem: Error { case input, output }
final class Capture {
    private let lock = NSLock()
    private var pcm = Data()
    private var energy: UInt32 = 0
    private var invalid = false
    private let converter: AVAudioConverter
    private let target: AVAudioFormat
    private var stereoChosen = false
    private var left = ChannelWindow(), right = ChannelWindow()
    private var windowSamples = 0

    // AVAudioConverter uses channel zero by default. Some USB interfaces
    // expose a silent left channel and the microphone on the right. Inspect
    // 20 ms at a time until one channel is clearly usable, then keep it
    // for the capture. Never mix the channels (they may be in antiphase).
    private struct ChannelWindow {
        var power: Float = 0
        var previous: Float = 0
        var crossings = 0
        var loud = 0
        mutating func add(_ sample: Float) {
            power += sample * sample
            if (sample < 0) != (previous < 0) { crossings += 1 }
            if abs(sample) > 0.003 { loud += 1 }
            previous = sample
        }
        func usable(_ count: Int) -> Bool {
            // Reject isolated clicks, low hum and broadband hiss.
            loud * 8 >= count && (4...90).contains(crossings)
        }
    }

    private func selectStereoInput(_ buffer: AVAudioPCMBuffer) {
        guard !stereoChosen, buffer.format.channelCount == 2,
              let data = buffer.floatChannelData else { return }
        let window = max(1, Int(buffer.format.sampleRate / 50))
        let step = buffer.stride
        for i in 0..<Int(buffer.frameLength) {
            left.add(data[0][i * step])
            right.add(data[1][i * step])
            windowSamples += 1
            if windowSamples < window { continue }
            if left.usable(window) {
                stereoChosen = true
                return
            }
            if left.power < Float(window)*0.0015*0.0015 && right.power > 64*left.power && right.usable(window) {
                converter.channelMap = [1]
                stereoChosen = true
                return
            }
            windowSamples = 0
            left = ChannelWindow()
            right = ChannelWindow()
        }
    }
    init(_ input: AVAudioFormat) throws {
        guard input.sampleRate > 0, input.channelCount > 0,
              let format = AVAudioFormat(commonFormat: .pcmFormatInt16, sampleRate: 16000, channels: 1, interleaved: false),
              let conv = AVAudioConverter(from: input, to: format) else { throw Problem.input }
        target = format
        converter = conv
    }
    func accept(_ buffer: AVAudioPCMBuffer) {
        selectStereoInput(buffer)
        let n = ceil(Double(buffer.frameLength) * 16000 / buffer.format.sampleRate) + 32
        guard let converted = AVAudioPCMBuffer(pcmFormat: target, frameCapacity: AVAudioFrameCount(n)) else { return }
        var sent = false
        var error: NSError?
        let status = converter.convert(to: converted, error: &error) { _, flag in
            if sent { flag.pointee = .noDataNow; return nil }
            sent = true; flag.pointee = .haveData; return buffer
        }
        lock.lock(); defer { lock.unlock() }
        guard status != .error, let samples = converted.int16ChannelData?[0] else { invalid = true; return }
        let frames = min(Int(converted.frameLength), (256000 - pcm.count) / 2)
        guard frames > 0 else { return }
        var total = 0.0
        for i in 0..<frames { total += Double(samples[i]) * Double(samples[i]) }
        let db = 10 * log10(max(1, total / Double(frames)) / (32768 * 32768))
        energy = UInt32(min(100, max(0, (db + 55) * 2.45)))
        pcm.append(UnsafeRawPointer(samples).assumingMemoryBound(to: UInt8.self), count: 2 * frames)
    }
    func snapshot(drain: Bool = false) -> (Data, UInt32, Bool) {
        lock.lock(); defer { lock.unlock() }
        let data = pcm
        if drain { pcm = Data() }
        return (data, energy, invalid)
    }
}

func segment(_ data: Data, flush: Bool, capacity: Int = 128000, question: Bool = false) -> [Int16] {
    var output = [Int16](repeating: 0, count: capacity)
    let n = data.withUnsafeBytes { src in
        if question { return codol_question(src.baseAddress, src.count, &output, capacity, flush) }
        return codol_segment(src.baseAddress, src.count, &output, capacity, flush)
    }
    return Array(output.prefix(n))
}

// Feed partial arrival blocks once. Keep only the tail of an unfinished
// 20 ms frame and the current utterance, irrespective of the session length.
final class ActivationStream {
    private var tail = Data()
    private var samples: [Int16]
    init(capacity: Int = 128000) {
        samples = [Int16](repeating: 0, count: capacity)
        codol_stream_reset()
    }
    deinit { codol_stream_reset() }
    func feed(_ chunk: Data, accept: ([Int16]) -> Void) {
        tail.append(chunk)
        let capacity = samples.count
        while tail.count >= 640 {
            var consumed = 0
            let count = tail.withUnsafeBytes { src in
                codol_stream_feed(src.baseAddress, src.count, &samples, capacity, &consumed)
            }
            if consumed == 0 { break }
            tail.removeFirst(consumed)
            if count > 0 {
                accept(Array(samples.prefix(count)))
                samples.withUnsafeMutableBufferPointer { $0.update(repeating: 0) }
            }
        }
    }
}


// Decode a user-selected file locally, in small blocks through the microphone's
// converter and VAD. Call only while idle. The C stream state is shared.
enum VoiceNote {
    enum Failure: Error { case format, tooLong, empty, tooMany }
    static func segments(_ url: URL, capacity: Int = 128000) throws -> [[Int16]] {
        guard url.isFileURL else { throw Failure.format }
        let stream = ActivationStream(capacity:capacity)
        var rows = [[Int16]]()
        func consume(_ data: Data) throws {
            stream.feed(data) { rows.append($0) }
            guard rows.count <= 12 else { throw Failure.tooMany }
        }
        var handle: ExtAudioFileRef?
        guard ExtAudioFileOpenURL(url as CFURL,&handle) == noErr, let file = handle else { throw Failure.format }
        defer { ExtAudioFileDispose(file) }
        var desc = AudioStreamBasicDescription()
        var size = UInt32(MemoryLayout.size(ofValue:desc))
        guard ExtAudioFileGetProperty(file,kExtAudioFileProperty_FileDataFormat,&size,&desc) == noErr,
              (1...2).contains(desc.mChannelsPerFrame), (8000...192000).contains(desc.mSampleRate),
              let format = AVAudioFormat(standardFormatWithSampleRate:desc.mSampleRate,channels:desc.mChannelsPerFrame),
              let chunk = AVAudioPCMBuffer(pcmFormat:format, frameCapacity:4096) else { throw Failure.format }
        if ExtAudioFileSetProperty(file,kExtAudioFileProperty_ClientDataFormat,size,format.streamDescription) == noErr {
            let capture = try Capture(format)
            var read = 0
            while true {
                var frames = chunk.frameCapacity
                chunk.frameLength = frames
                guard ExtAudioFileRead(file,&frames,chunk.mutableAudioBufferList) == noErr else { throw Failure.format }
                if frames == 0 { break }
                chunk.frameLength = frames
                read += Int(frames)
                guard Double(read) <= format.sampleRate*60 else { throw Failure.tooLong }
                capture.accept(chunk)
                let (bytes, _, failed) = capture.snapshot(drain:true)
                guard !failed else { throw Failure.format }
                try consume(bytes)
            }
        } else {
            // Some macOS environments lack an AAC decoder. Restrict the optional
            // local fallback to a user-selected file descriptor and raw stdout.
            guard url.pathExtension.lowercased() == "m4a",
                  let exe = ["/opt/homebrew/bin/ffmpeg","/usr/local/bin/ffmpeg"].first(where:{
                      FileManager.default.isExecutableFile(atPath:$0)
                  }) else { throw Failure.format }
            let reader = try FileHandle(forReadingFrom:url)
            defer { try? reader.close() }
            let process = Process(), pipe = Pipe()
            process.executableURL = URL(fileURLWithPath:exe)
            process.environment = ["PATH":"/usr/bin:/bin"]
            process.arguments = ["-loglevel","error","-nostdin","-protocol_whitelist","fd,pipe",
                                 "-f","mov","-i","fd:","-vn","-t","60.1","-ar","16000","-ac","1","-f","s16le","pipe:1"]
            process.standardInput = reader
            process.standardOutput = pipe
            process.standardError = FileHandle.nullDevice
            try process.run()
            let audio = pipe.fileHandleForReading.readDataToEndOfFile()
            process.waitUntilExit()
            guard process.terminationStatus == 0 else { throw Failure.format }
            guard audio.count <= 60*32000 else { throw Failure.tooLong }
            try consume(audio)
        }
        // Close the last voiced interval even if the file ends without a pause.
        stream.feed(Data(count:16000*2)) { rows.append($0) }
        guard rows.count <= 12 else { throw Failure.tooMany }
        guard !rows.isEmpty else { throw Failure.empty }
        return rows
    }
}
