package xyz.bauber.codol

import java.io.IOException
import java.net.HttpURLConnection
import java.net.Proxy
import java.net.URI
import javax.net.ssl.HttpsURLConnection
import org.json.JSONObject

/** Account traffic uses HTTPS only. The local portal accepts only its own PIN/session header.
 * There is no shared bearer, redirect or implicit retry for commands. */
internal object HubHttp03 {
    class Status(val status:Int):IOException()
    private const val portal="http://codol.local/api/"
    private val routes=setOf("account","device-revoke","pair-code","catalog","assistant","events","home","location","confirm","ack")
    fun pair(invite:HubInvite03,name:String):HubAccount03 {
        val uri=invite.base+"/v3/pair"
        val payload=JSONObject().put("code",invite.code).put("name",name.take(40))
        val reply=request(uri,null,payload.toString().toByteArray(),null)
        HubProtocol03.actionId(reply)
        return HubAccount03(invite.base,reply.getString("token"))
    }
    fun post(account:HubAccount03,route:String,body:JSONObject=JSONObject()):JSONObject {
        require(route in routes)
        return request(account.base+"/v3/$route",account.token,body.toString().toByteArray(),null)
    }
    fun upload(pin:String,image:ByteArray) {
        require(pin.matches(Regex("[0-9]{6}")))
        val version=HubProtocol03.version(image)
        val status=request(portal+"status",null,null,null)
        require(!status.getBoolean("sim") && status.getBoolean("usb") && !status.getBoolean("locked") &&
            status.getInt("seconds")>20 && status.getString("stage") in setOf("idle","error"))
        require(status.getString("version").toLong()<=version.toLong())
        val key=request(portal+"pair",null,byteArrayOf(),pin).getString("token")
        require(HubProtocol03.id.matches(key))
        try {
            check(request(portal+"update",null,image,key).getBoolean("ok"))
        } catch(e:Exception) {
            runCatching { request(portal+"logout",null,byteArrayOf(),key) }
            throw e
        }
    }
    private fun request(uri:String,bearer:String?,data:ByteArray?,pin:String?):JSONObject {
        val local=uri.startsWith(portal)
        require(!local || bearer==null)
        require(local || (pin==null && uri.startsWith("https://")))
        val url=URI(uri).toURL()
        val c=(if(local) url.openConnection(Proxy.NO_PROXY) else url.openConnection()) as HttpURLConnection
        try {
            check(local || c is HttpsURLConnection)
            c.connectTimeout=9000
            c.readTimeout=if(local && data!=null && data.isNotEmpty()) 90_000 else 25_000
            c.instanceFollowRedirects=false
            c.useCaches=false
            c.requestMethod=if(data==null) "GET" else "POST"
            c.setRequestProperty("Accept","application/json")
            c.setRequestProperty("Cache-Control","no-store")
            if(bearer!=null) c.setRequestProperty("Authorization","Bearer $bearer")
            if(pin!=null) c.setRequestProperty("X-Codol",pin)
            if(local) c.setRequestProperty("Origin","http://codol.local")
            if(data!=null) {
                c.doOutput=true
                c.setFixedLengthStreamingMode(data.size)
                c.setRequestProperty("Content-Type",if(local) "application/octet-stream" else "application/json")
                c.outputStream.use { stream ->
                    var offset=0
                    while(offset<data.size) {
                        if(Thread.currentThread().isInterrupted) throw IOException()
                        val size=minOf(data.size-offset,16384)
                        stream.write(data,offset,size)
                        offset+=size
                    }
                }
            }
            if(c.responseCode !in 200..299) throw Status(c.responseCode)
            require(c.contentType?.substringBefore(';')?.trim()?.equals("application/json",true)==true)
            return c.inputStream.use { JSONObject(HubProtocol03.read(it,131072).toString(Charsets.UTF_8)) }
        } finally { c.disconnect() }
    }
    fun failure(t:Throwable,ota:Boolean=false):String {
        val code=(t as? Status)?.status
        if(ota) return when(code) {
            401 -> "El PIN ha caducado o no coincide. Vuelve a abrir mantenimiento."
            409,429 -> "Panel ocupado o bloqueado. Sal de mantenimiento y vuelve a entrar."
            422 -> "La placa ha rechazado el paquete. Revisa firma, modelo y versión."
            else -> "Comprueba la red local, USB, el archivo firmado y la versión de la placa. Mira su pantalla antes de repetir."
        }
        return when(code) {
            400,422 -> "Datos no admitidos por el servidor. Revisa la petición."
            401 -> "El código o la sesión ya no son válidos. Vuelve a vincular."
            402 -> "Revisa el estado de la suscripción en Empremta."
            403 -> "La cuenta no autoriza esta operación."
            404,410 -> "La petición ha caducado o el servidor no ofrece esta función."
            409 -> "Operación en curso o resuelta. Actualiza el estado."
            429 -> "Demasiados intentos. Espera antes de repetir."
            else -> "Revisa la conexión HTTPS y la configuración del servidor de Còdol 0.3."
        }
    }
}

