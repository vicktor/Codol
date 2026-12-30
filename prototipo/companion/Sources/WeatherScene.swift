import SwiftUI
import MetalKit

enum WeatherPreview: String, CaseIterable {
    case live = "Ahora", rain = "Lluvia", fog = "Niebla", sun = "Sol", clouds = "Nubes"
    case night = "Noche", snow = "Nieve", thunder = "Tormenta"
    var example: Int? {
        switch self {
        case .live: nil
        case .rain: 63
        case .fog: 45
        case .sun, .night: 0
        case .clouds: 2
        case .snow: 73
        case .thunder: 95
        }
    }
    var symbol: String {
        switch self {
        case .live: "clock"
        case .rain: "cloud.rain.fill"
        case .fog: "cloud.fog.fill"
        case .sun: "sun.max.fill"
        case .clouds: "cloud.sun.fill"
        case .night: "moon.stars.fill"
        case .snow: "snowflake"
        case .thunder: "cloud.bolt.rain.fill"
        }
    }
}

struct WeatherAppearance: Equatable {
    let code: Int
    let day: Bool
    let wind, intensity, cloud, mist, snow, storm: Double
    init(_ report: Conditions?, _ preview: WeatherPreview) {
        let w = preview.example ?? report?.code ?? 0
        code = w
        day = preview == .live ? report?.day ?? true : preview != .night
        wind = preview == .live ? min(1,max(0,(report?.wind ?? 0)/45)) : 0.52
        snow = (71...77).contains(w) || w == 85 || w == 86 ? 1 : 0
        mist = w == 45 || w == 48 ? 1 : 0
        let amount = preview == .live ? (report?.rain ?? 0) : 0
        if w >= 95 || [65,67,82].contains(w) { intensity = 1 }
        else if [63,81].contains(w) { intensity = min(1,0.78+amount*0.1) }
        else if (51...67).contains(w) || w == 80 || amount > 0 { intensity = min(1,(w < 60 ? 0.23 : 0.47) + amount*0.26) }
        else { intensity = 0 }
        if intensity > 0 || snow > 0 { cloud = 0.83; storm = w >= 95 ? 1 : (snow > 0 ? 0.36 : 0.76) }
        else if mist > 0 { cloud = 0.42; storm = 0.28 }
        else if w == 3 { cloud = 0.78; storm = 0.30 }
        else { cloud = w == 0 ? 0 : (w == 1 ? 0.26 : 0.43); storm = 0 }
    }
    func parameters(at seconds: Double) -> [SIMD4<Float>] {
        [SIMD4(Float(seconds),day ? 1 : 0,Float(cloud),Float(storm)),
         SIMD4(Float(wind),Float(intensity),Float(mist),Float(snow)),
         SIMD4(code >= 95 ? 1 : 0,0,0,0)]
    }
}

// One shared shader library and one repeatable, tileable volume of random
// density. No disk cache, network fetch, image sequence or weather video.
private final class SkyGPU {
    static let shared: SkyGPU? = {
        guard let device = MTLCreateSystemDefaultDevice() else { return nil }
        do { return try SkyGPU(device) }
        catch {
            #if DEBUG
            print("Mi Còdol · Metal", error.localizedDescription)
            #endif
            return nil
        }
    }()
    let device: MTLDevice
    let queue: MTLCommandQueue
    let volume: MTLTexture
    let sky, glass: MTLRenderPipelineState
    init?(_ gpu: MTLDevice) throws {
        guard let queue = gpu.makeCommandQueue() else { return nil }
        device = gpu
        self.queue = queue
        let library = try gpu.makeLibrary(source:SkyShader.source, options:nil)
        func pipeline(_ function: String) throws -> MTLRenderPipelineState {
            let config = MTLRenderPipelineDescriptor()
            config.vertexFunction = library.makeFunction(name:"skyVertex")
            config.fragmentFunction = library.makeFunction(name:function)
            config.colorAttachments[0].pixelFormat = .bgra8Unorm
            return try gpu.makeRenderPipelineState(descriptor:config)
        }
        sky = try pipeline("skyPass")
        glass = try pipeline("glassPass")
        let descriptor = MTLTextureDescriptor()
        descriptor.textureType = .type3D
        descriptor.pixelFormat = .r8Unorm
        descriptor.width = 64
        descriptor.height = 64
        descriptor.depth = 64
        descriptor.usage = .shaderRead
        guard let noise = gpu.makeTexture(descriptor:descriptor) else { return nil }
        var state: UInt32 = 0x791d43
        var bytes = [UInt8](repeating:0,count:64*64*64)
        for i in bytes.indices {
            state = state &* 1664525 &+ 1013904223
            bytes[i] = UInt8(state >> 24)
        }
        bytes.withUnsafeBytes { src in
            noise.replace(region:MTLRegionMake3D(0,0,0,64,64,64), mipmapLevel:0, slice:0,
                          withBytes:src.baseAddress!,bytesPerRow:64,bytesPerImage:4096)
        }
        volume = noise
    }
}

private final class SkySurface: MTKView {
    private var scene: WeatherAppearance?
    private var started = ProcessInfo.processInfo.systemUptime
    private var frozen: Double?
    private var firstPass: MTLTexture?
    private let seats = DispatchSemaphore(value: 2)

