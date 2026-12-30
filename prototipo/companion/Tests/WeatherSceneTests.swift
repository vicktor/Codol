import Foundation
import Metal

@main enum WeatherSceneTests {
    static func main() throws {
        func sample(_ code: Int, wet: Double = 0) -> Conditions {
            Conditions(time:Date(timeIntervalSince1970:0),zone:"Europe/Madrid",interval:900,
                       temperature:14,feels:11,rain:wet,wind:54,humidity:82,code:code,
                       day:false,high:nil,low:nil,hours:[])
        }
        let clear = WeatherAppearance(sample(0),.live)
        precondition(!clear.day && clear.cloud == 0 && clear.wind == 1 && clear.intensity == 0)
        precondition(WeatherAppearance(sample(45),.live).mist == 1)
        precondition(WeatherAppearance(sample(73),.live).snow == 1)
        precondition(WeatherAppearance(sample(2,wet:0.1),.live).intensity > 0)
        precondition(WeatherAppearance(sample(51),.live).intensity < WeatherAppearance(sample(63),.live).intensity)
        precondition(WeatherAppearance(sample(95),.live).storm == 1)
        for choice in WeatherPreview.allCases where choice != .live {
            let weather = WeatherAppearance(sample(82,wet:3),choice)
            precondition(weather == WeatherAppearance(nil,choice))
            precondition(weather.day == (choice != .night))
            let args = weather.parameters(at:3.5)
            precondition(args.count == 3 && args[0].x == 3.5)
            precondition((weather.intensity > 0) == (choice == .rain || choice == .thunder))
        }
        print("Cielo · condiciones, luz, lluvia y separación de siete vistas de prueba OK.")
        if let gpu = MTLCreateSystemDefaultDevice() {
            let library = try gpu.makeLibrary(source:SkyShader.source,options:nil)
            for name in ["skyVertex","skyPass","glassPass"] {
                precondition(library.makeFunction(name:name) != nil)
            }
            print("Metal · biblioteca compilada en la GPU disponible.")
        } else {
            print("Metal · proceso sin acceso a la GPU. Verificar los efectos dentro de la app.")
        }
    }
}
