import Foundation

struct WeatherCity: Codable, Hashable, Identifiable, Sendable {
    let id: Int
    let name, region, country: String
    let latitude, longitude: Double

    // GeoNames city centre, independent of the phone's location.
    static let barcelona = WeatherCity(id: 3128760, name: "Barcelona", region: "Cataluña",
                                       country: "España", latitude: 41.38879, longitude: 2.15899)

    fileprivate var valid: Bool {
        id > 0 && !name.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty &&
        (-90...90).contains(latitude) && (-180...180).contains(longitude)
    }
}

struct Conditions: Codable, Sendable {
    let time: Date
    let zone: String
    let interval: Int  // Seconds preceding time over which rain (mm) accumulated.
    let temperature, feels, rain, wind: Double
    let humidity, code: Int
    let day: Bool
    let high, low: Double?
    let hours: [WeatherHour]
}

struct WeatherHour: Codable, Sendable {
    let time: Date
    let temperature: Double
    let probability: Int?
    let code: Int
    let day: Bool
}

enum WeatherError: LocalizedError, Equatable {
    case city, unavailable, timeout, rateLimit, invalidData

    var errorDescription: String? {
        switch self {
        case .city: return "Revisa el nombre de la localidad o elige otra de la lista."
        case .unavailable: return "No se pudo contactar con Open-Meteo. Comprueba tu conexión."
        case .timeout: return "Open-Meteo ha tardado demasiado en responder. Prueba más tarde."
        case .rateLimit: return "Se ha alcanzado el límite de consultas de Open-Meteo. Prueba más tarde."
        case .invalidData: return "Open-Meteo no ha devuelto datos válidos para esta localidad."
        }
    }
}

private final class WeatherTransport: NSObject, URLSessionTaskDelegate {
    func urlSession(_ session: URLSession, task: URLSessionTask,
                    willPerformHTTPRedirection response: HTTPURLResponse,
                    newRequest request: URLRequest,
                    completionHandler: @escaping @Sendable (URLRequest?) -> Void) {
        completionHandler(nil)
    }
}

enum WeatherClient {
    private static let session: URLSession = {
        let config = URLSessionConfiguration.ephemeral
        config.timeoutIntervalForRequest = 8
        config.timeoutIntervalForResource = 12
        config.waitsForConnectivity = false
        config.urlCache = nil
        config.httpCookieStorage = nil
        config.httpShouldSetCookies = false
        config.urlCredentialStorage = nil
        return URLSession(configuration: config, delegate: WeatherTransport(), delegateQueue: nil)
    }()

    static func search(_ city: String) async throws -> [WeatherCity] {
        try await search(city, using: session)
    }

    static func forecast(_ city: WeatherCity) async throws -> Conditions {
        try await forecast(city, using: session)
    }

    // https://open-meteo.com/en/docs/geocoding-api
    private struct Locations: Decodable {
        struct Place: Decodable {
            let id: Int
            let name: String
            let admin1, country: String?
            let latitude, longitude: Double
        }
        let results: [Place]?
    }

    static func search(_ city: String, using session: URLSession) async throws -> [WeatherCity] {
        let name = city.trimmingCharacters(in: .whitespacesAndNewlines)
        guard name.count >= 2 else { return [] }
        guard name.utf8.count <= 256, name.rangeOfCharacter(from: .controlCharacters) == nil
        else { throw WeatherError.city }
        let places: Locations = try await get("https://geocoding-api.open-meteo.com/v1/search", [
            "name": name, "language": "es", "count": "8", "format": "json"
        ], using: session)
        var ids = Set<Int>()
        return (places.results ?? []).prefix(8).compactMap { place in
            let result = WeatherCity(id: place.id, name: place.name, region: place.admin1 ?? "",
                                     country: place.country ?? "", latitude: place.latitude,
                                     longitude: place.longitude)
            return result.valid && ids.insert(result.id).inserted ? result : nil
        }
    }

    // https://open-meteo.com/en/docs
    static func forecast(_ city: WeatherCity, using session: URLSession) async throws -> Conditions {
        guard city.valid else { throw WeatherError.city }
        // Two local days cover the next eight hours even at 23:59.
        let response: Forecast = try await get("https://api.open-meteo.com/v1/forecast", [
            "latitude": String(city.latitude), "longitude": String(city.longitude),
            "timezone": "auto", "timeformat": "unixtime", "forecast_days": "2",
            "temperature_unit": "celsius", "wind_speed_unit": "kmh", "precipitation_unit": "mm",
            "current": "temperature_2m,apparent_temperature,relative_humidity_2m,rain,showers,wind_speed_10m,weather_code,is_day",
            "hourly": "temperature_2m,precipitation_probability,weather_code,is_day",
            "daily": "temperature_2m_max,temperature_2m_min"
        ], using: session)
        return try response.conditions()
    }