    init(_ gpu: SkyGPU) {
        super.init(frame:CGRect(x:0,y:0,width:288,height:288),device:gpu.device)
        colorPixelFormat = .bgra8Unorm
        isPaused = true
        enableSetNeedsDisplay = false
        autoResizeDrawable = false
        drawableSize = CGSize(width:466,height:466)
        let texture = MTLTextureDescriptor.texture2DDescriptor(pixelFormat:.bgra8Unorm,width:466,height:466,mipmapped:false)
        texture.usage = [.renderTarget,.shaderRead]
        texture.storageMode = .private
        firstPass = gpu.device.makeTexture(descriptor:texture)
        #if os(macOS)
        wantsLayer = true
        layer?.masksToBounds = true
        #else
        layer.masksToBounds = true
        isUserInteractionEnabled = false
        #endif
    }

    required init(coder: NSCoder) { fatalError("SkySurface is built in code") }

    #if os(macOS)
    override func layout() { super.layout(); layer?.cornerRadius = bounds.width/2; if isPaused { draw() } }
    #else
    override func layoutSubviews() { super.layoutSubviews(); layer.cornerRadius = bounds.width/2; if isPaused { draw() } }
    #endif

    func configure(_ next: WeatherAppearance, moving: Bool) {
        let now = ProcessInfo.processInfo.systemUptime
        if next != scene {
            started = now
            frozen = nil
        }
        if moving, let pausedTime = frozen {
            started = now-pausedTime
            frozen = nil
        } else if !moving, frozen == nil {
            frozen = now-started
        }
        scene = next
        let low = ProcessInfo.processInfo.isLowPowerModeEnabled
        preferredFramesPerSecond = low ? 12 : (next.intensity > 0 || next.snow > 0 ? 30 : 20)
        isPaused = !moving
        if !moving { draw() }
    }

    override func draw(_ rect: CGRect) {
        guard let scene, let gpu = SkyGPU.shared, let firstPass, seats.wait(timeout:.now()) == .success else { return }
        guard let buffer = gpu.queue.makeCommandBuffer(), let drawable = currentDrawable else { seats.signal(); return }
        let params = scene.parameters(at:frozen ?? (ProcessInfo.processInfo.systemUptime-started))
        for i in 0...1 {
            let pass = MTLRenderPassDescriptor()
            pass.colorAttachments[0].texture = i == 0 ? firstPass : drawable.texture
            pass.colorAttachments[0].loadAction = .dontCare
            pass.colorAttachments[0].storeAction = .store
            guard let commands = buffer.makeRenderCommandEncoder(descriptor:pass) else { seats.signal(); return }
            commands.setRenderPipelineState(i == 0 ? gpu.sky : gpu.glass)
            commands.setFragmentTexture(i == 0 ? gpu.volume : firstPass, index:0)
            params.withUnsafeBytes { bytes in
                commands.setFragmentBytes(bytes.baseAddress!,length:bytes.count,index:0)
            }
            commands.drawPrimitives(type:.triangle,vertexStart:0,vertexCount:3)
            commands.endEncoding()
        }
        buffer.addCompletedHandler { [seats] _ in seats.signal() }
        buffer.present(drawable)
        buffer.commit()
    }
}

#if os(macOS)
private typealias SurfaceWrapper = NSViewRepresentable
#else
private typealias SurfaceWrapper = UIViewRepresentable
#endif

private struct RenderedWeather: SurfaceWrapper {
    let gpu: SkyGPU
    let scene: WeatherAppearance
    let moving: Bool
    #if os(macOS)
    func makeNSView(context: Context) -> SkySurface { SkySurface(gpu) }
    func updateNSView(_ view: SkySurface, context: Context) { view.configure(scene,moving:moving) }
    static func dismantleNSView(_ view: SkySurface, coordinator: ()) { view.isPaused = true }
    #else
    func makeUIView(context: Context) -> SkySurface { SkySurface(gpu) }
    func updateUIView(_ view: SkySurface, context: Context) { view.configure(scene,moving:moving) }
    static func dismantleUIView(_ view: SkySurface, coordinator: ()) { view.isPaused = true }
    #endif
}

struct WeatherScene: View {
    let appearance: WeatherAppearance
    let animate: Bool
    @Environment(\.accessibilityReduceMotion) private var reduce
    @Environment(\.scenePhase) private var phase
    private var active: Bool { animate && !reduce && phase == .active }
    var body: some View {
        Group {
            if let gpu = SkyGPU.shared {
                RenderedWeather(gpu:gpu,scene:appearance,moving:active)
                    .accessibilityIdentifier("sky.metal")
            } else {
                TimelineView(.animation(minimumInterval:1.0/15.0,paused: !active)) { frame in
                    WeatherCanvas(code:appearance.code,day:appearance.day,
                                  time:active ? frame.date.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy:86400) : 0,
                                  wind:appearance.wind,intensity:appearance.intensity)
                }.accessibilityIdentifier("sky.canvas")
            }
        }.allowsHitTesting(false)
    }
}
