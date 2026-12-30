package xyz.bauber.codol
fun main() {
    val codes = listOf(0,1,2,3,45,48,51,53,55,56,57,61,63,65,66,67,71,73,75,77,80,81,82,85,86,95,96,99)
    repeat(1000) { i ->
        val c = Conditions("L'Hospitalet", codes[i%codes.size], i%2==0, i%201-100,100-i%201,
            i%101,(i*7)%5001,i%501,i%24,i%60,"")
        System.out.write(Wire.sky(c, i%3==0))
        Wire.alert("Aplicación", i%2==0).forEach { System.out.write(it) }
        Wire.notice("Correo","José","Prueba $i. ¿Cómo estás? A las 10:30 en la plaza.").forEach { System.out.write(it) }
        System.out.write(Wire.clear().single())
    }
    System.out.flush()
}
