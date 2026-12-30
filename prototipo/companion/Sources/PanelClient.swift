import Foundation

struct PanelSettings: Codable, Equatable, Sendable {
    var brightness, volume: Int
    var lift, gestures: Bool

    fileprivate var valid: Bool {
        (5...100).contains(brightness) && (0...100).contains(volume)
    }
}

struct PanelStatus: Decodable, Sendable {
    let sim, usb: Bool
    let version, stage: String
    let seconds: Int
    let canLift: Bool?
    let battery: Int?
    var settings: PanelSettings
}

extension PanelStatus {
    private enum Key: String, CodingKey {
        case sim, usb, version, stage, seconds, canLift, battery, locked
    }

    // Both panels send the four settings as top-level fields. The original
    // simulator doesn't report a battery or whether lift can be enabled.
    init(from decoder: Decoder) throws {
        let fields = try decoder.container(keyedBy: Key.self)
        if try fields.decodeIfPresent(Bool.self, forKey: .locked) == true { throw PanelError.locked }
        sim = try fields.decode(Bool.self, forKey: .sim)
        usb = try fields.decode(Bool.self, forKey: .usb)
        version = try fields.decode(String.self, forKey: .version)
        stage = try fields.decode(String.self, forKey: .stage)
        seconds = try fields.decode(Int.self, forKey: .seconds)
        canLift = try fields.decodeIfPresent(Bool.self, forKey: .canLift)
        battery = try fields.decodeIfPresent(Int.self, forKey: .battery).flatMap {
            (0...100).contains($0) ? $0 : nil
        }
        settings = try PanelSettings(from: decoder)
        guard settings.valid, canLift != false || !settings.lift,
              (0...600).contains(seconds), (1...31).contains(version.utf8.count),
              version.utf8.allSatisfy({ (48...57).contains($0) || $0 == 46 }),
              ["idle", "upload", "pending", "reboot", "error", "done"].contains(stage)
        else { throw PanelError.badResponse }
    }
}

enum PanelError: LocalizedError, Equatable {
    case address, invalidPIN, rejectedPIN, busy, locked, unpaired, expired
    case conflict, badResponse, settings, offline, denied, notConfirmed

    var errorDescription: String? {
        switch self {
        case .address:
            #if os(macOS)
            return "Usa http://codol.local o la dirección local que muestra el simulador del Mac."
            #else
            return "Usa http://codol.local en la misma red wifi que Còdol."
            #endif
        case .invalidPIN: return "Escribe las seis cifras que muestra Còdol."
        case .rejectedPIN: return "El PIN no coincide. Comprueba la pantalla de Còdol."
        case .busy: return "Espera a que termine la operación en curso."
        case .locked: return "PIN bloqueado. Cierra el panel en Còdol y vuelve a abrirlo."
        case .unpaired: return "Enlaza Còdol con el PIN de su pantalla."
        case .expired: return "La sesión ha terminado. Abre otra vez el panel con Còdol conectado por USB."
        case .conflict: return "Ya hay una sesión o una actualización en curso. Revisa la pantalla de Còdol."
        case .badResponse: return "La respuesta del panel de Còdol no es válida."
        case .settings: return "Revisa el brillo, el volumen y el ajuste de despertar al levantar."
        case .offline: return "No se pudo contactar con Còdol. Comprueba el panel y el acceso a la red local."
        case .denied: return "Còdol rechazó la solicitud."
        case .notConfirmed: return "No se pudieron confirmar los ajustes. Actualiza el estado antes de repetir."
        }
    }
}

// Keep X-Codol on the selected origin, even for a same-host redirect.
private final class PanelTransport: NSObject, URLSessionTaskDelegate {
    func urlSession(_ session: URLSession, task: URLSessionTask,
                    willPerformHTTPRedirection response: HTTPURLResponse,
                    newRequest request: URLRequest,
                    completionHandler: @escaping @Sendable (URLRequest?) -> Void) {
        completionHandler(nil)
    }
}

