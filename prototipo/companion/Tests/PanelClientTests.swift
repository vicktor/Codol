import Foundation

// Run on macOS with swiftc -swift-version 5 Sources/PanelClient.swift
// Tests/PanelClientTests.swift -o /tmp/panel-tests && /tmp/panel-tests
private let pin = "002735"
private let token = Data(repeating: 93, count: 32).base64EncodedString()
private let ok = #"{"ok":true}"#
private let paired = #"{"token":"\#(token)"}"#
private let edits = PanelSettings(brightness: 76, volume: 0, lift: false, gestures: true)

private func status(seconds: Int = 500, brightness: Int = 52, extra: String = "") -> String {
    """
    {"sim":true,"usb":true,"version":"2026122901","seconds":\(seconds),"stage":"idle",
     "brightness":\(brightness),"volume":0,"lift":false,"gestures":true\(extra)}
    """
}

private struct Exchange {
    let path: String
    let response: String
    let code: Int
    init(_ path: String, _ response: String, _ code: Int = 200) {
        self.path = path
        self.response = response
        self.code = code
    }
}

// Deliver the two panels' wire formats directly to URLSession. This also
// detects accidental polling, retries and credentials attached to status.
private final class Fixture: URLProtocol, @unchecked Sendable {
    private static let queue = DispatchQueue(label: "codol.tests.panel")
    nonisolated(unsafe) private static var expected: ArraySlice<Exchange> = []
    nonisolated(unsafe) private static var origin = ""
    nonisolated(unsafe) private static var credential = ""

    static func start(_ script: [Exchange], address: String, key: String) {
        queue.sync {
            precondition(expected.isEmpty)
            expected = script[...]
            origin = address
            credential = key
        }
    }

    static func finish() {
        queue.sync { precondition(expected.isEmpty) }
    }

    override class func canInit(with request: URLRequest) -> Bool { true }
    override class func canonicalRequest(for request: URLRequest) -> URLRequest { request }
    override func stopLoading() {}

    override func startLoading() {
        let (item, address, secret) = Self.queue.sync {
            guard let item = Self.expected.popFirst() else { fatalError("Petición de red inesperada") }
            return (item, Self.origin, Self.credential)
        }
        let method = item.path == "status" ? "GET" : "POST"
        let key = item.path == "status" ? nil : (item.path == "pair" ? pin : secret)
        precondition(request.url?.absoluteString == address + "/api/" + item.path)
        precondition(request.httpMethod == method)
        precondition(request.value(forHTTPHeaderField: "Origin") == address)
        precondition(request.value(forHTTPHeaderField: "X-Codol") == key)
        precondition(request.value(forHTTPHeaderField: "Cookie") == nil)
        precondition(request.value(forHTTPHeaderField: "Authorization") == nil)
        if item.path == "settings" {
            precondition(request.value(forHTTPHeaderField: "Content-Type") == "application/json")
            var body = request.httpBody ?? Data()
            if let stream = request.httpBodyStream {
                stream.open()
                defer { stream.close() }
                var buffer = [UInt8](repeating: 0, count: 512)
                let n = stream.read(&buffer, maxLength: 512)
                precondition(n > 0)
                body = Data(buffer.prefix(n))
            }
            precondition((try? JSONDecoder().decode(PanelSettings.self, from: body)) == edits)
        } else { precondition(request.httpBody == nil) }
        var headers = ["Content-Type": "application/json; charset=utf-8", "Set-Cookie": "test=1; Path=/"]
        if item.code == 307 { headers["Location"] = address + "/forbidden" }
        let response = HTTPURLResponse(url: request.url!, statusCode: item.code,
                                       httpVersion: "HTTP/1.1", headerFields: headers)!
        if item.code == 307 {
            var next = request
            next.url = URL(string: address + "/forbidden")!
            client?.urlProtocol(self, wasRedirectedTo: next, redirectResponse: response)
        }
        client?.urlProtocol(self, didReceive: response, cacheStoragePolicy: .notAllowed)
        client?.urlProtocol(self, didLoad: Data(item.response.utf8))
        client?.urlProtocolDidFinishLoading(self)
    }
}

