package xyz.bauber.codol

import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.net.URL
import java.net.URLEncoder
import java.text.Normalizer
import java.time.Instant
import java.time.ZoneId
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter
import java.util.Locale
import javax.net.ssl.HttpsURLConnection
import kotlin.math.roundToInt

data class Outlook(val time: String, val code: Int, val low: Int, val high: Int, val rain: Int, val description: String)

/** Current model interval at the named place. rain10 is rain + showers in tenths of mm / 15 min. */
data class Conditions(
    val place: String, val code: Int, val day: Boolean, val temp: Int, val feels: Int,
    val humidity: Int, val rain10: Int, val wind: Int, val hour: Int, val minute: Int,
    val description: String,
    val hours: List<Outlook> = emptyList(),
    val days: List<Outlook> = emptyList()
)

/** Open-Meteo and GeoNames. On-demand worker call, never asks Android for location. */
object Weather {
    private const val MAX_BYTES = 65_536
    private const val INVALID = "Datos meteorológicos incompletos o fuera de rango."
    private val codes = mapOf(
        0 to "Despejado", 1 to "Casi despejado", 2 to "Parcialmente nuboso", 3 to "Cubierto",
        45 to "Niebla", 48 to "Niebla con escarcha",
        51 to "Llovizna débil", 53 to "Llovizna moderada", 55 to "Llovizna intensa",
        56 to "Llovizna engelante débil", 57 to "Llovizna engelante intensa",
        61 to "Lluvia débil", 63 to "Lluvia moderada", 65 to "Lluvia intensa",
        66 to "Lluvia engelante débil", 67 to "Lluvia engelante intensa",
        71 to "Nevada débil", 73 to "Nevada moderada", 75 to "Nevada intensa", 77 to "Nieve granulada",
        80 to "Chubascos débiles", 81 to "Chubascos moderados", 82 to "Chubascos fuertes",
        85 to "Chubascos de nieve", 86 to "Chubascos fuertes de nieve", 95 to "Tormenta",
        96 to "Tormenta con granizo", 99 to "Tormenta con granizo intenso"
    )
    private val units = mapOf(
        "temperature_2m" to "°C", "apparent_temperature" to "°C", "relative_humidity_2m" to "%",
        "rain" to "mm", "showers" to "mm", "wind_speed_10m" to "km/h"
    )

    fun fetch(city: String): Conditions = load(city, ::request) { System.currentTimeMillis() / 1000 }

    internal fun load(city: String, request: (String) -> JSONObject, now: () -> Long): Conditions {
        val parts = city.trim().split(',').map { it.trim() }
        val name = parts.first()
        val country = parts.getOrNull(1)?.uppercase()
        require(name.length in 2..80 && name.none { it.isISOControl() } && parts.size <= 2 &&
            (country == null || country.matches(Regex("[A-Z]{2}")))) {
            "Escribe la ciudad o la ciudad y el código de país, por ejemplo Barcelona, ES."
        }
        val query = URLEncoder.encode(name, "UTF-8")
        val filter = if (country == null) "" else "&countryCode=$country"
        val geo = request("https://geocoding-api.open-meteo.com/v1/search?name=$query&count=10&language=es&format=json$filter")
        val matches = geo.optJSONArray("results")
        val location = (0 until (matches?.length() ?: 0)).mapNotNull { matches?.optJSONObject(it) }
            .firstOrNull {
                it.optString("feature_code").startsWith("PPL") &&
                    normalized(it.optString("name")) == normalized(name) &&
                    (country == null || it.optString("country_code") == country)
            } ?: error("No se encontró la ciudad exacta. Revisa el nombre o añade el código de país.")
        val lat = location.number("latitude", -90, 90)
        val lon = location.number("longitude", -180, 180)
        val place = listOf("name", "admin1", "country").mapNotNull { key ->
            val part = (location.opt(key) as? String)?.trim().orEmpty()
            require((part.isNotEmpty() || key == "admin1") && part.length <= 120 && part.none { it.isISOControl() }) {
                INVALID
            }
            part.ifEmpty { null }
        }.distinct().joinToString(", ")

        val variables = "weather_code,is_day," + units.keys.joinToString(",")
        val data = request("https://api.open-meteo.com/v1/forecast?latitude=$lat&longitude=$lon" +
            "&timezone=auto&timeformat=unixtime&temperature_unit=celsius&wind_speed_unit=kmh" +
            "&precipitation_unit=mm&current=$variables&forecast_days=5" +
            "&hourly=weather_code,temperature_2m,precipitation_probability" +
            "&daily=weather_code,temperature_2m_min,temperature_2m_max,precipitation_probability_max")
        val current = data.optJSONObject("current") ?: error(INVALID)
        val actualUnits = data.optJSONObject("current_units") ?: error(INVALID)
        require(units.all { (key, unit) -> actualUnits.opt(key) == unit }) { INVALID }
        require(current.opt("interval") == 900) { INVALID }
        val time = (current.opt("time") as? Number)?.toDouble() ?: error(INVALID)
        require(time in 1.0..4_102_444_800.0 && time % 1 == 0.0) { INVALID }
        val age = now() - time.toLong()
        require(age in -60L..1_800L) { "Datos caducados o reloj incorrecto. Actualiza el tiempo." }
        val offset = data.number("utc_offset_seconds", -43_200, 50_400)
        require(offset % 60 == 0.0) { INVALID }
        val fixed = ZoneOffset.ofTotalSeconds(offset.toInt())
        val zone = runCatching { ZoneId.of(data.optString("timezone")) }.getOrNull() ?: fixed
        val currentTime = Instant.ofEpochSecond(time.toLong()).atZone(zone).toLocalTime()
        val code = current.number("weather_code", 0, 99)
        val day = current.number("is_day", 0, 1)
        require(day % 1 == 0.0 && code % 1 == 0.0) { INVALID }
        val description = codes[code.toInt()] ?: error(INVALID)
        val rain = current.number("rain", 0, 500) + current.number("showers", 0, 500)
        require(rain <= 500.0) { INVALID }
        return Conditions(
            place, code.toInt(), day == 1.0,
            current.number("temperature_2m", -100, 100).roundToInt(),
            current.number("apparent_temperature", -100, 100).roundToInt(),
            current.number("relative_humidity_2m", 0, 100).roundToInt(),
            (rain * 10).roundToInt(), current.number("wind_speed_10m", 0, 500).roundToInt(),
            currentTime.hour, currentTime.minute, description,
            outlook(data, false, time.toLong(), zone), outlook(data, true, time.toLong(), fixed)
        )
    }

