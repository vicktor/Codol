package xyz.bauber.codol

import java.io.ByteArrayOutputStream
import java.io.InputStream
import java.net.URI
import java.net.URLDecoder
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.security.MessageDigest
import org.json.JSONObject

/** Only a short-lived pairing code may travel in a QR. Never include a bearer in toString. */
internal class HubInvite03(val base:String, val code:String)
internal class HubAccount03(url:String, val token:String) {
    val base=HubProtocol03.base(url)
    val voiceUrl="$base/voice"
    init {
        require(token.matches(Regex("[A-Za-z0-9._~-]{32,128}")))
        require(listOf("sk-","aiza","aq.","emp_","emps_").none { token.startsWith(it,true) })
    }
}

internal object HubProtocol03 {
    val personas=listOf("pelusa","brisa","xispa","savi")
    val id=Regex("[0-9a-f]{32}")
    private val format=Regex("https://[a-zA-Z0-9.-]+(:[0-9]{1,5})?(/[a-zA-Z0-9._~-]+)*")
    fun base(value:String):String {
        val s=value.trim().removeSuffix("/").removeSuffix("/voice")
        require(s.length in 9..240 && format.matches(s))
        val u=URI(s)
        require(u.host!=null && u.host.length in 1..220 && !u.host.endsWith(".") &&
            (u.port==-1 || u.port in 1..65535) && u.normalize()==u &&
            u.path.split('/').none { it=="." || it==".." })
        return s
    }
    fun invite(value:String):HubInvite03 {
        require(value.length<=768)
        val u=URI(value.trim())
        require(u.scheme=="codol" && u.rawAuthority=="pair" && u.rawPath.isEmpty() && u.rawFragment==null)
        val q=requireNotNull(u.rawQuery).split('&')
        require(q.size==2)
        val fields=q.associate { it.substringBefore('=') to URLDecoder.decode(it.substringAfter('=',""),"UTF-8") }
        val url=base(fields.getValue("server"))
        val code=fields.getValue("code")
        require(id.matches(code))
        return HubInvite03(url,code)
    }
    fun color(hex:String):Int {
        require(Regex("#[0-9a-fA-F]{6}").matches(hex))
        return hex.substring(1).toInt(16)
    }
    fun coat(kind:Int, fur:Int, accent:Int, persona:String, enabled:Boolean,memory:Boolean=false,
             trained:Boolean=false):ByteArray {
        require(kind in 0..2 && fur in 0..0xffffff && accent in 0..0xffffff && persona in personas)
        return ByteArray(20).also { b ->
            b[0]='K'.code.toByte(); b[1]=kind.toByte()
            for(i in 0..2) {
                b[2+i]=(fur ushr (16-8*i)).toByte()
                b[5+i]=(accent ushr (16-8*i)).toByte()
            }
            b[8]=personas.indexOf(persona).toByte()
            b[9]=if(enabled) 1 else 0
            b[10]=if(enabled && memory) 1 else 0
            b[11]=if(trained) 1 else 0
        }
    }
    fun washer()=ByteArray(20).also { it[0]='H'.code.toByte(); it[1]=1 }
    fun read(input:InputStream,limit:Int):ByteArray {
        val buf=ByteArray(16384)
        val output=ByteArrayOutputStream()
        while(true){
            val n=input.read(buf)
            if(n<0) return output.toByteArray()
            require(n>0 && n<=limit-output.size())
            output.write(buf,0,n)
        }
    }
    const val maxImage=6*1024*1024+64
    /** Match firmar.py. The device verifies the owner signature before it prompts for BOOT. */
    fun version(bytes:ByteArray):String {
        val len=bytes.size-64
        require(bytes.size in 400..maxImage && len%16==0 && bytes.take(64).any { it.toInt()!=0 })
        val b=ByteBuffer.wrap(bytes,64,len).slice().order(ByteOrder.LITTLE_ENDIAN)
        val count=b[1].toInt()
        require((b[0].toInt() and 255)==233 && count in 1..16 && b.getShort(12).toInt()==9 &&
            b[23].toInt()==1 && b.getInt(28)>=256 && b.getInt(32)==0xabcd5432.toInt())
        fun tag(offset:Int)=String(bytes,64+offset,32,Charsets.US_ASCII).substringBefore('\u0000')
        require(tag(80)=="codol_175")
        val version=tag(48)
        require(Regex("[1-9][0-9]{0,17}").matches(version))
        var cursor=24
        repeat(count) {
            require(cursor<=len-40)
            val size=b.getInt(cursor+4)
            require(size in 0..(len-cursor-40))
            cursor+=8+size
        }
        require(((cursor+16) and -16)+32==len)
        val sha=MessageDigest.getInstance("SHA-256")
        sha.update(bytes,64,len-32)
        require(MessageDigest.isEqual(bytes.copyOfRange(bytes.size-32,bytes.size),sha.digest()))
        return version
    }

    /** Do not turn coarse, stale or boundary samples into an exit event. */
    fun classify(distance:Float, accuracy:Float, ageSeconds:Long):Boolean? = when {
        !distance.isFinite() || !accuracy.isFinite() || ageSeconds !in 0..120 ||
            distance<0 || accuracy !in 1f..120f -> null
        distance+accuracy<=180 -> true
        distance-accuracy>=270 -> false
        else -> null
    }
    fun personal(calendar:Boolean,email:Boolean)=(if(calendar) 1 else 0) or (if(email) 2 else 0)
    fun actionId(v:JSONObject):String = v.getString("id").also { require(id.matches(it)) }
    fun unread(data:JSONObject):Set<String> {
        val events=data.getJSONArray("events")
        return (0 until minOf(events.length(),128)).mapNotNull { i ->
            val item=events.getJSONObject(i)
            if(item.getString("kind") !in setOf("washer","reminder")) null else actionId(item)
        }.toSet()
    }
    fun visible(s:String,max:Int=256)=s.filterNot { it.isISOControl() && it!='\n' ||
        it in '\u202A'..'\u202E' || it in '\u2066'..'\u2069' }.trim().take(max)
}

