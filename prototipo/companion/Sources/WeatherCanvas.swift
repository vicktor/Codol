import SwiftUI

/// The caller owns the clock, circular mask and labels. Everything below
/// uses a 300-point coordinate system, including the cached cloud texture.
struct WeatherCanvas: View {
    let code: Int
    let day: Bool
    let time: Double
    let wind: Double
    let intensity: Double

    var body: some View {
        Canvas(opaque: true) { canvas, size in
            canvas.withCGContext { context in
                context.scaleBy(x: size.width / 300, y: size.height / 300)
                paint(context)
            }
        }
        .allowsHitTesting(false)
        .accessibilityHidden(true)
    }

    private var fog: Bool { (45...48).contains(code) }
    private var snow: Bool { (71...77).contains(code) || (85...86).contains(code) }
    private var storm: Bool { code >= 95 }
    private var rain: Bool { (51...67).contains(code) || (80...82).contains(code) || storm }
    private let light = CGPoint(x: 129, y: 73.5)

    private var palette: [Int] {
        if storm { return day ? [0x182940, 0x484e73, 0x8094ac] : [0x0c1128, 0x302a57, 0x596a97] }
        if fog { return day ? [0x71899d, 0xc3cfce, 0x738999] : [0x132339, 0x52667c, 0x33445a] }
        if snow { return day ? [0x325173, 0x789db9, 0xe7f5ff] : [0x0b162e, 0x27405f, 0x68819a] }
        if rain || code == 3 {
            return day ? [0x223952, 0x55758c, 0xb4ccd6] : [0x081329, 0x1e3755, 0x45607b]
        }
        return day ? [0x0b458d, 0x52ade9, 0xffe6c6] : [0x040d22, 0x142e62, 0x6b789a]
    }

    func paint(_ g: CGContext) {
        let overcast = rain || snow || code == 3
        if let sky = Self.gradient(palette.map { Self.tint($0) }) {
            g.drawLinearGradient(sky, start: .zero, end: CGPoint(x: 0, y: 300), options: [])
        }
        if !day && !overcast && !fog { stars(g) }
        if !storm {
            let beam = day ? 0xffebae : 0x87beff
            glow(g, light, 160, beam, overcast ? 0.24 : 0.53)
            if !overcast && !fog { orb(g) }
        }
        if fog {
            for i in 0..<7 {
                let k = CGFloat(i)
                clouds(g, y: -27 + k * 43, height: 110, speed: 0.35 + k * 0.13,
                       offset: k * 127, opacity: day ? 0.40 : 0.18)
            }
        } else if code > 0 {
            let alpha: CGFloat = day ? (storm ? 0.26 : rain ? 0.42 : snow ? 0.51 : 0.95) : 0.22
            if overcast {
                clouds(g, y: -100, height: 365, speed: 0.54, offset: 273, opacity: alpha * 0.70)
                clouds(g, y: -65, height: 280, speed: 0.78, offset: 96, opacity: alpha * 0.78)
            }
            clouds(g, y: code == 1 ? 117 : 6, height: 192, speed: 0.97,
                   offset: code == 2 ? 136 : 36, opacity: alpha * 0.68)
            clouds(g, y: code == 1 ? 182 : code == 2 ? 62 : 35,
                   height: 255, speed: 1.21, offset: 234, opacity: alpha)
        }
        if storm { lightning(g) }
        if snow || rain { precipitation(g) }
    }

    private func stars(_ g: CGContext) {
        for i in 0..<145 {
            let x = 300 * Self.noise(i), y = 244 * Self.noise(i + 201)
            let r = 0.25 + 0.68 * Self.noise(i + 441)
            let a = 0.48 + 0.24 * sin(time * 1.1 + x) + 0.17 * cos(time * 0.6 + y)
            if r > 0.85 { glow(g, CGPoint(x:x,y:y), 3.2, 0xb3dfff, a * 0.6) }
            g.setFillColor(Self.tint(0xe4f6ff, a))
            g.fillEllipse(in: CGRect(x:x-r, y:y-r, width:r*2, height:r*2))
        }
    }

