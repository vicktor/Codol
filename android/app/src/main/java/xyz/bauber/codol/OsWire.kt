package xyz.bauber.codol

import org.json.JSONArray
import org.json.JSONObject
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.time.Instant
import java.time.MonthDay
import java.time.ZoneId
import java.time.ZoneOffset

internal object Choices {
    val desks = listOf("Pelusa", "Reloj", "Tiempo", "Trabajo", "Información", "Noche")
    val faces = listOf("Digital", "Agujas", "Dos zonas")
    val providers = listOf("Servidor", "OpenAI", "Gemini")
    val voices = listOf(
        listOf("Servidor"),
        listOf("Servidor","alloy","ash","ballad","cedar","coral","echo","marin","sage","shimmer","verse"),
        listOf("Servidor","Kore","Achernar","Achird","Algenib","Algieba","Alnilam","Aoede","Autonoe",
            "Callirrhoe","Charon","Despina","Enceladus","Erinome","Fenrir","Gacrux","Iapetus",
            "Laomedeia","Leda","Orus","Puck","Pulcherrima","Rasalgethi","Sadachbia","Sadaltager",
            "Schedar","Sulafat","Umbriel","Vindemiatrix","Zephyr","Zubenelgenubi")
    )
    val tones = listOf("Servidor", "Concisa", "Cariñosa", "Con humor")
    val sensitivities = listOf("Normal", "Más estricta", "Más sensible")
    val poses = listOf("Saludar","Preguntar","Contestar","Dormir","Preocuparse","Enfadarse","Hablar",
        "Escuchar","Pensar","Activarse","Dudar","Éxito","Abrazo","Cumpleaños","Felicitar","Regalo",
        "Calendario","Correo","Buscar","Parpadear","Respirar") + (1..9).map { "Boca $it" }
}

internal data class Profile(
    val brightness: Int = 56, val volume: Int = 50, val lift: Boolean = true,
    val gestures: Boolean = true, val desk: Int = 0, val face: Int = 0,
    val provider: Int = 0, val voice: Int = 0, val style: Int = 0, val personal: Int = 0,
    val conversation: Boolean = true, val sensitivity: Int = 0, val quietStart: Int = 22,
    val quietEnd: Int = 8, val month: Int = 0, val day: Int = 0, val quarters: Int = 0,
    val proactive: Boolean = false
) {
    init {
        require(brightness in 5..100 && volume in 0..100 && desk in Choices.desks.indices && face in Choices.faces.indices)
        require(provider in Choices.providers.indices && voice in Choices.voices[provider].indices &&
            style in Choices.tones.indices && personal in 0..3 && sensitivity in Choices.sensitivities.indices)
        require(quietStart in 0..23 && quietEnd in 0..23 && quarters in -48..56)
        if (month != 0 || day != 0) MonthDay.of(month,day)
    }

    private fun Boolean.bit() = if (this) 1 else 0
    fun values() = listOf(brightness,volume,lift.bit(),gestures.bit(),desk,face,provider,voice,style,personal,
        conversation.bit(),sensitivity,quietStart,quietEnd,month,day,quarters,proactive.bit())

    companion object {
        fun decode(v: List<Int>): Profile {
            require(v.size == 18)
            fun flag(i: Int) = v[i].also { require(it in 0..1) } == 1
            return Profile(v[0],v[1],flag(2),flag(3),v[4],v[5],v[6],v[7],v[8],v[9],flag(10),
                v[11],v[12],v[13],v[14],v[15],v[16],flag(17))
        }
    }
}

/** Backups contain display and voice preferences and a local gesture sequence only.
 * Never grant private integrations, activate the mic or initiate a connection on restore. */
internal data class Preset(val profile: Profile, val poses: List<Int>) {
    init { require(poses.size <= 8 && poses.all { it in 1..21 }) }
    private fun Profile.portable() = copy(personal = 0, month = 0, day = 0, proactive = false)
    fun encode(export: Boolean): String {
        val p = if (export) profile.portable() else profile
        return JSONObject().put("format","codol.os/2").put("profile", JSONArray(p.values()))
            .put("poses", JSONArray(poses)).toString()
    }
    companion object {
        fun decode(json: String, imported: Boolean): Preset {
            require(json.length in 2..2048)
            val root = JSONObject(json)
            require(root.length()==3 && root.getString("format")=="codol.os/2")
            fun ints(name: String): List<Int> {
                val a = root.getJSONArray(name)
                return List(a.length()) { a.get(it) as Int }
            }
            val profile = Profile.decode(ints("profile"))
            val safe = if (imported) profile.copy(personal=0, month=0, day=0, proactive=false) else profile
            return Preset(safe, ints("poses"))
        }
    }
}

internal data class Metrics(
    val event: Int, val battery: Int?, val flags: Int, val brightness: Int, val volume: Int,
    val desk: Int, val face: Int, val accepted: Int, val rejected: Int, val score: Int,
    val level: Int, val fps: Int, val latency: Int, val wakes: Int
) {
    fun flag(bit: Int) = flags and (1 shl bit) != 0
    companion object {
        fun decode(bytes: ByteArray): Metrics? {
            if (bytes.size != 20 || bytes[0].toInt()!=68 || bytes[1].toInt()!=2) return null
            fun n(i: Int) = bytes[i].toInt() and 255
            fun le(i: Int) = n(i) + n(i+1) * 256
            if (n(2)>4 || (n(3)>100 && n(3)!=255) || n(5)>100 || n(6)>100 ||
                n(7) !in Choices.desks.indices || n(8) !in Choices.faces.indices || n(13)>100 || n(14)>100)
                return null
            return Metrics(n(2),n(3).takeIf { it<=100 },n(4),n(5),n(6),n(7),n(8),
                le(9),le(11),n(13),n(14),n(15),le(16),le(18))
        }
    }
}