    /** Bad or missing forecast points never become synthetic zeros. */
    private fun outlook(data: JSONObject, daily: Boolean, now: Long, zone: ZoneId): List<Outlook> {
        val key = if (daily) "daily" else "hourly"
        val section = data.optJSONObject(key) ?: return emptyList()
        val units = data.optJSONObject("${key}_units") ?: return emptyList()
        val time = section.optJSONArray("time") ?: return emptyList()
        val low = if (daily) "temperature_2m_min" else "temperature_2m"
        val high = if (daily) "temperature_2m_max" else "temperature_2m"
        val rain = if (daily) "precipitation_probability_max" else "precipitation_probability"
        if (units.opt(low) != "°C" || units.opt(high) != "°C" || units.opt(rain) != "%") return emptyList()
        val fmt = DateTimeFormatter.ofPattern(if (daily) "EEE d" else "HH:mm", Locale.forLanguageTag("es-ES"))
        val result = mutableListOf<Outlook>()
        var previous = 0L
        for (i in 0 until minOf(time.length(), 144)) {
            val ts = (time.opt(i) as? Number)?.toLong() ?: continue
            if (ts <= previous || ts > now + 5 * 86400 || ts <= now - (if (daily) 86400 else 0)) continue
            fun sample(field: String, min: Int, max: Int): Int? {
                val n = (section.optJSONArray(field)?.opt(i) as? Number)?.toDouble() ?: return null
                return n.takeIf { it.isFinite() && it >= min && it <= max }?.roundToInt()
            }
            val code = sample("weather_code", 0, 99) ?: continue
            val label = codes[code] ?: continue
            val lo = sample(low, -100, 100) ?: continue
            val hi = sample(high, -100, 100) ?: continue
            val pct = sample(rain, 0, 100) ?: continue
            if (lo > hi) continue
            previous = ts
            val local = Instant.ofEpochSecond(ts).atZone(zone)
            result += Outlook(local.format(fmt), code, lo, hi, pct, label)
            if (result.size >= (if (daily) 5 else 8)) break
        }
        return result
    }

    private fun normalized(s: String) =
        Normalizer.normalize(s.lowercase(), Normalizer.Form.NFD).replace(Regex("\\p{M}+"), "")

    private fun JSONObject.number(key: String, min: Int, max: Int): Double {
        val value = (opt(key) as? Number)?.toDouble() ?: error(INVALID)
        require(value.isFinite() && value >= min && value <= max) { INVALID }
        return value
    }

    private fun request(url: String): JSONObject {
        val connection = URL(url).openConnection() as HttpsURLConnection
        try {
            connection.instanceFollowRedirects = false
            connection.useCaches = false
            connection.connectTimeout = 5_000
            connection.readTimeout = 6_000
            connection.setRequestProperty("Accept", "application/json")
            if (connection.responseCode != 200) throw IOException("Open-Meteo no está disponible.")
            require(connection.contentLength <= MAX_BYTES) { INVALID }
            val buffer = ByteArrayOutputStream()
            connection.inputStream.use { input ->
                val deadline = System.nanoTime() + 8_000_000_000L
                val chunk = ByteArray(4096)
                while (true) {
                    if (Thread.currentThread().isInterrupted || System.nanoTime() > deadline) {
                        throw IOException("Se interrumpió la consulta del tiempo.")
                    }
                    val n = input.read(chunk)
                    if (n < 0) break
                    require(buffer.size() + n <= MAX_BYTES) { INVALID }
                    buffer.write(chunk, 0, n)
                }
            }
            return JSONObject(buffer.toString("UTF-8"))
        } finally {
            connection.disconnect()
        }
    }
}
