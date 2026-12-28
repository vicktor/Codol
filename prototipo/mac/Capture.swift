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
    init(_ input: AVAudioFormat) throws {
        guard input.sampleRate > 0, input.channelCount > 0,
              let format = AVAudioFormat(commonFormat: .pcmFormatInt16, sampleRate: 16000, channels: 1, interleaved: false),
              let conv = AVAudioConverter(from: input, to: format) else { throw Problem.input }
        target = format
        converter = conv
    }
    func accept(_ buffer: AVAudioPCMBuffer) {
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

func segment(_ data: Data, flush: Bool) -> [Int16] {
    var output = [Int16](repeating: 0, count: 128000)
    let n = data.withUnsafeBytes { src in
        codol_segment(src.baseAddress, src.count, &output, 128000, flush)
    }
    return Array(output.prefix(n))
}

// Feed partial arrival blocks once. Keep only the tail of an unfinished
// 20 ms frame and the current utterance, irrespective of the session length.
final class ActivationStream {
    private var tail = Data()
    private var samples = [Int16](repeating: 0, count: 128000)
    init() { codol_stream_reset() }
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

