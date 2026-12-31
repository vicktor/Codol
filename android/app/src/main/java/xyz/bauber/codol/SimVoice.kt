package xyz.bauber.codol

import java.net.URL
import java.nio.ByteBuffer
import java.nio.ByteOrder
import javax.net.ssl.HttpsURLConnection

/** One consented foreground request, pinned to the paired server selected at activation.
 * No retries on a dropped request. A POST may already have created a pending action. */
internal class SimVoice {
    @Volatile private var canceled=false
    @Volatile private var transport:HttpsURLConnection?=null
    fun cancel() {
        canceled=true
        transport?.let { connection -> Thread { runCatching { connection.disconnect() } }.start() }
    }

    class Reply(val samples:ShortArray?=null, val dictated:ByteArray?=null,
                val pending:Boolean=false, val end:Boolean=false)
    class Refused(val status:Int):Exception()
    enum class Route(val path:String) { QUESTION("/voice"), SUMMARY("/summary"), NOTE("/dictate") }

    fun request(account:HubAccount03, profile:Profile, persona:String, mask:Int, memory:Boolean,
                route:Route, samples:ShortArray, session:String?):Reply {
        require(mask in 0..3 && (mask==0 || mask==profile.personal))
        require(if(route==Route.SUMMARY) mask>0 && samples.isEmpty() else samples.size in 4000..128000)
        require(route!=Route.NOTE || mask==0)
        require(session==null || (route==Route.QUESTION && mask==0 && HubProtocol03.id.matches(session)))
        val body=ByteBuffer.allocate(samples.size*2).order(ByteOrder.LITTLE_ENDIAN)
        body.asShortBuffer().put(samples)
        val http=URL(account.base+route.path).openConnection() as HttpsURLConnection
        transport=http
        try {
            check(!canceled)
            http.requestMethod="POST"
            http.instanceFollowRedirects=false
            http.useCaches=false
            http.connectTimeout=8000
            http.readTimeout=40000
            http.doOutput=true
            http.setFixedLengthStreamingMode(body.capacity())
            http.setRequestProperty("Authorization","Bearer "+account.token)
            http.setRequestProperty("Accept-Encoding","identity")
            http.setRequestProperty("Content-Type","application/vnd.codol.pcm-v2")
            http.setRequestProperty("X-Codol-OS","2")
            http.setRequestProperty("X-Codol-Options",
                listOf(profile.provider,profile.voice,profile.style,mask).joinToString(","))
            if(route==Route.QUESTION) {
                http.setRequestProperty("X-Codol-Assistant","3")
                if(persona in HubProtocol03.personas) http.setRequestProperty("X-Codol-Persona",persona)
                if(mask>0 && memory) http.setRequestProperty("X-Codol-Memory","1")
            }
            if(session!=null) http.setRequestProperty("X-Codol-Context",session)
            http.outputStream.use { check(!canceled); it.write(body.array()) }
            val code=http.responseCode
            if(code!=200) throw Refused(code)
            check(http.getHeaderField("X-Codol-OS")=="2" && !canceled)
            val note=route==Route.NOTE
            val expected=if(note) "text/plain; charset=us-ascii" else "application/octet-stream"
            check(expected.equals(http.contentType,true))
            val limit=if(note) 192 else 640000
            val size=http.contentLengthLong
            check(size in 1L..limit.toLong())
            val data=http.inputStream.use { HubProtocol03.read(it,limit) }
            check(data.size.toLong()==size && !canceled)
            if(note) {
                require(data.all { it.toInt() in 32..126 })
                return Reply(dictated=data)
            }
            val pending=http.getHeaderField("X-Codol-Action")?.let {
                require(HubProtocol03.id.matches(it))
                true
            } ?: false
            check(data.size%2==0)
            val pcm=ShortArray(data.size/2)
            ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN).asShortBuffer().get(pcm)
            data.fill(0)
            return Reply(samples=pcm,pending=pending,end=http.getHeaderField("X-Codol-End")=="1")
        } finally {
            body.array().fill(0)
            transport=null
            http.disconnect()
        }
    }
}
