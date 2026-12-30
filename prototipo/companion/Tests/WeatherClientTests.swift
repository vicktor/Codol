import Foundation

// 23:30 in Madrid on the night the clocks go back. Both local 02:00
// samples must be retained, and the daily extremes must belong to Saturday.
private let report = """
{
  "timezone": "Europe/Madrid", "utc_offset_seconds": 7200,
  "current": {
    "time":1792877400, "interval":900, "temperature_2m":18.2,
    "apparent_temperature":17.4, "relative_humidity_2m":92, "weather_code":61,
    "is_day":0, "rain":0.5, "showers":0.25, "wind_speed_10m":11.1
  },
  "hourly": {
    "time":[1792875600,1792879200,1792882800,1792886400,1792890000,
            1792893600,1792897200,1792900800,1792904400,1792908000],
    "temperature_2m":[19,18,17,16,15,14,13,12,11,10],
    "precipitation_probability":[70,50,null,0,20,25,30,40,100,95],
    "weather_code":[61,61,2,2,1,1,2,3,80,95],
    "is_day":[0,0,0,0,0,0,0,0,1,1]
  },
  "daily": {
    "time":[1792792800,1792879200],
    "temperature_2m_max":[21,26], "temperature_2m_min":[11.2,12]
  }
}
"""

private let locations = """
{"results":[
  {"id":3128760,"name":"Barcelona","latitude":41.38879,"longitude":2.15899,
   "country":"España","admin1":"Cataluña"},
  {"id":3128760,"name":"Duplicado","latitude":41.38879,"longitude":2.15899},
  {"id":41,"name":"Sin región","latitude":0,"longitude":-45},
  {"id":42,"name":"Coordenadas erróneas","latitude":99,"longitude":0}
]}
"""

// Every request is intercepted before any DNS lookup. Validate both the
// privacy boundary and parameter names, even on requests that will fail.
private final class WeatherFixture: URLProtocol, @unchecked Sendable {
    private static let queue = DispatchQueue(label: "codol.tests.weather")
    nonisolated(unsafe) private static var pending: (String, Int)?

    static func send(_ body: String, code: Int = 200) {
        queue.sync {
            precondition(pending == nil)
            pending = (body, code)
        }
    }

    override class func canInit(with request: URLRequest) -> Bool { true }
    override class func canonicalRequest(for request: URLRequest) -> URLRequest { request }
    override func stopLoading() {}

    override func startLoading() {
        let (body, code) = Self.queue.sync {
            guard let item = Self.pending else { fatalError("Consulta de red inesperada") }
            Self.pending = nil
            return item
        }
        let url = request.url!
        let parts = URLComponents(url: url, resolvingAgainstBaseURL: false)!
        let query = Dictionary(uniqueKeysWithValues: parts.queryItems!.map { ($0.name, $0.value!) })
        precondition(url.scheme == "https" && request.httpMethod == "GET")
        precondition(request.value(forHTTPHeaderField: "Authorization") == nil && request.httpBody == nil)
        switch url.host {
        case "geocoding-api.open-meteo.com":
            precondition(url.path == "/v1/search")
            precondition(query == ["name":"L'Hospitalet + ç & Sol", "count":"8", "language":"es", "format":"json"])
            precondition(parts.percentEncodedQuery!.contains("%2B"))
        case "api.open-meteo.com":
            precondition(url.path == "/v1/forecast" && query.count == 11)
            precondition(query["latitude"] == "41.38879" && query["longitude"] == "2.15899")
            precondition(query["timeformat"] == "unixtime" && query["timezone"] == "auto")
            precondition(query["forecast_days"] == "2" && query["temperature_unit"] == "celsius")
            precondition(query["precipitation_unit"] == "mm" && query["wind_speed_unit"] == "kmh")
            precondition(query["current"] == "temperature_2m,apparent_temperature,relative_humidity_2m,rain,showers,wind_speed_10m,weather_code,is_day")
            precondition(query["hourly"] == "temperature_2m,precipitation_probability,weather_code,is_day")
            precondition(query["daily"] == "temperature_2m_max,temperature_2m_min")
        default: fatalError("Destino incorrecto")
        }
        if code == -1 {
            client?.urlProtocol(self, didFailWithError: URLError(.timedOut))
            return
        }
        let response = HTTPURLResponse(url: url, statusCode: code, httpVersion: nil,
                                       headerFields: ["Content-Type":"application/json"])!
        client?.urlProtocol(self, didReceive: response, cacheStoragePolicy: .notAllowed)
        client?.urlProtocol(self, didLoad: Data(body.utf8))
        client?.urlProtocolDidFinishLoading(self)
    }
}