internal data class Candidate(val id: Int,val text: String)

/** No fragments survive a gap, link change, timeout or unrelated read. */
internal class Drafts {
    private var id = 0
    private var expected = 0
    private var firstMs = 0L
    private val raw = ByteArray(56)
    fun clear() { id=0; expected=0; firstMs=0; raw.fill(0) }
    fun accept(frame: ByteArray, now: Long): Candidate? {
        if (frame.size!=20 || frame[0].toInt()!=82) { clear(); return null }
        val index = frame[5].toInt()
        val key = ByteBuffer.wrap(frame).order(ByteOrder.LITTLE_ENDIAN).getInt(1)
        if (index==0) { clear(); id=key; firstMs=now }
        if (key<=0 || key!=id || index!=expected || now-firstMs !in 0L until 15000L ||
            (6..19).any { frame[it].toInt() !in 32..126 }) { clear(); return null }
        frame.copyInto(raw, index*14, 6, 20)
        if (++expected != 4) return null
        val draft = Candidate(id,String(raw,Charsets.US_ASCII).trim())
        clear()
        return draft.takeIf { it.text.isNotBlank() }
    }
    val incomplete get() = expected>0
}

/** OS 0.2. Fixed packets keep the original MTU. All multi-byte values are little endian. */
internal object OsWire {
    private fun packet(type: Char) = ByteBuffer.allocate(20).order(ByteOrder.LITTLE_ENDIAN).put(type.code.toByte())
    fun settings(profile: Profile) = packet('S').apply { profile.values().forEach { put(it.toByte()) } }.array()
    fun readSettings() = packet('P').array()
    fun decodeSettings(bytes: ByteArray): Profile? = runCatching {
        require(bytes.size==20 && bytes[0].toInt()==83 && bytes.last().toInt()==0)
        Profile.decode((1..18).map { if (it==17) bytes[it].toInt() else bytes[it].toInt() and 255 })
    }.getOrNull()
    fun event(kind: Int) = packet('B').put(kind.also { require(it in 0..5) }.toByte()).array()
    fun time(now: Instant = Instant.now(), zone: ZoneId = ZoneId.systemDefault()): ByteArray {
        val offset = zone.rules.getOffset(now).totalSeconds
        require(now.epochSecond in 1704067200L..4102444800L && offset%900==0 && offset/900 in -48..56)
        return packet('T').putInt(now.epochSecond.toInt()).put((offset/900).toByte()).array()
    }
    fun action(key: Int, value: Int = 0): ByteArray {
        require(when(key) {
            1 -> value in 1..86400
            3 -> value in 0..1439
            10 -> value in 1..30
            4 -> value in 0..2
            2 -> value in 0..86400
            5,6,7,8,11 -> value==0
            else -> false
        })
        return packet('A').put(key.toByte()).putInt(value).array()
    }
    fun feedback(correct: Boolean, snapshot: Metrics) = packet('A').put(12)
        .putInt(if (correct) 1 else 0).putShort(snapshot.accepted.toShort())
        .putShort(snapshot.rejected.toShort()).array()
    fun sequence(ids: List<Int>): ByteArray {
        require(ids.size in 1..8 && ids.all { it in 1..21 })
        return packet('G').put(ids.size.toByte()).apply { ids.forEach { put(it.toByte()) } }.array()
    }
    fun reply(id: Int) = packet('R').putInt(id.also { require(it>0) }).array()
    fun lines(kind: Int, text: List<String>): List<ByteArray> {
        require(kind in 1..4 && text.size in 1..3)
        return text.mapIndexed { i,line ->
            val plain = Wire.plain(line).take(18).padEnd(18)
            packet('L').put((kind+i*4).toByte()).put(plain.toByteArray(Charsets.US_ASCII)).array()
        }
    }
    fun note(body: String): List<String> {
        var rest = Wire.plain(body)
        val rows = mutableListOf<String>()
        while(rest.isNotEmpty() && rows.size<3) {
            val end = when {
                rest.length<=18 -> rest.length
                rows.size==2 -> 15
                else -> rest.lastIndexOf(' ',18).takeIf { it>0 } ?: 18
            }
            rows += rest.take(end) + if(rows.size==2 && rest.length>18) "..." else ""
            rest = rest.drop(end).trimStart()
        }
        return rows
    }
    fun wifi(name: String, secret: CharSequence): List<ByteArray> {
        val ssid = name.toByteArray(Charsets.UTF_8)
        val pass = Charsets.UTF_8.encode(java.nio.CharBuffer.wrap(secret))
        val buffer = ByteArray(108)
        return try {
            require(ssid.size in 1..32 && pass.remaining() in 8..63 &&
                name.none { it.code<32 } && secret.none { it.code<32 })
            ssid.copyInto(buffer)
            pass.get(buffer,33,pass.remaining())
            List(6) { i -> packet('F').put(i.toByte()).put(buffer,i*18,18).array() }
        } finally {
            buffer.fill(0)
            ssid.fill(0)
            pass.clear()
            while(pass.hasRemaining()) pass.put(0)
        }
    }
    fun zone(quarters: Int) = "UTC" + ZoneOffset.ofTotalSeconds(quarters*900).id.replace("Z","+00:00")
}
