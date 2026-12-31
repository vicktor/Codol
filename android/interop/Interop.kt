package xyz.bauber.codol

import java.io.DataInputStream
import java.time.Instant
import java.time.ZoneOffset

private fun sample(i: Int) = Profile(
    5+i%96,i%101,i%2==0,i%3==0,i%6,i%3,i%3,when(i%3){1->i%11; 2->i%31; else->0},
    i%4,i%4,i%2==1,i%3,i%24,(i+8)%24,i%12+1,i%28+1,i%105-48,i%5==1
)

fun main(args: Array<String>) {
    if (args.single()=="emit") {
        val out=System.out.buffered()
        fun emit(bytes: ByteArray) {
            check(bytes.size==20)
            out.write(bytes)
        }
        repeat(128) { i ->
            emit(OsWire.settings(sample(i)))
            emit(OsWire.readSettings())
            emit(OsWire.time(Instant.ofEpochSecond(1_800_000_000L+i), ZoneOffset.ofHours(-5)))
            emit(OsWire.event(i%6))
            emit(OsWire.action(1,i+1))
            emit(OsWire.action(2))
            emit(OsWire.action(3,i*11))
            emit(OsWire.action(4,i%3))
            listOf(5,6,7,8,11).forEach { emit(OsWire.action(it)) }
            emit(OsWire.action(10,i%30+1))
            emit(OsWire.sequence(List(8){(i+it)%21+1}))
            emit(OsWire.reply(i+1))
            val m=Metrics(0,89,1,55,50,2,1,i+256,i+1024,88,10,30,99,i)
            emit(OsWire.feedback(i%2==1,m))
            for(kind in 1..4) OsWire.lines(kind,listOf("Mañana","CAFÉ 09:00","Fin")).forEach(::emit)
            OsWire.wifi("Red de prueba","solo-prueba-$i").forEach(::emit)
        }
        out.flush()
        return
    }

    check(args.single()=="verify")
    val input=DataInputStream(System.`in`.buffered())
    fun packet() = ByteArray(20).also(input::readFully)
    val fragments=Drafts()
    repeat(128) { i ->
        check(OsWire.decodeSettings(packet())==sample(i))
        val data=checkNotNull(Metrics.decode(packet()))
        check(data.event==i%5 && data.battery==i%101 && data.rejected==500+i)
        check(data.accepted==1000+i && data.wakes==i && data.latency==300+i)
        repeat(3) { check(fragments.accept(packet(),it.toLong())==null) }
        check(fragments.accept(packet(),4)==Candidate(i+1,"Respuesta ficticia $i"))
    }
    check(input.read()==-1)
    println("OK · OS 0.2 · 4.480 tramas de Kotlin a C y 768 de C a Kotlin")
}