    private static func get<T: Decodable>(_ endpoint: String, _ query: [String: String],
                                          using session: URLSession) async throws -> T {
        guard var parts = URLComponents(string: endpoint) else { throw WeatherError.city }
        parts.queryItems = query.map { URLQueryItem(name: $0.key, value: $0.value) }
        parts.percentEncodedQuery = parts.percentEncodedQuery?.replacingOccurrences(of: "+", with: "%2B")
        guard let url = parts.url else { throw WeatherError.city }
        do {
            try Task.checkCancellation()
            let (bytes, response) = try await session.bytes(from: url)
            defer { bytes.task.cancel() }
            guard let http = response as? HTTPURLResponse, http.url == url else { throw WeatherError.invalidData }
            switch http.statusCode {
            case 200: break
            case 429: throw WeatherError.rateLimit
            case 400: throw WeatherError.city
            default: throw WeatherError.unavailable
            }
            var data = Data()
            for try await byte in bytes {
                guard data.count < 65536 else { throw WeatherError.invalidData }
                data.append(byte)
            }
            try Task.checkCancellation()
            return try JSONDecoder().decode(T.self, from: data)
        } catch let error as WeatherError {
            throw error
        } catch is DecodingError {
            throw WeatherError.invalidData
        } catch {
            if Task.isCancelled || (error as? URLError)?.code == .cancelled { throw CancellationError() }
            if (error as? URLError)?.code == .timedOut { throw WeatherError.timeout }
            throw WeatherError.unavailable
        }
    }
}

private struct Forecast: Decodable {
    struct Current: Decodable {
        let time, interval, relative_humidity_2m, weather_code, is_day: Int
        let temperature_2m, apparent_temperature, rain, showers, wind_speed_10m: Double
    }
    struct Hourly: Decodable {
        let time: [Int]
        let temperature_2m: [Double?]
        let precipitation_probability: [Int?]?
        let weather_code, is_day: [Int?]
    }
    struct Daily: Decodable {
        let time: [Int]
        let temperature_2m_max, temperature_2m_min: [Double?]?
    }
    let timezone: String
    let current: Current
    let hourly: Hourly
    let daily: Daily?

    func conditions() throws -> Conditions {
        let c = current, h = hourly
        let temperature = -150.0...150.0
        guard TimeZone(identifier: timezone) != nil, (1...86400).contains(c.interval),
              temperature.contains(c.temperature_2m), temperature.contains(c.apparent_temperature),
              (0...100).contains(c.relative_humidity_2m), (0...1).contains(c.is_day),
              (0...99).contains(c.weather_code), c.rain >= 0, c.showers >= 0, c.rain + c.showers <= 10_000,
              (0...1000).contains(c.wind_speed_10m), h.time.count == h.temperature_2m.count,
              h.time.count == h.weather_code.count, h.time.count == h.is_day.count,
              h.precipitation_probability == nil || h.precipitation_probability?.count == h.time.count
        else { throw WeatherError.invalidData }

        // Unix timestamps denote instants. No second UTC offset is applied, so
        // both occurrences of a repeated local hour survive a DST change.
        var hours: [WeatherHour] = []
        var previous = c.time
        for i in h.time.indices where h.time[i] > c.time {
            let timestamp = h.time[i]
            guard timestamp > previous else { throw WeatherError.invalidData }
            previous = timestamp
            guard let temp = h.temperature_2m[i], temperature.contains(temp),
                  let code = h.weather_code[i], (0...99).contains(code),
                  let day = h.is_day[i], (0...1).contains(day) else { continue }
            let probability = h.precipitation_probability?[i].flatMap { (0...100).contains($0) ? $0 : nil }
            hours.append(WeatherHour(time: Date(timeIntervalSince1970: Double(timestamp)),
                                     temperature: temp, probability: probability, code: code, day: day == 1))
            if hours.count == 8 { break }
        }
        guard hours.count >= 6 else { throw WeatherError.invalidData }
        // Daily timestamps are the API's local day boundaries. Never pick
        // tomorrow's extremes just because today's value was missing.
        var high, low: Double?
        if let d = daily, let index = d.time.lastIndex(where: { $0 <= c.time }) {
            if let values = d.temperature_2m_max, values.indices.contains(index),
               let value = values[index], temperature.contains(value) { high = value }
            if let values = d.temperature_2m_min, values.indices.contains(index),
               let value = values[index], temperature.contains(value) { low = value }
        }
        return Conditions(time: Date(timeIntervalSince1970: Double(c.time)), zone: timezone,
                          interval: c.interval, temperature: c.temperature_2m, feels: c.apparent_temperature,
                          rain: c.rain + c.showers, wind: c.wind_speed_10m, humidity: c.relative_humidity_2m,
                          code: c.weather_code, day: c.is_day == 1, high: high, low: low, hours: hours)
    }
}