actor PanelClient {
    private let origin: String
    private let session: URLSession
    private var token: String?
    private var deadline: ContinuousClock.Instant?
    private var expiry: Task<Void, Never>?
    private var canLift: Bool?
    private var busy = false
    private var generation = 0

    init(address: String, protocolClass: URLProtocol.Type? = nil) throws {
        let input = address.trimmingCharacters(in: .whitespacesAndNewlines)
        let base = input.hasSuffix("/") ? String(input.dropLast()) : input
        if base != "http://codol.local" {
            #if os(macOS)
            let prefix = "http://127.0.0.1:"
            guard let port = UInt16(base.dropFirst(prefix.count)), port > 0,
                  base == prefix + String(port) else { throw PanelError.address }
            #else
            throw PanelError.address
            #endif
        }
        origin = base
        let config = URLSessionConfiguration.ephemeral
        if let protocolClass { config.protocolClasses = [protocolClass] }
        config.urlCache = nil
        config.urlCredentialStorage = nil
        config.httpCookieStorage = nil
        config.httpShouldSetCookies = false
        config.timeoutIntervalForRequest = 6.5
        config.timeoutIntervalForResource = 8
        config.waitsForConnectivity = false
        session = URLSession(configuration: config, delegate: PanelTransport(), delegateQueue: nil)
    }

    deinit {
        expiry?.cancel()
        session.invalidateAndCancel()
    }

    private func clear(expired: Bool = false) {
        generation += 1
        token = nil
        canLift = nil
        deadline = expired ? .now : nil
        expiry?.cancel()
        expiry = nil
    }

    private func requireToken() throws -> String {
        if let deadline, deadline <= .now {
            clear(expired: true)
            throw PanelError.expired
        }
        guard let token else { throw PanelError.unpaired }
        return token
    }

    // A single local timer forgets the credential, with no background requests.
    // Reading the panel can shorten the original session, never extend it.
    private func setDeadline(_ end: ContinuousClock.Instant) {
        if let deadline, deadline <= end { return }
        deadline = end
        expiry?.cancel()
        expiry = Task { [weak self] in
            do { try await Task.sleep(until: end, clock: .continuous) }
            catch { return }
            await self?.expire(ifCurrent: end)
        }
    }

    private func expire(ifCurrent end: ContinuousClock.Instant) {
        if deadline == end { clear(expired: true) }
    }

    private struct PairReply: Decodable { let token: String }
    private struct Acknowledgement: Decodable { let ok: Bool }

    func pair(pin: String) async throws -> PanelStatus {
        guard !busy else { throw PanelError.busy }
        guard pin.utf8.count == 6, pin.utf8.allSatisfy({ (48...57).contains($0) })
        else { throw PanelError.invalidPIN }
        if let deadline, deadline <= .now { clear() }
        guard token == nil else { throw PanelError.conflict }
        busy = true
        defer { busy = false }
        let current = generation
        let reply: PairReply = try await request("pair", key: pin)
        let key = reply.token
        // Firmware uses 16 hex-encoded bytes. The Mac uses 32 bytes in Base64.
        let valid = origin == "http://codol.local"
            ? key.utf8.count == 32 && key.utf8.allSatisfy { (48...57).contains($0) || (97...102).contains($0) }
            : key.utf8.count == 44 && Data(base64Encoded: key)?.count == 32
        guard valid else { throw PanelError.badResponse }
        guard current == generation else {
            await release(key)
            throw PanelError.expired
        }
        token = key
        deadline = nil
        do { return try await status() }
        catch {
            // A failed status read must not leave the only slot occupied.
            if token != nil { await logout() }
            throw error
        }
    }

    func read() async throws -> PanelStatus {
        guard !busy else { throw PanelError.busy }
        busy = true
        defer { busy = false }
        return try await status()
    }

    private func status() async throws -> PanelStatus {
        _ = try requireToken()
        let start = ContinuousClock.now
        let state: PanelStatus = try await request("status")
        _ = try requireToken() // logout or timeout while waiting
        let end = start.advanced(by: .seconds(state.seconds))
        guard state.usb, state.sim == (origin != "http://codol.local"), end > .now else {
            clear(expired: true)
            throw PanelError.expired
        }
        canLift = state.canLift
        setDeadline(end)
        return state
    }

    func save(_ value: PanelSettings) async throws -> PanelStatus {
        guard !busy else { throw PanelError.busy }
        let key = try requireToken()
        guard value.valid, canLift != false || !value.lift,
              let data = try? JSONEncoder().encode(value) else { throw PanelError.settings }
        busy = true
        defer { busy = false }
        let ack: Acknowledgement = try await request("settings", key: key, body: data)
        guard ack.ok else { throw PanelError.notConfirmed }
        let saved = try await status()
        guard saved.settings == value else { throw PanelError.notConfirmed }
        return saved
    }

    func logout() async {
        let key = try? requireToken()
        clear()
        if let key { await release(key) }
    }

    private func release(_ key: String) async {
        let _: Acknowledgement? = try? await request("logout", key: key)
    }

    private func request<Reply: Decodable>(_ path: String, key: String? = nil,
                                           body: Data? = nil) async throws -> Reply {
        guard let url = URL(string: origin + "/api/" + path) else { throw PanelError.address }
        var req = URLRequest(url: url, cachePolicy: .reloadIgnoringLocalCacheData)
        req.httpMethod = key == nil ? "GET" : "POST"
        req.setValue(origin, forHTTPHeaderField: "Origin")
        req.setValue(key, forHTTPHeaderField: "X-Codol")
        if let body {
            req.httpBody = body
            req.setValue("application/json", forHTTPHeaderField: "Content-Type")
        }
        do {
            let (bytes, response) = try await session.bytes(for: req)
            defer { bytes.task.cancel() }
            guard let http = response as? HTTPURLResponse, http.url == url else { throw PanelError.badResponse }
            switch http.statusCode {
            case 200: break
            case 401, 403:
                if path == "pair" { throw PanelError.rejectedPIN }
                throw PanelError.expired
            case 409: throw PanelError.conflict
            case 429: throw PanelError.locked
            default: throw PanelError.denied
            }
            guard http.mimeType == "application/json" else { throw PanelError.badResponse }
            var data = Data()
            for try await byte in bytes {
                guard data.count < 4096 else { throw PanelError.badResponse }
                data.append(byte)
            }
            return try JSONDecoder().decode(Reply.self, from: data)
        } catch let error as PanelError {
            if path != "logout", error == .expired || error == .locked { clear(expired: true) }
            throw error
        } catch is DecodingError {
            throw PanelError.badResponse
        } catch {
            // Never surface URLs, headers or response text to the UI.
            throw PanelError.offline
        }
    }
}
