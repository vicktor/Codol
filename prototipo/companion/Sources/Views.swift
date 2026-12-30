import SwiftUI

private typealias ViewState = SwiftUI.State
private enum SectionID: String, CaseIterable {
    case home = "Còdol", inbox = "Avisos", weather = "Tiempo", privacy = "Filtros", panel = "Dispositivo"
    var symbol: String {
        switch self {
        case .home: "circle.circle.fill"
        case .inbox: "tray.full.fill"
        case .weather: "cloud.sun.fill"
        case .privacy: "slider.horizontal.3"
        case .panel: "antenna.radiowaves.left.and.right"
        }
    }
}

private struct IconTile: View {
    let channel: Channel
    var body: some View {
        Image(systemName:channel.glyph).font(.system(size: 17,weight:.medium))
            .foregroundStyle(channel.tint).frame(width: 38,height: 38)
            .background(channel.tint.opacity(0.13), in: RoundedRectangle(cornerRadius: 13))
    }
}

struct CompanionView: View {
    @StateObject private var weather = WeatherStore()
    @StateObject private var device = DeviceStore()
    @ViewState private var inbox = DemoInbox()
    @ViewState private var tab = SectionID.home
    @ViewState private var text = ""
    @ViewState private var query = ""
    @Environment(\.scenePhase) private var phase