    private func orb(_ g: CGContext) {
        let tone = day ? 0xffe191 : 0xc0e2ff
        let r: CGFloat = day ? 23 : 21
        glow(g, light, r * 3.4, tone, 0.70)
        glow(g, light, r * 1.5, 0xfffaeb, 0.88)
        g.saveGState()
        g.addEllipse(in: CGRect(x:light.x-r, y:light.y-r, width:r*2, height:r*2))
        g.clip()
        g.setFillColor(Self.tint(day ? 0xffedb5 : 0xa2c2d8))
        g.fill(CGRect(x:0,y:0,width:300,height:300))
        glow(g, CGPoint(x:light.x-4,y:light.y-4), r*1.5, 0xfffff7, 1)
        if !day {
            for i in 0..<70 {
                let x = light.x + 42 * Self.noise(i) - 21
                let y = light.y + 42 * Self.noise(i + 70) - 21
                glow(g, CGPoint(x:x,y:y), 1.5 + Self.noise(i + 140) * 5, 0x4f7794, 0.18)
            }
            glow(g, CGPoint(x:light.x+19,y:light.y+13), 36, 0x14305c, 0.72)
        }
        g.restoreGState()
    }

    private func clouds(_ g: CGContext, y: CGFloat, height: CGFloat, speed: CGFloat,
                        offset: CGFloat, opacity: CGFloat) {
        guard let texture = Self.vapor else { return }
        let width = max(354, height * 2)
        let shift = (offset + time * speed * (1.5 + wind * 12)) / width
        let start = (shift - floor(shift) - 1) * width
        g.saveGState()
        g.setAlpha(opacity)
        g.translateBy(x: 0, y: y+height)
        g.scaleBy(x: 1, y: -1)
        g.draw(texture, in: CGRect(x:start,y:0,width:width*2,height:height))
        g.restoreGState()
    }

    private func lightning(_ g: CGContext) {
        let phase = time.truncatingRemainder(dividingBy: 8.6)
        let strength = max(0, 1 - abs(phase) * 1.65)
        if strength <= 0 { return }
        let points = [CGPoint(x:182,y:-4), CGPoint(x:160,y:35), CGPoint(x:169,y:41),
                      CGPoint(x:151,y:57), CGPoint(x:162,y:56), CGPoint(x:130,y:92),
                      CGPoint(x:137,y:91), CGPoint(x:107,y:135)]
        glow(g, CGPoint(x:153,y:58), 99, 0xd1c9ff, 0.52 * strength)
        for width: CGFloat in [7, 3, 1] {
            g.setLineJoin(.round)
            g.setStrokeColor(Self.tint(0xe6e9ff, strength / width))
            g.setLineWidth(width)
            g.addLines(between: points)
            g.strokePath()
        }
    }

    private func precipitation(_ g: CGContext) {
        let amount = max(intensity, storm ? 0.75 : snow ? 0.48 : 0.06)
        let flakes = snow
        let count = Int(65 + amount * 172)
        g.setLineCap(.round)
        for i in 0..<count {
            let depth = Self.noise(i+709)
            let speed = (flakes ? 10.0 : 127.0) * (1 + depth * 2.5)
            let fall = (324 * Self.noise(i+305) + time * speed) / 324
            let y = 324 * (fall-floor(fall)) - 12
            var x = 324 * Self.noise(i) + time * speed * wind * (flakes ? 0.95 : 0.46)
            if flakes { x += 8 * sin(0.9 * time + Double(i)) }
            x -= floor(x / 324) * 324 + 12
            if flakes {
                let radius = 0.6 + depth * depth * 1.7
                g.setFillColor(Self.tint(0xfaffff, 0.35 + 0.6 * depth))
                g.fillEllipse(in:CGRect(x:x-radius,y:y-radius,width:radius*2,height:radius*2))
            } else {
                let length = 2.1 + (5 + 9 * amount) * depth
                g.setStrokeColor(Self.tint(0xd0eeff, 0.11 + 0.34 * depth))
                g.setLineWidth(0.40 + 0.62 * depth)
                g.move(to: CGPoint(x:x, y:y))
                g.addLine(to: CGPoint(x:x+length*wind*0.46, y:y+length))
                g.strokePath()
            }
        }
    }

