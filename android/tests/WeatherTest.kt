package xyz.bauber.codol

import org.json.JSONObject

/** Synthetic GeoNames / Open-Meteo responses. Does not use any location or network service. */
fun main() = checkWeather()

fun checkWeather() {
    val geocoding = """{"results":[
        {"name":"Málaga Sur","feature_code":"PPL","country_code":"ES"},
        {"name":"Málaga","feature_code":"ADM2","country_code":"ES"},
        {"name":"Málaga","feature_code":"PPLA2","country_code":"ES","country":"España",
         "admin1":"Andalucía","latitude":36.7213,"longitude":-4.4216}]}"""
    val forecast = """{"utc_offset_seconds":3600,
        "current_units":{"temperature_2m":"°C","apparent_temperature":"°C","relative_humidity_2m":"%",
        "rain":"mm","showers":"mm","wind_speed_10m":"km/h"},
        "current":{"time":1704152700,"interval":900,"weather_code":61,"is_day":0,
        "temperature_2m":3.6,"apparent_temperature":-0.8,"relative_humidity_2m":87,
        "rain":1.1,"showers":0.2,"wind_speed_10m":11.9}}"""
    fun read(city: String = "Malaga, es", geo: String = geocoding, response: String = forecast,
             now: Long = 1704153000L): Conditions {
        return Weather.load(city, { url ->
            when {
                url.startsWith("https://geocoding-api.open-meteo.com/v1/search?") -> {
                    if (city.endsWith(", es")) check("&countryCode=ES" in url)
                    JSONObject(geo)
                }
                url.startsWith("https://api.open-meteo.com/v1/forecast?") -> {
                    check("latitude=36.7213&longitude=-4.4216" in url)
                    check("timezone=auto&timeformat=unixtime" in url)
                    JSONObject(response)
                }
                else -> error("Unexpected URL")
            }
        }) { now }
    }
    val actual = read()
    check(actual == Conditions("Málaga, Andalucía, España", 61, false, 4, -1, 87,
        13, 12, 0, 45, "Lluvia débil")) { actual.toString() }
    check(read("mÁLAGA") == actual)
    check(read(response = forecast.replace("3600", "-19800")).hour == 18)
    check(read(response = forecast.replace("3600", "-19800")).minute == 15)
    for (city in listOf("", "Málag", "Málaga, FR", "Málaga, 12", "Málaga, ES, FR")) {
        check(runCatching { read(city) }.isFailure)
    }
    check(runCatching { read(geo = "{}") }.isFailure)
    check(runCatching { read(response = "{}") }.isFailure)
    check(runCatching { read(now = 1704154501L) }.isFailure)
    check(runCatching { read(now = 1704152639L) }.isFailure)
    for ((field, invalid) in listOf(
        "36.7213" to "92.0", "900" to "3600", "61" to "68", "0.2" to "-0.1",
        "1.1" to "500", "3.6" to "-101", "-0.8" to "104", "11.9" to "501", "87" to "101",
        "°C" to "°F", "km/h" to "mph", "mm" to "inch", "87" to "null", "87" to "\"87\"",
        "\"is_day\":0" to "\"is_day\":0.5"
    )) check(runCatching {
        read(geo = geocoding.replace(field, invalid), response = forecast.replace(field, invalid))
    }.isFailure) { field }
    val extended = JSONObject(forecast)
    extended.put("hourly_units",JSONObject("""{"temperature_2m":"°C","precipitation_probability":"%"}"""))
    extended.put("hourly",JSONObject("""{"time":[1704149000,1704153600,1704157200,1704160800],
        "weather_code":[61,63,0,2],"temperature_2m":[0,11,12,13],"precipitation_probability":[55,80,101,25]}"""))
    extended.put("daily_units",JSONObject("""{"temperature_2m_min":"°C","temperature_2m_max":"°C",
        "precipitation_probability_max":"%"}"""))
    extended.put("daily",JSONObject("""{"time":[1704150000,1704236400],"weather_code":[0,1],
        "temperature_2m_min":[5,8],"temperature_2m_max":[10,7],"precipitation_probability_max":[10,30]}"""))
    val horizon = read(response=extended.toString())
    check(horizon.hours.size==2 && horizon.hours.first().time=="01:00" && horizon.hours.first().rain==80)
    check(horizon.days.size==1 && horizon.days.single().low==5 && horizon.days.single().high==10)
    extended.getJSONObject("hourly_units").put("temperature_2m","°F")
    check(read(response=extended.toString()).hours.isEmpty())
    println("Weather OK")
}
