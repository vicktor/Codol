import Foundation

// Only an explicitly started session can enter these states. Microphone and
// playback never overlap. A new wake word always starts a new dialogue.
struct Conversation {
    enum Phase: Equatable {
        case off, greeting, wake, listening, requesting, playing, cooldown
    }
    private(set) var phase: Phase = .off
    private(set) var dialogue: UUID?
    private var deadline: TimeInterval = 0
    static let quietSeconds = 15.0
    static let speakerTail = 0.35
    var active: Bool { phase != .off }
    var capturing: Bool { phase == .wake || phase == .listening }

    mutating func begin() {
        guard !active else { return }
        dialogue = nil
        phase = .greeting
    }
    mutating func wake(at time: TimeInterval) {
        guard phase == .wake else { return }
        dialogue = UUID()
        phase = .listening
        deadline = time + Self.quietSeconds
    }
    mutating func submit() -> UUID? {
        guard phase == .listening, let dialogue else { return nil }
        phase = .requesting
        return dialogue
    }
    mutating func reply() -> Bool {
        guard phase == .requesting || phase == .greeting else { return false }
        phase = .playing
        return true
    }
    mutating func played(at time: TimeInterval) {
        guard phase == .playing else { return }
        phase = .cooldown
        deadline = time + Self.speakerTail
    }
    mutating func resume(at time: TimeInterval) -> Bool {
        guard phase == .cooldown && time >= deadline else { return false }
        phase = dialogue == nil ? .wake : .listening
        deadline = time + Self.quietSeconds
        return true
    }
    mutating func expire(at time:TimeInterval, speaking:Bool) -> Bool {
        guard phase == .listening && time >= deadline && !speaking else { return false }
        dialogue = nil
        phase = .wake
        return true
    }
    mutating func stop() { self = Conversation() }

    static func verify() {
        var c = Conversation()
        precondition(!c.active && c.submit() == nil && !c.reply())
        c.begin()
        precondition(!c.capturing && c.submit() == nil && c.reply())
        c.played(at:1)
        precondition(!c.resume(at:1.1) && c.resume(at:1.5))
        precondition(c.phase == .wake && c.submit() == nil)
        c.wake(at:2)
        let id = c.submit()
        precondition(id != nil && !c.capturing && c.submit() == nil)
        precondition(c.reply() && !c.capturing)
        c.played(at:4)
        precondition(!c.capturing && c.resume(at:5) && c.phase == .listening)
        precondition(c.submit() == id && c.reply())
        c.played(at:8)
        precondition(c.resume(at:9))
        precondition(!c.expire(at:23,speaking:false) && !c.expire(at:24,speaking:true))
        precondition(c.expire(at:25,speaking:false) && c.dialogue == nil && c.submit() == nil)
        c.wake(at:26)
        precondition(c.submit() != id && c.phase == .requesting)
        c.stop()
        precondition(!c.reply() && !c.active && c.dialogue == nil)
        c.begin()
        precondition(c.reply())
        c.played(at:27)
        c.stop()
        precondition(!c.resume(at:29) && !c.capturing)
        print("Conversación · saludo, activación, dos turnos, silencio, cambio de contexto y parada sin reactivar el micro.")
    }
}
