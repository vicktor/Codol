import SwiftUI

private struct WeatherSnapshot: Codable {
    let city: WeatherCity
    let report: Conditions
    let fetched: Date
}

// The location is a public city centre. Never request coordinates from the
// phone, wake the ESP32, or send credentials to a forecasting service.
@MainActor final class WeatherStore: ObservableObject {
    @Published private(set) var city = WeatherCity.barcelona
    @Published private(set) var report: Conditions?
    @Published private(set) var loading = false
    @Published private(set) var error = ""
    @Published private(set) var searching = false
    @Published private(set) var matches: [WeatherCity] = []
    @Published private(set) var lookupMessage = ""
    private let cacheKey = "weather.last.v1"
    private var forecastTask: Task<Void, Never>?
    private var searchTask: Task<Void, Never>?
    private var lastSuccess = Date.distantPast
    private var lastAttempt = Date.distantPast
    private static let refresh: TimeInterval = 15*60

    init() {
        if let bytes = UserDefaults.standard.data(forKey: cacheKey),
           let old = try? JSONDecoder().decode(WeatherSnapshot.self, from: bytes) {
            city = old.city
            if (0...86400).contains(Date().timeIntervalSince(old.fetched)) {
                report = old.report
                lastSuccess = old.fetched
            }
        }
    }

    func choose(_ location: WeatherCity) {
        clearSearch()
        if city.id != location.id {
            forecastTask?.cancel()
            loading = false
            city = location
            report = nil
            lastSuccess = .distantPast
            UserDefaults.standard.removeObject(forKey:cacheKey)
        }
        load(manual:true)
    }

    func load(manual: Bool = false) {
        guard !loading else { return }
        let now = Date()
        if !manual && ((0..<Self.refresh).contains(now.timeIntervalSince(lastSuccess)) ||
                       (0..<120).contains(now.timeIntervalSince(lastAttempt))) { return }
        let location = city
        lastAttempt = now
        error = ""
        loading = true
        forecastTask = Task { [weak self] in
            do {
                let latest = try await WeatherClient.forecast(location)
                guard !Task.isCancelled, let self, self.city.id == location.id else { return }
                self.report = latest
                self.loading = false
                self.lastSuccess = Date()
                let result = WeatherSnapshot(city:location, report:latest, fetched:self.lastSuccess)
                if let data = try? JSONEncoder().encode(result) {
                    UserDefaults.standard.set(data, forKey:self.cacheKey)
                }
            } catch {
                guard !Task.isCancelled, let self else { return }
                self.loading = false
                self.error = error.localizedDescription
            }
        }
    }

    func clearSearch() {
        searchTask?.cancel()
        searching = false
        matches = []
        lookupMessage = ""
    }

    func search(_ text: String) {
        clearSearch()
        let input = text.trimmingCharacters(in:.whitespacesAndNewlines)
        guard (2...100).contains(input.count) else { lookupMessage = "Escribe el nombre de una ciudad."; return }
        searching = true
        searchTask = Task { [weak self] in
            do {
                let choices = try await WeatherClient.search(input)
                guard !Task.isCancelled, let self else { return }
                self.matches = choices
                if choices.isEmpty { self.lookupMessage = "No encuentro esa ciudad. Prueba otro nombre." }
                self.searching = false
            } catch {
                guard !Task.isCancelled, let self else { return }
                self.searching = false
                self.lookupMessage = error.localizedDescription
            }
        }
    }
}

private struct Sky {
    let label, icon: String
    init(_ code: Int, _ day: Bool) {
        switch code {
        case 0: (label,icon) = ("Despejado", day ? "sun.max.fill" : "moon.stars.fill")
        case 1: (label,icon) = ("Casi despejado",day ? "cloud.sun.fill" : "cloud.moon.fill")
        case 2: (label,icon) = ("Nubes y claros",day ? "cloud.sun.fill" : "cloud.moon.fill")
        case 3: (label,icon) = ("Cubierto","cloud.fill")
        case 45,48: (label,icon) = ("Niebla","cloud.fog.fill")
        case 51...55: (label,icon) = ("Llovizna","cloud.drizzle.fill")
        case 56,57,66,67: (label,icon) = ("Lluvia helada","cloud.sleet.fill")
        case 61,63: (label,icon) = ("Lluvia","cloud.rain.fill")
        case 65: (label,icon) = ("Lluvia fuerte","cloud.heavyrain.fill")
        case 71...77,85,86: (label,icon) = ("Nieve","cloud.snow.fill")
        case 80...82: (label,icon) = ("Chubascos","cloud.rain.fill")
        case 95...99: (label,icon) = ("Tormenta","cloud.bolt.rain.fill")
        default: (label,icon) = ("Sin descripción","thermometer")
        }
    }
}

