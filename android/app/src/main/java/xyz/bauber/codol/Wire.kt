package xyz.bauber.codol

import java.text.Normalizer

/** Version 1. One acknowledged ATT write per frame, even at MTU 23. */
object Wire {
    private const val alphabet = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-:?!/@+"
    internal fun plain(input: String): String =
        Normalizer.normalize(input.uppercase(), Normalizer.Form.NFD)
            .replace(Regex("\\p{M}+"), "")
            .map { if (it in alphabet) it else ' ' }.joinToString("")
            .replace(Regex(" +"), " ").trim()

    fun sky(data: Conditions, show: Boolean): ByteArray = with(data) {
        require(code in 0..99 && temp in -100..100 && feels in -100..100 && humidity in 0..100)
        require(rain10 in 0..5000 && wind in 0..500 && hour in 0..23 && minute in 0..59)
        val town = plain(place.substringBefore(',')).ifBlank { "LOCAL" }.take(8).padEnd(8)
        return byteArrayOf(
            (if (show) 'W' else 'w').code.toByte(), code.toByte(), if (day) 1 else 0,
            (temp + 100).toByte(), (feels + 100).toByte(), humidity.toByte(),
            rain10.toByte(), (rain10 shr 8).toByte(), wind.toByte(), (wind shr 8).toByte(),
            hour.toByte(), minute.toByte()
        ) + town.toByteArray(Charsets.US_ASCII)
    }

    private fun field(s: String, width: Int): String =
        if (s.length <= width) s.padEnd(width) else s.take(width - 3) + "..."

    fun preview(app: String, title: String, body: String): List<String> {
        var rest = plain(body)
        val lines = mutableListOf(field(plain(app), 14), field(plain(title), 22))
        repeat(4) { i ->
            val end = if (rest.length <= 18 || i == 3) rest.length
                else rest.lastIndexOf(' ', 18).takeIf { it > 0 } ?: 18
            lines += field(rest.take(end), 18)
            rest = rest.drop(end).trimStart()
        }
        return lines
    }

    fun notice(app: String, title: String, body: String): List<ByteArray> =
        preview(app, title, body).joinToString("").chunked(18).mapIndexed { index, text ->
            byteArrayOf('N'.code.toByte(), index.toByte()) + text.toByteArray(Charsets.US_ASCII)
        }

    fun alert(app: String, locked: Boolean) = notice(if (locked) "" else app, "NUEVO AVISO", "")

    fun clear() = listOf(byteArrayOf('X'.code.toByte()))
}