    var body: some View {
        GeometryReader { area in
            VStack(spacing: 0) {
                ScrollView {
                    VStack(alignment:.leading,spacing:14) {
                        header
                        switch tab {
                        case .home: home(min(319,area.size.width - 55, max(260,area.size.height * 0.435)))
                        case .inbox: archive
                        case .weather: WeatherPage(model:weather)
                        case .privacy: privacy
                        case .panel: DeviceView(store: device)
                        }
                    }.frame(maxWidth: 514).padding(.horizontal,20).padding(.top,18).padding(.bottom,26)
                        .frame(maxWidth:.infinity)
                }.id(tab)
                navigation
            }.background {
                Ink.base.ignoresSafeArea()
                RadialGradient(colors: [Color(red:0.11,green:0.22,blue:0.31).opacity(0.52), .clear],
                               center:UnitPoint(x:0.5,y:0.23), startRadius:2, endRadius:315)
                    .ignoresSafeArea()
            }
        }
        .fontDesign(.rounded).preferredColorScheme(.dark).tint(Ink.mint)
        .onChange(of:phase) { _, active in
            if active == .background { inbox.resetFocus(); text = ""; query = "" }
        }
        .onChange(of:inbox.screen) { _, screen in if screen != .compose { text = "" } }
    }
    private var header: some View {
        HStack {
            Text(tab == .home ? "Mi Còdol" : tab.rawValue).font(.system(size:30,weight:.bold, design:.rounded))
                .tracking(-0.9).minimumScaleFactor(0.75).lineLimit(1)
            Spacer()
            if tab == .weather {
                Button { weather.load(manual:true) } label: {
                    Label("Actualizar", systemImage:"arrow.clockwise").font(.system(size:14,weight:.semibold)).foregroundStyle(Ink.mint).frame(minHeight: 40)
                }.buttonStyle(.plain).disabled(weather.loading)
            } else if tab != .panel {
                Label("Demo",systemImage:"play.circle.fill")
                    .font(.system(size:13,weight:.semibold)).foregroundStyle(Ink.amber)
                    .padding(.horizontal,12).padding(.vertical,7)
                    .background(Ink.amber.opacity(0.10),in:Capsule())
            }
        }
    }
    private var navigation: some View {
        HStack(spacing: 0) {
            ForEach(SectionID.allCases, id:\.self) { item in
                Button {
                    if tab != item { inbox.resetFocus(); text = ""; query = ""; tab = item }
                } label: {
                    VStack(spacing: 5) {
                        Image(systemName:item.symbol).font(.system(size:20,weight:.medium)).frame(height:24)
                        Text(item.rawValue).font(.system(size:12,weight:.semibold)).lineLimit(1).minimumScaleFactor(0.78)
                    }.frame(maxWidth:.infinity,minHeight:54)
                        .foregroundStyle(tab == item ? Ink.mint : Ink.soft)
                        .contentShape(Rectangle())
                }.buttonStyle(.plain)
                 .accessibilityAddTraits(tab == item ? .isSelected : [])
            }
        }.padding(.horizontal,5).padding(.vertical,7)
            .background(Color(red:0.065,green:0.10,blue:0.17).ignoresSafeArea())
            .overlay(alignment:.top) { Divider().opacity(0.45) }
    }
    @ViewBuilder private func home(_ size: CGFloat) -> some View {
        VStack(spacing: 8) {
            Dial(inbox: $inbox,size:size).padding(.top,1)
            if let n = inbox.current {
                if inbox.screen == .compose {
                    compose(n)
                } else if inbox.screen == .hidden {
                    carousel
                } else {
                    Button { inbox.resetFocus() } label: {
                        Label(inbox.screen == .done ? "Volver a los avisos" : "Ocultar aviso", systemImage: "eye.slash")
                            .font(.system(size:14,weight:.medium)).frame(height:38).contentShape(Rectangle())
                    }.buttonStyle(.plain).foregroundStyle(Ink.soft)
                }
            }
        }.frame(maxWidth:.infinity)
        if inbox.screen != .compose {
            HStack {
                Text("Avisos de prueba").font(.system(size:19,weight:.bold))
                Spacer()
                Button { inbox.resetFocus(); tab = .inbox } label: {
                    Text("Ver todos").font(.system(size:14,weight:.semibold)).frame(minHeight:25).contentShape(Rectangle())
                }.buttonStyle(.plain).foregroundStyle(Ink.mint)
            }
            if inbox.available.isEmpty { empty }
            else {
                rows(Array(inbox.available.prefix(2)))
                Text("Demo local sin mensajes ni envíos reales.")
                    .font(.system(size:13)).foregroundStyle(Ink.soft).fixedSize(horizontal:false,vertical:true)
            }
        }
    }
    private var carousel: some View {
        HStack(spacing:8) {
            arrow(-1)
            ForEach(inbox.available) { n in
                Capsule().fill(inbox.selectedID == n.id ? n.channel.tint : Ink.soft.opacity(0.25))
                    .frame(width:n.id == inbox.selectedID ? 21 : 7, height: 7)
            }
            arrow(1)
        }
    }
    private func arrow(_ delta: Int) -> some View {
        Button { inbox.step(delta) } label: {
            Image(systemName:delta == 1 ? "chevron.right" : "chevron.left").font(.system(size:14,weight:.bold))
                .foregroundStyle(Ink.soft).frame(width:46,height:40).contentShape(Rectangle())
        }.buttonStyle(.plain).disabled(inbox.available.count <= 1)
            .accessibilityLabel(delta == 1 ? "Aviso siguiente" : "Aviso anterior")
    }
    private func compose(_ n: Notice) -> some View {
        VStack(alignment:.leading,spacing:12) {
            TextField("Respuesta de prueba",text:$text,axis:.vertical)
                .textFieldStyle(.plain).font(.system(size:17)).lineLimit(1...4).padding(14)
                .background(Ink.base,in:RoundedRectangle(cornerRadius:13))
            HStack {
                Text("\(text.count) / \(DemoInbox.maxReply)").foregroundStyle(text.count > DemoInbox.maxReply ? Ink.amber : Ink.soft)
                Spacer()
                Button("Revisar") { inbox.review(text,for:n.id) }
                    .buttonStyle(.borderedProminent).controlSize(.large).tint(Ink.mint).foregroundStyle(Ink.base)
                    .disabled(text.count > DemoInbox.maxReply || text.trimmingCharacters(in:.whitespacesAndNewlines).isEmpty)
            }
        }.padding(16).background(Ink.panel,in:RoundedRectangle(cornerRadius:20))
    }
    private var archive: some View {
        VStack(alignment:.leading,spacing:15) {
            Text(inbox.unread == 1 ? "1 aviso sin abrir" : "\(inbox.unread) avisos sin abrir")
                .font(.system(size:16,weight:.medium)).foregroundStyle(Ink.soft)
            HStack {
                Image(systemName:"magnifyingglass").foregroundStyle(Ink.soft)
                TextField(inbox.concealed ? "Buscar por aplicación" : "Buscar avisos",text:$query).textFieldStyle(.plain)
                if !query.isEmpty {
                    Button { query = "" } label: { Image(systemName:"xmark.circle.fill") }.buttonStyle(.plain).accessibilityLabel("Borrar búsqueda")
                }
            }.font(.system(size:16)).padding(14).background(.white.opacity(0.07),in:RoundedRectangle(cornerRadius:16))
            let results = inbox.available.filter { n in
                let content = inbox.concealed ? n.channel.rawValue : [n.channel.rawValue,n.source,n.title].joined(separator:" ") + " " + n.pages.joined(separator:" ")
                return query.isEmpty || content.localizedCaseInsensitiveContains(query)
            }
            if inbox.available.isEmpty { empty }
            else if results.isEmpty { Text("No hay avisos que coincidan.").foregroundStyle(Ink.soft) }
            else { rows(results) }
            if !inbox.available.isEmpty { restart }
            Text("Toca un aviso para leerlo en el círculo. Solo los mensajes y correos de esta demo admiten respuesta.")
                .font(.system(size:14)).fixedSize(horizontal:false,vertical:true).foregroundStyle(Ink.soft)
        }
    }
    private var empty: some View {
        VStack(spacing:12) {
            Text(inbox.muted.count == Channel.allCases.count ? "Todas las aplicaciones están silenciadas." : "No quedan avisos visibles.")
                .font(.system(size:15)).foregroundStyle(Ink.soft)
            if inbox.muted.count == Channel.allCases.count {
                Button("Revisar filtros") { tab = .privacy }.buttonStyle(.bordered)
            } else { restart }
        }.padding(.vertical,10).frame(maxWidth:.infinity)
    }
    private var restart: some View {
        Button { inbox.replay(); query = "" } label: {
            Label("Reiniciar ejemplos",systemImage:"arrow.counterclockwise").font(.system(size:15,weight:.semibold)).padding(.vertical,10)
        }.buttonStyle(.plain).foregroundStyle(Ink.mint)
    }
    private func rows(_ list: [Notice]) -> some View {
        VStack(spacing:0) {
            ForEach(list) { n in
                Button {
                    inbox.select(n.id,reveal:true)
                    tab = .home
                    query = ""
                } label: {
                    HStack(spacing:12) {
                        IconTile(channel:n.channel)
                        VStack(alignment:.leading,spacing:4) {
                            HStack(spacing:6) {
                                Text(inbox.concealed ? n.channel.rawValue : n.source).font(.system(size:16,weight:.semibold))
                                if !inbox.opened.contains(n.id) { Circle().fill(n.channel.tint).frame(width:6,height:6) }
                            }
                            Text(inbox.answered.contains(n.id) ? "Respuesta simulada" : inbox.concealed ? "Contenido oculto" : n.title)
                                .font(.system(size:14)).foregroundStyle(Ink.soft).lineLimit(1)
                        }
                        Spacer(minLength:0)
                        Text(n.age).font(.system(size:13)).foregroundStyle(Ink.soft)
                        Image(systemName:"chevron.right").font(.system(size:11,weight:.bold)).foregroundStyle(Ink.soft.opacity(0.7))
                    }.padding(.horizontal,15).padding(.vertical,14).contentShape(Rectangle())
                }.buttonStyle(.plain)
                if n.id != list.last?.id { Divider().opacity(0.55).padding(.leading,66) }
            }
        }.background(Ink.panel,in:RoundedRectangle(cornerRadius:22))
    }
    private var privacy: some View {
        VStack(alignment:.leading,spacing:16) {
            VStack(alignment:.leading,spacing:10) {
                Toggle("Ocultar el contenido",isOn: Binding(get:{ inbox.concealed },set:{ inbox.conceal($0) }))
                    .font(.system(size:17,weight:.semibold))
                Text("Hasta que toques el aviso solo se verá la aplicación de origen. Cualquier persona que toque el círculo puede abrirlo.")
                    .font(.system(size:14)).foregroundStyle(Ink.soft).fixedSize(horizontal:false,vertical:true)
            }.padding(17).background(Ink.panel,in:RoundedRectangle(cornerRadius:20))
            Text("Aplicaciones visibles").font(.system(size:19,weight:.bold)).padding(.top,6)
            VStack(spacing:0) {
                ForEach(Channel.allCases) { ch in
                    HStack(spacing:12) {
                        IconTile(channel:ch)
                        Toggle(ch.rawValue,isOn:Binding(get:{ !inbox.muted.contains(ch) },set:{ inbox.mute(ch,!$0) }))
                            .font(.system(size:16,weight:.medium))
                    }.padding(.horizontal,16).padding(.vertical,12)
                    if ch != Channel.allCases.last { Divider().padding(.leading,66) }
                }
            }.background(Ink.panel,in:RoundedRectangle(cornerRadius:20))
            Text("Los filtros solo afectan a estos ejemplos y se reinician al cerrar la app. No cambian los permisos del teléfono.")
                .font(.system(size:14)).foregroundStyle(Ink.soft).fixedSize(horizontal:false,vertical:true)
        }.toggleStyle(.switch).tint(Ink.mint)
    }
}
