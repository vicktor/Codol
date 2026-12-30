import SwiftUI
import ImageIO

enum Ink {
    static let base = Color(red: 0.039, green: 0.063, blue: 0.125)
    static let panel = Color(red: 0.09, green: 0.133, blue: 0.224)
    static let soft = Color(red: 0.69, green: 0.76, blue: 0.86)
    static let mint = Color(red: 0.44, green: 0.90, blue: 0.81)
    static let blue = Color(red: 0.48, green: 0.78, blue: 1)
    static let amber = Color(red: 1, green: 0.77, blue: 0.53)
    static let lilac = Color(red: 0.78, green: 0.68, blue: 1)
}
extension Channel {
    var tint: Color {
        switch self {
        case .message: Ink.mint
        case .mail: Ink.blue
        case .meeting: Ink.lilac
        case .delivery: Ink.amber
        }
    }
}

private struct Clip: Decodable {
    let ms, frames: [Int]
    struct Manifest: Decodable { let animations: [String: Clip] }
    static let clips: [String: Clip] = {
        guard let url = Bundle.main.url(forResource: "animaciones", withExtension: "json"),
              let data = try? Data(contentsOf: url),
              let all = try? JSONDecoder().decode(Manifest.self, from: data) else { return [:] }
        return all.animations
    }()
    static let cache = NSCache<NSString, CGImage>()
    static func image(_ name: String, _ index: Int) -> CGImage? {
        let key = "\(name)-\(index)" as NSString
        if let result = cache.object(forKey: key) { return result }
        guard let url = Bundle.main.url(forResource: name, withExtension: "png", subdirectory: "atlas"),
              let source = CGImageSourceCreateWithURL(url as CFURL, nil),
              let sheet = CGImageSourceCreateImageAtIndex(source, 0, nil),
              let frame = sheet.cropping(to: CGRect(x: index * sheet.height, y: 0, width: sheet.height, height: sheet.height)) else { return nil }
        cache.setObject(frame, forKey: key)
        return frame
    }
    func frame(_ time: Double) -> Int {
        let length = ms.reduce(0,+)
        var elapsed = Int(time*1000) % max(1,length + 1400)
        for (frame, duration) in zip(frames, ms) {
            if elapsed < duration { return frame }
            elapsed -= duration
        }
        return frames.last ?? 0
    }
}

struct Pelusa: View {
    let pose: String
    @Environment(\.accessibilityReduceMotion) var reduce
    @Environment(\.scenePhase) var phase
    var body: some View {
        TimelineView(.periodic(from: .now, by: reduce || phase != .active ? 3600 : 0.1)) { context in
            let i = reduce ? 0 : Clip.clips[pose]?.frame(context.date.timeIntervalSinceReferenceDate) ?? 0
            if let frame = Clip.image(pose, i) {
                Image(decorative: frame, scale: 1).resizable().scaledToFit()
            } else {
                Image(systemName: "pawprint.fill").resizable().scaledToFit().foregroundStyle(Ink.mint)
            }
        }.accessibilityHidden(true)
    }
}

// 466 logical pixels. The same geometry is used in the pocket and on the Mac.
struct Dial: View {
    @Binding var inbox: DemoInbox
    let size: CGFloat
    var accent: Color { inbox.current?.channel.tint ?? Ink.mint }
    private var halo: AngularGradient {
        AngularGradient(colors: [accent, Ink.blue, Ink.lilac, Ink.amber, accent], center: .center)
    }
    var body: some View {
        ZStack {
            Circle().fill(Color(red: 0.014, green: 0.026, blue: 0.06))
            Circle().inset(by: 11).stroke(halo, lineWidth: 29).blur(radius: 23).opacity(0.74)
            Circle().inset(by: 7).stroke(halo, lineWidth: 4).blur(radius: 3)
            if let note = inbox.current {
                content(note)
            } else {
                VStack(spacing: 10) {
                    Pelusa(pose: "respirar").frame(width: 174,height: 174)
                    Text("Todo al día").font(.system(size: 32, weight: .semibold))
                }
            }
        }
        .multilineTextAlignment(.center).foregroundStyle(.white)
        .frame(width:466, height:466).clipShape(Circle())
        .overlay(Circle().strokeBorder(.white.opacity(0.13), lineWidth: 2))
        .shadow(color: accent.opacity(0.14), radius: 32)
        .scaleEffect(size/466).frame(width: size, height: size)
        .buttonStyle(.plain)
        .gesture(DragGesture(minimumDistance: 30).onEnded { v in
            guard inbox.screen == .hidden, abs(v.translation.width) > abs(v.translation.height) else { return }
            inbox.step(v.translation.width < 0 ? 1 : -1)
        })
    }

