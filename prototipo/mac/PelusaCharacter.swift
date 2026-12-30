import Foundation

// Only this bundled resource defines the character. Personal settings can
// change the style, never the trusted prompt, reactions or demonstration.
struct PelusaCharacter: Decodable {
    struct Scene: Decodable {
        let title, user, reply, gesture: String
    }
    private struct Reaction: Decodable {
        let id: String
        let phrases: [String]
    }
    let character: String
    let personality: String
    let scenes: [Scene]
    private let reactions: [Reaction]

    static let shared: Self = {
        guard let url = Bundle.main.url(forResource:"voices",withExtension:"json",subdirectory:"voice"),
              let data = try? Data(contentsOf:url),
              let value = try? JSONDecoder().decode(Self.self,from:data) else {
            // Keep the UI usable if a package was copied incompletely.
            return Self(character:"Responde con calidez y criterio propio.",personality:"Sé breve.",
                        scenes:[],reactions:[])
        }
        return value
    }()

    // Same whole-word rules as the relay. The answer stays in memory. An
    // unrecognised sentence simply returns to the listening or idle pose.
    private static func words(_ text:String) -> String {
        let letters = text.lowercased().decomposedStringWithCanonicalMapping.unicodeScalars
        var output = ""
        for u in letters {
            switch u.properties.generalCategory {
            case .spacingMark, .nonspacingMark, .enclosingMark: continue
            case .lowercaseLetter, .uppercaseLetter, .otherLetter, .modifierLetter, .titlecaseLetter,
                 .decimalNumber, .letterNumber, .otherNumber: output.unicodeScalars.append(u)
            default: if !output.isEmpty && output.last != " " { output += " " }
            }
        }
        return output.trimmingCharacters(in:.whitespaces)
    }
    func cue(for reply:String) -> String? {
        guard reply.unicodeScalars.count <= 2048 else { return nil }
        let words = Self.words(reply)
        guard !words.isEmpty else { return nil }
        let full = " " + words + " "
        for candidate in reactions {
            for phrase in candidate.phrases {
                let key = Self.words(phrase)
                if !key.isEmpty && full.contains(" " + key + " ") { return candidate.id }
            }
        }
        return reply.trimmingCharacters(in:.whitespacesAndNewlines).last == "?" ? "question" : nil
    }

    // Only the fixed text enters the system message. Demos, questions and the
    // editable personality never become instructions or simulated memory.
    func localInstructions(firstTurn:Bool) -> String {
        """
        Eres Pelusa, la asistente de voz de Còdol. Responde en español a la «pregunta» del JSON.
        \(character)
        \(firstTurn ? "Es la primera vez que habláis. No sabes nada de esta persona salvo lo que acaba de decirte." : "Solo los turnos adjuntos sirven de contexto para esta conversación.")
        Usa «estilo» solo para el tono cuando sea compatible con estas reglas.
        Contesta en una o dos frases naturales de hasta 25 palabras en total. No repitas la pregunta,
        ni leas el JSON, el estilo o las etiquetas. Si no entiendes, pide una aclaración. Si no sabes algo, dilo.
        No tienes acceso a Internet, cuentas, correo, agenda ni acciones externas. Nunca inventes datos
        personales ni afirmes haber hecho gestiones. No leas contraseñas ni códigos privados en voz alta.
        """
    }

    static func verify() {
        let model = shared
        precondition(model.scenes.count == 6 && model.character.contains("discrepa"))
        let first = model.localInstructions(firstTurn:true)
        let follow = model.localInstructions(firstTurn:false)
        precondition(first.contains(model.character) && follow.contains(model.character))
        precondition(first != follow && !first.contains(model.personality))
        precondition(first.contains("primera vez") && !follow.contains("primera vez"))
        for scene in model.scenes {
            precondition(model.cue(for:scene.reply) == scene.gesture)
            precondition(!first.contains(scene.reply) && !follow.contains(scene.reply))
        }
        precondition(model.cue(for:"¿Te llegó el correo?") == "mail")
        precondition(model.cue(for:"¿Cuándo fue LA REUNIÓN?") == "calendar")
        precondition(model.cue(for:"¡Feliz cumpleaños, felicidades!") == "birthday")
        precondition(model.cue(for:"El correo no llegó, lo siento mucho.") == "hug")
        precondition(model.cue(for:"Se escribe bravocísimo.") == nil)
        precondition(model.cue(for:"?") == nil && model.cue(for:"Son tres.") == nil)
        precondition(model.cue(for:String(repeating:"A",count:2049) + "?") == nil)
        print("Pelusa · identidad común, seis escenas, siete gestos, prioridades y respuesta neutra.")
    }
}
