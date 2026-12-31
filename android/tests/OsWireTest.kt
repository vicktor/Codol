package xyz.bauber.codol

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.time.Instant
import java.time.ZoneOffset

fun main() = checkOsWire()

fun checkOsWire() {
    val profile = Profile(100,65,true,false,5,2,2,30,3,3,true,2,23,7,2,29,-48,true)
    val settings = OsWire.settings(profile)
    check(settings.contentEquals(byteArrayOf(83,100,65,1,0,5,2,2,30,3,3,1,2,23,7,2,29,-48,1,0)))
    check(OsWire.decodeSettings(settings)==profile)
    for (i in settings.indices) {
        val bad = settings.clone()
        bad[i]=if (i==17) 57 else -1
        check(OsWire.decodeSettings(bad)==null)
    }
    check(OsWire.readSettings().let { it[0].toInt()==80 && it.drop(1).all { n -> n.toInt()==0 } })
    val data = Preset(profile,listOf(1,21,5))
    check(Preset.decode(data.encode(false),false)==data)
    for (export in listOf(true,false)) {
        val safe = Preset.decode(data.encode(export),true)
        check(safe.profile==profile.copy(month=0,day=0,personal=0,proactive=false))
        check(safe.poses==data.poses)
    }
    fun invalid(block: () -> Any) = check(runCatching { block() }.isFailure)
    invalid { profile.copy(provider=0) }
    invalid { profile.copy(provider=1,voice=11) }
    invalid { profile.copy(day=30) }
    invalid { profile.copy(month=0) }
    invalid { profile.copy(quarters=57) }
    invalid { Preset.decode("{}",true) }
    invalid { Preset.decode(data.encode(false).replace("codol.os/2","otro"),true) }
    invalid { Preset.decode("x".repeat(2200),true) }
    invalid { Preset(profile,List(9){1}) }
    invalid { OsWire.sequence(emptyList()) }
    invalid { OsWire.sequence(listOf(22)) }
    invalid { OsWire.event(6) }
    invalid { OsWire.action(3,1440) }
    invalid { OsWire.action(1,0) }
    invalid { OsWire.action(12,1) }
    invalid { OsWire.action(4,3) }
    invalid { OsWire.action(10,31) }
    val lines = OsWire.lines(3,listOf("Cita mañana","13:10 parque","Júlia"))
    check(lines.map { it[1].toInt() }==listOf(3,7,11))
    check(String(lines[0],2,18,Charsets.US_ASCII).trim()=="CITA MANANA")
    val note = OsWire.note("Hola " + "x".repeat(120))
    check(note.size==3 && note.last().endsWith("...") && note.all { it.length<=18 })
    invalid { OsWire.lines(5,listOf("texto")) }
    invalid { OsWire.reply(0) }
    val wifi = OsWire.wifi("Pèlusa","abc45678")
    check(wifi.size==6 && wifi.map { it[1].toInt() }==(0..5).toList())
    val payload = wifi.flatMap { it.drop(2) }.toByteArray()
    check(String(payload,0,7,Charsets.UTF_8)=="Pèlusa")
    check(String(payload,33,8,Charsets.UTF_8)=="abc45678")
    check(payload.drop(41).all { it.toInt()==0 })
    invalid { OsWire.wifi("x".repeat(33),"12345678") }
    invalid { OsWire.wifi("a","1234567") }
    invalid { OsWire.wifi("a","ñ".repeat(32)) }
    invalid { OsWire.wifi("a\u0000","12345678") }
    invalid { OsWire.wifi("a","1234\n5678") }
    val at=Instant.parse("2026-01-01T00:00:00Z")
    check(OsWire.time(at,ZoneOffset.ofHoursMinutes(-3,-30))[5].toInt()==-14)
    invalid { OsWire.time(Instant.EPOCH) }
    val d=byteArrayOf(68,2,4,-1,15,5,100,5,2,0,-1,-1,0,98,80,30,0,1,-1,-1)
    val m=checkNotNull(Metrics.decode(d))
    check(m.battery==null && m.flag(2) && !m.flag(4))
    check(m.accepted==65280 && m.rejected==255 && m.latency==256 && m.wakes==65535)
    check(OsWire.feedback(true,m).take(10).map { it.toInt() and 255 }==listOf(65,12,1,0,0,0,0,255,255,0))
    check(Metrics.decode(d.copyOf(15))==null)
    check(Metrics.decode(d.clone().apply { set(2,5) })==null)
    val drafts=Drafts()
    fun fragment(i:Int,id:Int=528) = ByteBuffer.allocate(20).order(ByteOrder.LITTLE_ENDIAN)
        .put(82).putInt(id).put(i.toByte()).put("HOLA          ".toByteArray()).array()
    for (i in 0..2) check(drafts.accept(fragment(i),100L+i)==null)
    val received = checkNotNull(drafts.accept(fragment(3),103))
    check(received.id==528 && received.text.startsWith("HOLA") && !drafts.incomplete)
    check(drafts.accept(fragment(0),100)==null && drafts.incomplete)
    check(drafts.accept(fragment(1,529),101)==null && !drafts.incomplete)
    drafts.accept(fragment(0),100)
    check(drafts.accept(fragment(1),15_100)==null && !drafts.incomplete)
    drafts.accept(fragment(0),101)
    check(drafts.accept(fragment(2),103)==null && !drafts.incomplete)
    check(drafts.accept(fragment(0).apply { set(7,0) },300)==null && !drafts.incomplete)
    println("OS 0.2 OK · perfil, permisos, copia, diagnóstico, correcciones, red y dictado")
}