    private func action(_ label: String, solid: Bool = false, width: CGFloat = 240, _ run: @escaping () -> Void) -> some View {
        Button(action: run) {
            Text(label).font(.system(size: 23, weight: .semibold)).lineLimit(1).minimumScaleFactor(0.76)
                .foregroundStyle(solid ? Ink.base : .white).padding(.horizontal, 12)
                .frame(width: width, height: 62)
                .background(solid ? accent : Color.white.opacity(0.13), in: Capsule())
                .contentShape(Capsule())
        }
    }
    private func name(_ value: String) -> some View {
        Text(value).font(.system(size: 25,weight: .bold)).foregroundStyle(accent).lineLimit(1)
            .minimumScaleFactor(0.8).frame(width: 291)
    }
    private func bodyText(_ value: String) -> some View {
        Text(value).font(.system(size: 28,weight: .medium, design: .rounded))
            .lineLimit(4).minimumScaleFactor(0.72).frame(width: 345, height: 128)
    }

    @ViewBuilder private func content(_ n: Notice) -> some View {
        switch inbox.screen {
        case .hidden:
            Button { inbox.read() } label: {
                VStack(spacing: 7) {
                    Label(n.channel.rawValue, systemImage: n.channel.glyph)
                        .font(.system(size: 23, weight: .bold)).foregroundStyle(accent)
                    Pelusa(pose: n.channel.pose).frame(width: 173, height: 173)
                    Text(inbox.concealed ? n.channel.headline : n.source)
                        .font(.system(size: 34, weight: .bold, design: .rounded)).lineLimit(1).minimumScaleFactor(0.75)
                    if !inbox.concealed {
                        Text(n.title).font(.system(size: 23)).foregroundStyle(Ink.soft).lineLimit(1)
                    }
                    Label("Toca para leer", systemImage: inbox.concealed ? "lock.fill" : "hand.tap.fill")
                        .font(.system(size: 22,weight: .semibold)).foregroundStyle(accent)
                        .padding(.horizontal, 22).frame(height: 52).background(accent.opacity(0.135),in:Capsule()).padding(.top, 5)
                }.frame(width: 344).frame(width:466,height:466).contentShape(Circle())
            }
        case .text(let page):
            VStack(spacing: 10) {
                name(n.source)
                if n.channel == .mail { Text(n.title).font(.system(size: 22, weight: .semibold)) }
                bodyText(n.pages[page])
                if n.pages.count > 1 {
                    HStack(spacing: 4) {
                        Button { inbox.read(page: max(0,page-1)) } label: { Image(systemName: "chevron.left").frame(width: 72,height: 54) }.disabled(page == 0)
                        Text("\(page+1) / \(n.pages.count)").monospacedDigit()
                        Button { inbox.read(page: min(n.pages.count-1,page+1)) } label: { Image(systemName: "chevron.right").frame(width: 72,height: 54) }.disabled(page+1 == n.pages.count)
                    }.font(.system(size: 22, weight: .semibold)).foregroundStyle(accent)
                }
                HStack(spacing: 10) {
                    action("Cerrar", width: 116) { inbox.resetFocus() }
                    if inbox.canReply {
                        action("Responder", solid: true, width: 164) { inbox.options() }
                    } else {
                        action("Quitar", solid: true, width: 125) { inbox.dismissCurrent() }
                    }
                }
            }
        case .choices:
            VStack(spacing: 10) {
                name("Para " + n.source)
                ForEach(n.suggestions, id: \.self) { text in
                    action(text, solid: true, width: 298) { inbox.review(text, for: n.id) }
                }
                action("Otra respuesta", width: 268) { inbox.compose() }
                Button("Cancelar") { inbox.read() }.font(.system(size: 23, weight: .semibold)).frame(height: 48)
            }
        case .compose:
            VStack(spacing: 9) {
                name("Para " + n.source)
                Pelusa(pose: "escuchar").frame(width: 135, height: 135)
                Text("Escribe tu respuesta").font(.system(size: 24,weight:.medium))
                action("Cancelar") { inbox.read() }
            }
        case .review:
            VStack(spacing: 14) {
                name("Para " + n.source)
                bodyText("«" + inbox.draft + "»")
                action("Simular envío", solid: true, width: 270) { inbox.confirmDemo(for: n.id) }
                action("Cancelar", width: 195) { inbox.read() }
            }
        case .done:
            Button { inbox.dismissCurrent() } label: {
                VStack(spacing: 8) {
                    Pelusa(pose: "exito").frame(width: 167,height: 167)
                    name("Envío simulado")
                    Text("No se ha enviado nada").font(.system(size: 22)).foregroundStyle(Ink.soft)
                    Text("Siguiente aviso").font(.system(size: 23,weight:.bold)).foregroundStyle(accent).padding(.top,12)
                }.frame(width:466, height:466).contentShape(Circle())
            }
        }
    }
}