extension Conditions {
    var thermal: String {
        switch feels {
        case ..<5: "Mucho frío"
        case ..<12: "Frío"
        case ..<18: "Fresco"
        case ..<25: "Templado"
        case ..<32: "Calor"
        default: "Mucho calor"
        }
    }

    var tone: Color { feels < 12 ? Ink.blue : feels >= 25 ? Ink.amber : Ink.mint }

    func clock(_ moment: Date, date: Bool = false) -> String {
        let f = DateFormatter()
        f.locale = Locale(identifier:"es_ES")
        f.timeZone = TimeZone(identifier:zone) ?? TimeZone(secondsFromGMT:0)
        f.dateFormat = date ? "d MMM · HH:mm" : "HH:mm"
        return f.string(from:moment)
    }
}

private typealias WeatherState = SwiftUI.State
struct WeatherPage: View {
    @ObservedObject var model: WeatherStore
    @Environment(\.scenePhase) private var phase
    @WeatherState private var preview = WeatherPreview.live
    @WeatherState private var moving = true
    @Environment(\.accessibilityReduceMotion) private var reduced
    @WeatherState private var finder = false
    @WeatherState private var query = ""

    var body: some View {
        VStack(alignment:.leading,spacing:16) {
            Button {
                finder.toggle()
                query = ""
                model.clearSearch()
            } label: {
                HStack(spacing:8) {
                    Image(systemName:"mappin.and.ellipse").foregroundStyle(Ink.mint)
                    Text(model.city.name).lineLimit(1).font(.system(size:21,weight:.semibold))
                    Spacer()
                    Text(finder ? "Cerrar" : "Cambiar ciudad").font(.system(size:14,weight:.semibold)).foregroundStyle(Ink.mint)
                }.frame(minHeight:36).contentShape(Rectangle())
            }.buttonStyle(.plain)
            if finder { searchForm }
            if model.loading {
                HStack { ProgressView().controlSize(.small); Text("Consultando el tiempo…").foregroundStyle(Ink.soft) }
            }
            if !model.error.isEmpty {
                Label(model.error,systemImage:"exclamationmark.triangle").font(.system(size:14)).foregroundStyle(Ink.amber).fixedSize(horizontal:false,vertical:true)
            }
            skyScene
            if let report = model.report {
                reportView(report)
            }
            VStack(alignment:.leading,spacing:7) {
                Text("Estimación por ciudad. Se actualiza cada 15 min con esta vista abierta, sin usar el GPS ni despertar la placa.").fixedSize(horizontal:false, vertical:true)
                HStack(spacing:5) {
                    Text("Datos de")
                    Link("Open-Meteo", destination:URL(string:"https://open-meteo.com/")!)
                    Text("·")
                    Link("GeoNames",destination:URL(string:"https://www.geonames.org/")!)
                }
            }.font(.system(size:13)).foregroundStyle(Ink.soft).fixedSize(horizontal:false,vertical:true)
        }
        .task(id:phase == .active) {
            guard phase == .active else { return }
            while !Task.isCancelled {
                model.load()
                do { try await Task.sleep(for:.seconds(60)) } catch { return }
            }
        }
    }

