package xyz.bauber.codol

/** Host-side regression test, with synthetic content only. No listener or PendingIntent is created. */
fun main() = checkNotificationPolicy()

fun checkNotificationPolicy() {
    val policy = NotificationPolicy
    val pkg = "test.chat"
    check(policy.safe(pkg, "Ana", "¿Nos vemos a las 18:30?"))
    check(!policy.safe("test.bank.mobile", "Ana", "Hola"))
    for (sensitive in listOf(
        "OTP", "2FA", "Contraseña temporal", "Codi secret", "CÓDIGO de acceso", "PIN",
        "Tu tarjeta", "Bizum recibido", "Payment request", "Importe 18 €", "ＴＯＫＥＮ",
        "１２３４", "1\u200B2 3-4", "١٢٣٤", "a".repeat(4097), "a".repeat(310) + " 1234"
    )) check(!policy.safe(pkg, "Aviso", "Normal", sensitive))
    check(policy.preview(" Hola\n\u202E Bruno ", 24) == "Hola Bruno")
    check(policy.preview("ABC🙂DEF", 5) == "ABC…")
    check(policy.validReply("Sí, de acuerdo."))
    check(policy.validReply("a".repeat(500)))
    for (invalid in listOf("", "   ", "a".repeat(501), "A\u202EB", "N\u0000")) {
        check(!policy.validReply(invalid))
    }
    check(policy.remaining(1_000, 1_000, 1_000) == 120_000L)
    check(policy.remaining(999, 1_000, 1_001) == 0L) // before connection
    check(policy.remaining(1_002, 1_000, 1_001) == 0L) // future
    check(policy.remaining(1_000, 1_000, 120_999) == 1L)
    check(policy.remaining(1_000, 1_000, 121_000) == 0L)
    println("NotificationPolicy OK")
}
