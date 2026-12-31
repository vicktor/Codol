package xyz.bauber.codol

import java.io.ByteArrayOutputStream
import java.net.URL
import java.net.URLStreamHandler
import java.security.cert.Certificate
import javax.net.ssl.HttpsURLConnection
import xyz.bauber.codol.SimVoice.Route

/** No sockets, TLS overrides or real credentials. Intercept URL construction in this test JVM. */
private class Exchange(url:URL):HttpsURLConnection(url) {
    val sent=ByteArrayOutputStream()
    var status=200
    var end=false
    var action:String?=null
    var text=false
    var data=byteArrayOf(1,2,-1,-1)
    var version="2"
    override fun connect()=Unit
    override fun disconnect()=Unit
    override fun usingProxy()=false
    override fun getCipherSuite()="mock"
    override fun getLocalCertificates():Array<Certificate>?=null
    override fun getServerCertificates()=emptyArray<Certificate>()
    override fun getOutputStream()=sent
    override fun getResponseCode()=status
    override fun getInputStream()=data.inputStream()
    override fun getContentLengthLong()=data.size.toLong()
    override fun getContentType()=if(text) "text/plain; charset=us-ascii" else "application/octet-stream"
    override fun getHeaderField(name:String?)=when(name) {
        "X-Codol-OS" -> version
        "X-Codol-End" -> if(end) "1" else null
        "X-Codol-Action" -> action
        else -> null
    }
}

fun main() {
    val account=HubAccount03("https://test.invalid","a".repeat(32))
    val session="12".repeat(16)
    val profile=Profile(provider=1,voice=2,style=3,personal=1)
    var configure:Exchange.()->Unit={}
    lateinit var seen:Exchange
    URL.setURLStreamHandlerFactory { protocol ->
        if(protocol!="https" && protocol!="http") return@setURLStreamHandlerFactory null
        object:URLStreamHandler() {
            override fun openConnection(url:URL):Exchange {
                check(url.protocol=="https" && url.host=="test.invalid")
                return Exchange(url).also { seen=it; it.configure() }
            }
        }
    }
    fun call(route:Route=Route.QUESTION,mask:Int=0,context:String?=null)=
        SimVoice().request(account,profile,"brisa",mask,true,route,
            ShortArray(if(route==Route.SUMMARY) 0 else 4000) { 0x3210 },context)
    configure={ end=true }
    val first=call(context=session)
    check(first.end && !first.pending && first.samples!!.contentEquals(shortArrayOf(513,-1)))
    check(!seen.instanceFollowRedirects && !seen.useCaches && seen.url.path=="/voice")
    check(seen.sent.size()==8000 && seen.sent.toByteArray().take(2)==listOf<Byte>(0x10,0x32))
    check(seen.getRequestProperty("X-Codol-Context")==session)
    check(seen.getRequestProperty("X-Codol-Assistant")=="3")
    check(seen.getRequestProperty("X-Codol-Persona")=="brisa")
    check(seen.getRequestProperty("X-Codol-Options")=="1,2,3,0")
    check(seen.getRequestProperty("X-Codol-Memory")==null)
    configure={ action=session }
    check(call(mask=1).pending)
    check(seen.getRequestProperty("X-Codol-Memory")=="1")
    check(seen.getRequestProperty("X-Codol-Options")=="1,2,3,1")
    check(seen.getRequestProperty("X-Codol-Context")==null)
    check(runCatching { call(mask=1,context=session) }.isFailure)
    check(runCatching { call(route=Route.NOTE,mask=1) }.isFailure)
    check(runCatching { call(route=Route.SUMMARY) }.isFailure)
    configure={}
    call(route=Route.SUMMARY,mask=1)
    check(seen.url.path=="/summary" && seen.sent.size()==0)
    configure={ text=true; data="NOTA".toByteArray() }
    check(call(route=Route.NOTE).dictated!!.contentEquals("NOTA".toByteArray()))
    check(seen.url.path=="/dictate")
    val invalid=listOf<Exchange.()->Unit>({ status=302 },{ status=401 },{ status=403 },
        { status=429 },{ data=ByteArray(640002) },{ data=ByteArray(3) },{ version="1" },
        { action="invalid" },{ text=true })
    for(bad in invalid) {
        configure=bad
        check(runCatching { call() }.isFailure)
    }
    println("HTTPS mock • PCM16 • voice/context • opt-in • action • summary • dictation • errors • OK")
}