    private var searchForm: some View {
        VStack(alignment:.leading,spacing:12) {
            HStack {
                TextField("Ciudad o municipio",text:$query).textFieldStyle(.plain)
                    .font(.system(size:16)).onSubmit { model.search(query) }
                    .onChange(of:query) { _,_ in model.clearSearch() }
                Button("Buscar") { model.search(query) }.buttonStyle(.plain).foregroundStyle(Ink.mint)
            }.padding(13).background(Ink.base,in:RoundedRectangle(cornerRadius:12))
            if model.searching { ProgressView().controlSize(.small) }
            if !model.lookupMessage.isEmpty { Text(model.lookupMessage).foregroundStyle(Ink.amber) }
            ForEach(model.matches) { city in
                Button {
                    finder = false
                    preview = .live
                    model.choose(city)
                } label: {
                    VStack(alignment:.leading,spacing:3) {
                        Text(city.name).font(.system(size:16,weight:.semibold))
                        Text([city.region,city.country].filter{!$0.isEmpty}.joined(separator:" · ")).font(.system(size:13)).foregroundStyle(Ink.soft)
                    }.frame(maxWidth:.infinity,alignment:.leading).padding(.vertical,4).contentShape(Rectangle())
                }.buttonStyle(.plain)
            }
            Text("Al buscar, se envía el nombre de la ciudad a Open-Meteo.").font(.system(size:13)).foregroundStyle(Ink.soft)
        }.padding(14).background(Ink.panel,in:RoundedRectangle(cornerRadius:20))
    }

    private var skyScene: some View {
        let c = model.report
        let live = preview == .live
        let conditions = WeatherAppearance(c,preview)
        return VStack(spacing:12) {
            if live && c == nil {
                if !model.loading { Text("Puedes probar los efectos sin conexión.").foregroundStyle(Ink.soft) }
            } else {
                Circle().fill(Ink.panel)
                    .overlay { WeatherScene(appearance:conditions,animate:moving) }
                    .overlay {
                        LinearGradient(stops:[
                            .init(color:.clear,location:0.23),
                            .init(color:Ink.base.opacity(live ? 0.37 : 0.03),location:0.52),
                            .init(color:Ink.base.opacity(0.75),location:0.88)
                        ],startPoint:.top,endPoint:.bottom)
                    }
                    .overlay {
                        VStack(spacing:3) {
                            if live, let c {
                                Text("\(Int(c.temperature.rounded()))°")
                                    .font(.system(size:61,weight:.semibold,design:.rounded)).tracking(-2)
                                Text(Sky(c.code,c.day).label).font(.system(size:18,weight:.bold))
                                Text("\(c.thermal) · Sensación \(Int(c.feels.rounded()))°")
                                    .font(.system(size:15,weight:.medium))
                            } else {
                                Text("VISTA DE PRUEBA").font(.system(size:11,weight:.bold)).tracking(1.3)
                                Text(preview.rawValue).font(.system(size:25,weight:.bold))
                            }
                        }.lineLimit(1).minimumScaleFactor(0.73)
                            .foregroundStyle(.white).shadow(color:.black.opacity(0.52),radius:5,y:2)
                            .padding(.horizontal,39).padding(.top,live ? 61 : 118)
                    }
                    .clipShape(Circle())
                    .overlay(Circle().strokeBorder(.white.opacity(0.22),lineWidth:1))
                    .shadow(color:Ink.blue.opacity(0.11),radius:19)
                    .frame(maxWidth:312).frame(maxWidth:.infinity)
                    .accessibilityElement(children:.combine)
            }
            HStack(spacing:10) {
                if !live {
                    Button { preview = .live } label: {
                        Label("Volver al tiempo real",systemImage:"arrow.uturn.backward")
                    }.foregroundStyle(Ink.mint)
                } else {
                    Text("Probar el cielo").foregroundStyle(Ink.soft)
                }
                Spacer()
                if !reduced {
                    Button { moving.toggle() } label: {
                        Label(moving ? "Pausar" : "Animar",systemImage:moving ? "pause.fill" : "play.fill")
                            .foregroundStyle(Ink.mint).frame(minHeight:33).contentShape(Rectangle())
                    }
                } else { Text("Movimiento reducido").foregroundStyle(Ink.soft) }
            }.font(.system(size:14,weight:.semibold)).buttonStyle(.plain)
            LazyVGrid(columns:Array(repeating:GridItem(.flexible(minimum:20),spacing:6),count:4),spacing:7) {
                ForEach(WeatherPreview.allCases,id:\.self) { item in
                    Button { preview = item } label: {
                        HStack(spacing:4) {
                            Image(systemName:item.symbol).accessibilityHidden(true)
                            Text(item.rawValue)
                        }.font(.system(size:13,weight:.semibold)).lineLimit(1).minimumScaleFactor(0.73)
                            .foregroundStyle(preview == item ? Ink.base : .white)
                            .padding(.horizontal,4).frame(maxWidth:.infinity,minHeight:42)
                            .background(preview == item ? Ink.mint : Ink.panel,in:Capsule())
                            .contentShape(Capsule())
                    }.buttonStyle(.plain).accessibilityAddTraits(preview == item ? .isSelected : [])
                }
            }
            if !live, let c {
                Text("\(model.city.name) · \(Sky(c.code,c.day).label) · \(Int(c.temperature.rounded())) °C")
                    .font(.system(size:17,weight:.bold)).lineLimit(1).minimumScaleFactor(0.75).padding(.top,6)
            }
        }
    }

