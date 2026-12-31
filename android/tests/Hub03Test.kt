package xyz.bauber.codol

import com.google.zxing.BarcodeFormat
import com.google.zxing.BinaryBitmap
import com.google.zxing.PlanarYUVLuminanceSource
import com.google.zxing.common.HybridBinarizer
import com.google.zxing.qrcode.QRCodeReader
import com.google.zxing.qrcode.QRCodeWriter
import java.net.URLEncoder
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.security.MessageDigest
import org.json.JSONObject

/** Synthetic ESP-IDF app descriptor. Only the board can accept an owner signature. */
private fun envelope(build:String="20261231",name:String="codol_175"):ByteArray {
    val result=ByteArray(64+336)
    result[0]=1
    val b=ByteBuffer.wrap(result,64,336).slice().order(ByteOrder.LITTLE_ENDIAN)
    b.put(0,0xe9.toByte())
    b.put(1,1)
    b.putShort(12,9)
    b.put(23,1)
    b.putInt(28,256)
    b.putInt(32,0xabcd5432.toInt())
    build.toByteArray().copyInto(result,64+48)
    name.toByteArray().copyInto(result,64+80)
    MessageDigest.getInstance("SHA-256").digest(result.copyOfRange(64,result.size-32)).copyInto(result,result.size-32)
    return result
}

internal fun checkHub03() {
    val code="21a8".repeat(8)
    val base="https://relay.example:9443/family"
    val raw="codol://pair?server="+URLEncoder.encode(base,"UTF-8")+"&code="+code
    val inv=HubProtocol03.invite(raw)
    check(inv.base==base && inv.code==code && !inv.toString().contains(code))
    val acct=HubAccount03("$base/voice/",code)
    check(acct.voiceUrl=="$base/voice" && acct.base==base && !acct.toString().contains(code))
    fun fails(run:()->Any?)=check(runCatching { run() }.isFailure)
    for(token in listOf("bad","$code\n","Bearer $code","sk-$code","AIza$code","emp_$code","emps_$code"))
        fails { HubAccount03(base,token) }
    for(url in listOf("http://x","https://u@x","https://x/..","https://x/%2e","https://x:0",
        "https://x:65536","https://x\\@y","https://x/a//b","https://x#path","https://x?bearer=$code"))
        fails { HubProtocol03.base(url) }
    for(url in listOf("$raw&token=$code","$raw#","$raw&server=a",raw.dropLast(1),
        raw.replace("https","http"),raw.replace("pair?","other?"),raw.replace("code=","token=")))
        fails { HubProtocol03.invite(url) }
    val m=QRCodeWriter().encode(raw,BarcodeFormat.QR_CODE,600,600)
    val y=ByteArray(m.width*m.height){ i -> if(m[i%m.width,i/m.width]) 0 else -1 }
    val source=PlanarYUVLuminanceSource(y,m.width,m.height,0,0,m.width,m.height,false)
    val scanned=QRCodeReader().decode(BinaryBitmap(HybridBinarizer(source))).text
    check(scanned==raw && HubProtocol03.invite(scanned).base==base)
    check(HubProtocol03.personal(false,false)==0)
    check(HubProtocol03.personal(true,false)==1 && HubProtocol03.personal(false,true)==2)
    check(HubProtocol03.personal(true,true)==3)
    check(HubProtocol03.actionId(JSONObject().put("id",code))==code)
    val events=org.json.JSONArray().put(JSONObject().put("kind","reminder").put("id",code))
        .put(JSONObject().put("kind","washer").put("id",code))
        .put(JSONObject().put("kind","draft").put("id","ignored"))
    check(HubProtocol03.unread(JSONObject().put("events",events))==setOf(code))
    fails { HubProtocol03.actionId(JSONObject().put("id",code.uppercase())) }
    check(HubProtocol03.visible("abc\u202E\u0000x")=="abcx")
    check(HubProtocol03.color("#F99142")==0xf99142)
    fails { HubProtocol03.color("F99142") }
    val p=HubProtocol03.coat(2,0xe7ccff,0xff82ae,"savi",true,true,true)
    check(p.size==20 && p.take(12).map { it.toInt() and 255 }==
        listOf('K'.code,2,231,204,255,255,130,174,3,1,1,1) && p.drop(12).all { it.toInt()==0 })
    check(HubProtocol03.coat(0,0,0,"pelusa",false,true).drop(8).all { it.toInt()==0 })
    for(i in 0..3) check(HubProtocol03.coat(1,0,0,HubProtocol03.personas[i],true)[8].toInt()==i)
    fails { HubProtocol03.coat(3,0,0,"pelusa",false) }
    fails { HubProtocol03.coat(0,0,0,"unknown",false) }
    val w=HubProtocol03.washer()
    check(w.size==20 && w[0].toInt()=='H'.code && w[1].toInt()==1 && w.drop(2).all { it.toInt()==0 })
    check(HubProtocol03.classify(150f,30f,18)==true)
    check(HubProtocol03.classify(300f,30f,18)==false)
    for(d in listOf(Float.NaN,200f,290f)) check(HubProtocol03.classify(d,30f,18)==null)
    check(HubProtocol03.classify(50f,50f,121)==null && HubProtocol03.classify(500f,200f,1)==null)
    check(HubProtocol03.version(envelope())=="20261231")
    for(v in listOf("0","012","3.0","9999999999999999999","")) fails { HubProtocol03.version(envelope(v)) }
    fails { HubProtocol03.version(envelope(name="other")) }
    for(i in listOf(0,64,65,76,87,92,96,255,399)) {
        val data=envelope()
        data[i]=(data[i].toInt() xor 1).toByte()
        fails { HubProtocol03.version(data) }
    }
    fails { HubProtocol03.version(ByteArray(399)) }
    fails { HubProtocol03.version(ByteArray(HubProtocol03.maxImage+1)) }
    fails { HubProtocol03.read(envelope().inputStream(),399) }
    check(HubProtocol03.read(envelope().inputStream(),400).contentEquals(envelope()))
    check(HubHttp03.failure(HubHttp03.Status(401)).contains("vincular"))
    check(HubHttp03.failure(HubHttp03.Status(422),true).contains("firma"))
    println("Hub 0.3 OK · QR, consentimientos, perfil K, aviso H, ubicación y paquete OTA")
}

fun main(args:Array<String>) {
    checkHub03()
    if(args.isEmpty()) return
    // Host-only fixtures. No device, keys, or network.
    java.io.File(args.single(),"wire.bin").outputStream().use { out ->
        for(kind in 0..2) for(persona in HubProtocol03.personas) for(flags in 0..7)
            out.write(HubProtocol03.coat(kind,0xe7ccff,0xff82ae,persona,
                flags and 1!=0,flags and 2!=0,flags and 4!=0))
        out.write(HubProtocol03.washer())
    }
    java.io.File(args.single(),"envelope.bin").writeBytes(envelope())
}