@main struct WeatherClientTests {
    static func main() async throws {
        let config = URLSessionConfiguration.ephemeral
        config.protocolClasses = [WeatherFixture.self]
        let session = URLSession(configuration: config)
        defer { session.invalidateAndCancel() }

        let query = " L'Hospitalet + ç & Sol "
        let none = try await WeatherClient.search("x", using: session)
        precondition(none.isEmpty)
        WeatherFixture.send("{}")
        let missing = try await WeatherClient.search(query, using: session)
        precondition(missing.isEmpty)
        WeatherFixture.send(locations)
        let cities = try await WeatherClient.search(query, using: session)
        precondition(cities.count == 2 && cities[0] == .barcelona && cities[1].region.isEmpty)
        let bad = WeatherCity(id: 1, name: "Test", region: "", country: "", latitude: 0, longitude: 181)
        do {
            _ = try await WeatherClient.forecast(bad, using: session)
            fatalError("Se aceptaron coordenadas inválidas")
        } catch WeatherError.city {}

        WeatherFixture.send(report)
        let now = try await WeatherClient.forecast(cities[0], using: session)
        precondition(now.temperature == 18.2 && now.feels == 17.4 && now.humidity == 92)
        precondition(now.interval == 900 && now.rain == 0.75 && now.wind == 11.1)
        precondition(now.code == 61 && !now.day && now.high == 21 && now.low == 11.2)
        precondition(now.hours.count == 8 && now.hours[0].time.timeIntervalSince(now.time) == 1800)
        precondition(now.hours[0].probability == 50 && now.hours[1].probability == nil)
        precondition(now.hours[2].probability == 0 && now.hours[7].probability == 100)
        precondition(now.hours[7].day && now.hours[7].code == 80)
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = TimeZone(identifier: now.zone)!
        precondition(now.hours.map { calendar.component(.hour, from: $0.time) } == [0,1,2,2,3,4,5,6])
        let cached = try JSONDecoder().decode(Conditions.self, from: JSONEncoder().encode(now))
        precondition(cached.hours[3].time == now.hours[3].time && cached.rain == now.rain)

        WeatherFixture.send(report.replacingOccurrences(of: "[21,26]", with: "[null,26]")
            .replacingOccurrences(of: "18,17,16", with: "18,null,16")
            .replacingOccurrences(of: "1792877400", with: "1792879200"))
        let partial = try await WeatherClient.forecast(.barcelona, using: session)
        precondition(partial.hours.count == 7 && partial.hours[0].temperature == 16)
        precondition(partial.high == 26 && partial.low == 12)

        WeatherFixture.send(report.replacingOccurrences(of: "[21,26]", with: "[null,26]")
            .replacingOccurrences(of: "[11.2,12]", with: "[999,12]")
            .replacingOccurrences(of: "18,17,16", with: "18,151,16"))
        let limited = try await WeatherClient.forecast(.barcelona, using: session)
        precondition(limited.high == nil && limited.low == nil && limited.hours[1].temperature == 16)

        for (status, error) in [(429, WeatherError.rateLimit), (503, .unavailable),
                                (400, .city), (200, .invalidData), (-1, .timeout)] {
            WeatherFixture.send("ERROR_SIN_ECO", code: status)
            do {
                _ = try await WeatherClient.forecast(.barcelona, using: session)
                fatalError("Se esperaba un error")
            } catch let actual as WeatherError {
                precondition(actual == error && !actual.localizedDescription.contains("ERROR_SIN_ECO"))
            }
        }
        for (field, invalid) in [("18.2", "151"), ("17.4", "-151"), ("11.1", "1001"),
                                 ("0.5", "-1"), ("900", "0"), ("Europe/Madrid", "Invalid/Zone"),
                                 ("70,50,null", "70"), ("1792882800", "1792879200")] {
            WeatherFixture.send(report.replacingOccurrences(of: field, with: invalid))
            do {
                _ = try await WeatherClient.forecast(.barcelona, using: session)
                fatalError("Dato no rechazado \(field)")
            } catch WeatherError.invalidData {}
        }
        print("Tiempo OK · geocodificación, unidades, lluvia, medianoche, cambio horario, caché y errores sin red.")
    }
}