    @ViewBuilder private func reportView(_ c: Conditions) -> some View {
        let mm = c.rain.formatted(.number.locale(Locale(identifier:"es_ES")).precision(.fractionLength(0...2)))
        let humidity = "\(c.humidity) %"
        let wind = "\(Int(c.wind.rounded())) km/h"
        let mins = max(1,c.interval/60)
        let when = c.clock(c.time,date:true)
        TimelineView(.periodic(from:.now, by:60)) { date in
            let age = date.date.timeIntervalSince(c.time)
            let old = !model.error.isEmpty || !(-900...1800).contains(age)
            Label("\(old ? "Sin actualizar" : "Datos en hora local") · \(when)",systemImage:old ? "clock.badge.exclamationmark" : "clock")
                .font(.system(size:13,weight:.medium)).foregroundStyle(old ? Ink.amber : Ink.soft)
                .frame(maxWidth:.infinity)
        }
        HStack(spacing:8) {
            metric("Lluvia · \(mins) min", "\(mm) mm", "cloud.rain.fill", Ink.blue)
            metric("Humedad", humidity, "humidity.fill", Ink.mint)
            metric("Viento",wind,"wind",Ink.lilac)
        }
        if let high = c.high, let low = c.low {
            HStack {
                Text("Máx. y mín.").foregroundStyle(Ink.soft)
                Spacer()
                Label("\(Int(high.rounded())) °C",systemImage:"arrow.up").foregroundStyle(Ink.amber)
                Label("\(Int(low.rounded())) °C",systemImage:"arrow.down").foregroundStyle(Ink.blue)
            }.font(.system(size:16,weight:.semibold)).padding(.horizontal,4)
        }
        if !c.hours.isEmpty {
            Text("Previsión por horas").font(.system(size:19,weight:.bold))
            ScrollView(.horizontal,showsIndicators:false) {
                HStack(spacing:8) {
                    ForEach(c.hours,id:\.time) { point in
                        let icon = Sky(point.code,point.day)
                        VStack(spacing:8) {
                            Text(c.clock(point.time)).font(.system(size:13)).foregroundStyle(Ink.soft)
                            Image(systemName:icon.icon).symbolRenderingMode(.multicolor).font(.system(size:21))
                                .frame(height:24).accessibilityLabel(icon.label)
                            Text("\(Int(point.temperature.rounded()))°").font(.system(size:18,weight:.semibold))
                            Label(point.probability.map { "\($0)%" } ?? "—",systemImage:"drop.fill").font(.system(size:12)).foregroundStyle(Ink.blue)
                        }.frame(width:69,height:119).background(Ink.panel,in:RoundedRectangle(cornerRadius:17))
                    }
                }
            }
            Text("La gota indica la probabilidad de precipitación durante la hora anterior a cada marca.")
                .font(.system(size:13)).foregroundStyle(Ink.soft).fixedSize(horizontal:false,vertical:true)
        }
    }
    private func metric(_ name: String,_ value: String,_ icon: String,_ color: Color) -> some View {
        VStack(spacing:5) {
            Image(systemName:icon).font(.system(size:18)).foregroundStyle(color).frame(height:23)
            Text(value).font(.system(size:18,weight:.semibold))
            Text(name).font(.system(size:13)).foregroundStyle(Ink.soft)
        }.lineLimit(1).minimumScaleFactor(0.75).padding(.horizontal,4).frame(maxWidth:.infinity,minHeight:92)
            .background(Ink.panel,in:RoundedRectangle(cornerRadius:18))
    }
}