private func expect<T>(_ error: PanelError, _ operation: () async throws -> T) async throws {
    do { _ = try await operation(); fatalError("Se esperaba un rechazo") }
    catch let actual as PanelError {
        precondition(actual == error, "Se esperaba \(error) y llegó \(actual)")
        precondition(!actual.localizedDescription.contains(pin) && !actual.localizedDescription.contains(token))
    }
}

@main struct PanelClientTests {
    static func main() async throws {
        _ = try PanelClient(address: "http://codol.local/")
        for invalid in ["https://codol.local", "http://codol.local:8080", "http://codol.local@localhost",
                        "http://codol.local/other", "http://codol.local?x", "http://codol.local#x",
                        "http://127.0.0.1", "http://127.0.0.1:0", "http://127.0.0.1:65536",
                        "http://127.0.0.1:1234@host", "http://localhost:1234", "http://192.168.1.1"] {
            try await expect(.address) { try PanelClient(address: invalid) }
        }
        let error = #"{"error":"\#(pin) \#(token)"}"#
        let address = "http://127.0.0.1:50671"
        Fixture.start([
            Exchange("pair", error, 403), Exchange("pair", error, 401), Exchange("pair", error, 429),
            Exchange("pair", error, 307), Exchange("pair", #"{"token":"bogus"}"#),
            Exchange("pair", paired), Exchange("status", "{}"), Exchange("logout", ok),
            Exchange("pair", paired), Exchange("status", status()),
            Exchange("status", status(extra: #","canLift":false,"battery":54"#)),
            Exchange("settings", ok), Exchange("status", status(brightness: 76, extra: #","battery":-1"#)),
            Exchange("settings", ok), Exchange("status", status()), Exchange("logout", ok),
            Exchange("pair", paired), Exchange("status", status()), Exchange("settings", error, 401),
            Exchange("pair", paired), Exchange("status", status(seconds: 0)),
            Exchange("pair", paired), Exchange("status", status(seconds: 1)),
            Exchange("status", status(seconds: 600))
        ], address: address, key: token)
        let client = try PanelClient(address: address + "/", protocolClass: Fixture.self)
        try await expect(.unpaired) { try await client.read() }
        for bad in ["12345", "０１２３４５", "1234\r\n"] {
            try await expect(.invalidPIN) { try await client.pair(pin: bad) }
        }
        for error in [PanelError.rejectedPIN, .rejectedPIN, .locked, .denied, .badResponse, .badResponse] {
            try await expect(error) { try await client.pair(pin: pin) }
        }
        let first = try await client.pair(pin: pin)
        precondition(first.sim && first.battery == nil && first.canLift == nil)
        let next = try await client.read()
        precondition(next.battery == 54 && next.canLift == false)
        var invalid = edits
        invalid.lift = true
        try await expect(.settings) { try await client.save(invalid) }
        invalid = edits
        invalid.brightness = 4
        try await expect(.settings) { try await client.save(invalid) }
        let saved = try await client.save(edits)
        precondition(saved.settings == edits && saved.battery == nil)
        try await expect(.notConfirmed) { try await client.save(edits) }
        await client.logout()
        try await expect(.unpaired) { try await client.read() }
        _ = try await client.pair(pin: pin)
        try await expect(.expired) { try await client.save(edits) }
        try await expect(.expired) { try await client.pair(pin: pin) }
        _ = try await client.pair(pin: pin)
        _ = try await client.read()
        try await Task.sleep(for: .milliseconds(1100))
        try await expect(.expired) { try await client.read() }
        await client.logout()
        Fixture.finish()
        let firmware = "http://codol.local"
        let boardToken = String(repeating: "bc", count: 16)
        let ack = #"{"token":"\#(boardToken)"}"#
        let real = status(extra: #","canLift":true,"battery":0"#)
            .replacingOccurrences(of: #""sim":true"#, with: #""sim":false"#)
        Fixture.start([Exchange("pair", ack), Exchange("status", real), Exchange("logout", ok)],
                      address: firmware, key: boardToken)
        let board = try PanelClient(address: firmware, protocolClass: Fixture.self)
        let actual = try await board.pair(pin: pin)
        precondition(!actual.sim && actual.battery == 0 && actual.canLift == true)
        await board.logout()
        Fixture.finish()
        print("Panel OK · orígenes, PIN, redirecciones, batería opcional, lectura, ajustes, cierre y caducidad sin sondeo.")
    }
}
