package xyz.bauber.codol

fun main() = checkWire()

fun checkWire() {
    val c = Conditions("Barcelona, Cataluña, España", 63, true, 12, 10, 89, 13, 11, 16, 45, "Lluvia")
    // Same vector as amoled175/tests/test_companion.c
    val expected = byteArrayOf(87, 63, 1, 112, 110, 89, 13, 0, 11, 0, 16, 45) +
        "BARCELON".toByteArray()
    check(Wire.sky(c, true).contentEquals(expected))
    val edge = Wire.sky(c.copy(temp = -100, feels = 100, humidity = 100, rain10 = 5000, wind = 500), false)
    check(edge.take(10).map { it.toInt() and 255 } == listOf(119,63,1,0,200,100,136,19,244,1))
    check(runCatching { Wire.sky(c.copy(humidity = 101), true) }.isFailure)
    val rows = Wire.preview("Móvil", "José", "Nos vemos mañana. " + "x".repeat(200))
    check(rows.map { it.length } == listOf(14,22,18,18,18,18))
    check(rows[0].trim() == "MOVIL" && rows[2].trim() == "NOS VEMOS MANANA." && rows.last().endsWith("..."))
    val frames = Wire.notice("Correo", "Còdol", "Pelusa 🔆 mañana a las 12:45")
    check(frames.size == 6)
    frames.forEachIndexed { index, bytes ->
        check(bytes.size == 20 && bytes[0].toInt() == 78 && bytes[1].toInt() == index)
        check(bytes.drop(2).all { it.toInt() in 32..90 })
    }
    fun alertText(locked: Boolean) = Wire.alert("Prueba",locked).joinToString("") {
        String(it,2,18,Charsets.US_ASCII)
    }.trim()
    check(alertText(true) == "NUEVO AVISO")
    check(alertText(false).startsWith("PRUEBA"))
    check(Wire.clear().single().single().toInt() == 88)
    println("OK · Protocolo Android y 1.75C")
}