    private static let rgb = CGColorSpaceCreateDeviceRGB()
    private static func tint(_ hex: Int, _ alpha: CGFloat = 1) -> CGColor {
        CGColor(red: CGFloat(hex >> 16) / 255, green: CGFloat(hex >> 8 & 255) / 255,
                blue: CGFloat(hex & 255) / 255, alpha: alpha)
    }

    private static func gradient(_ stops: [CGColor]) -> CGGradient? {
        CGGradient(colorsSpace: rgb, colors: stops as CFArray, locations: nil)
    }

    private func glow(_ g: CGContext, _ point: CGPoint, _ radius: CGFloat, _ color: Int, _ opacity: CGFloat) {
        let stops = [Self.tint(color,opacity), Self.tint(color,opacity*0.37), Self.tint(color,0)]
        guard let gradient = Self.gradient(stops) else { return }
        g.drawRadialGradient(gradient, startCenter: point, startRadius: 0, endCenter: point,
                             endRadius: radius, options: [])
    }

    private static func noise(_ index: Int) -> Double {
        var x = UInt32(truncatingIfNeeded: index) &+ 1
        x = (x ^ (x >> 16)) &* 0x7feb352d
        x = (x ^ (x >> 15)) &* 0x846ca68b
        return Double(x ^ (x >> 16)) / Double(UInt32.max)
    }

    // One tile shared across forecasts. Each octave wraps horizontally.
    // Cloud depth comes from sampling the density towards the light.
    private static let vapor: CGImage? = {
        let w = 320, h = 160
        var field = [Double](repeating: 0, count: w*h)
        var weight = 1.0
        for octave in 0..<6 {
            let n = 5 << octave
            for y in 0..<h {
                let v = Double(y*n) / Double(w) * 1.65
                let j = Int(v) * n + octave * 4096
                let fy = v - floor(v), t = fy * fy * (3 - 2*fy)
                for x in 0..<w {
                    let u = Double(x*n) / Double(w)
                    let a = Int(u), b = (a+1) % n
                    let fx = u - floor(u), s = fx * fx * (3 - 2*fx)
                    let hi = noise(j+a)*(1-s) + noise(j+b)*s
                    let lo = noise(j+n+a)*(1-s) + noise(j+n+b)*s
                    field[y*w+x] += ((1-t)*hi + t*lo - 0.5) * weight
                }
            }
            weight *= 0.58
        }
        // A second copy avoids a subpixel seam during translation.
        var rgba = [UInt8]()
        rgba.reserveCapacity(w*h*8)
        for y in 0..<h {
            let edge = min(1, Double(min(y,h-1-y)) / 36)
            var row = [UInt8]()
            row.reserveCapacity(w*4)
            for x in 0..<w {
                let here = field[y*w+x]
                let above = field[max(0,y-7)*w+(x+w-3)%w]
                let shade = min(1, max(0, 0.62 + (here-above)*1.5 - here*0.25))
                let alpha = min(1, max(0, 0.55 + here*2.7)) * edge * 255
                row.append(UInt8(alpha*(0.43 + 0.57 * shade)))
                row.append(UInt8(alpha*(0.57 + 0.43 * shade)))
                row.append(UInt8(alpha*(0.72 + 0.28 * shade)))
                row.append(UInt8(alpha))
            }
            rgba += row
            rgba += row
        }
        guard let provider = CGDataProvider(data: Data(rgba) as CFData) else { return nil }
        return CGImage(width:w*2, height:h, bitsPerComponent:8, bitsPerPixel:32, bytesPerRow:w*8,
                       space:rgb, bitmapInfo:CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedLast.rawValue),
                       provider:provider, decode:nil, shouldInterpolate:true, intent:.defaultIntent)
    }()
}
