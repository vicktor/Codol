import SwiftUI

@main
struct MiCodolApp: App {
    var body: some Scene {
        #if os(macOS)
        Window("Mi Còdol", id: "companion") {
            CompanionView().frame(minWidth: 350, maxWidth: 590, minHeight: 535)
        }
        .defaultSize(width: 414, height: 778).windowResizability(.contentSize)
        #else
        WindowGroup { CompanionView() }
        #endif
    }
}
