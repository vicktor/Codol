package xyz.bauber.codol

import android.Manifest
import android.annotation.SuppressLint
import android.content.pm.PackageManager
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.os.Bundle
import android.os.SystemClock
import android.widget.CheckBox
import android.widget.LinearLayout
import android.widget.TextView
import org.json.JSONObject

/** Optional foreground checks. No geofencing service, coordinates never leave this handset. */
internal class Places03(private val hub:Hub03) : LocationListener {
    private val app=hub.app
    private val manager get()=app.getSystemService(LocationManager::class.java)
    private lateinit var watch:CheckBox
    private lateinit var status:TextView
    private var setting:String?=null
    private var anchors=emptyMap<String,Pair<Double,Double>>()
    private val states=mutableMapOf<String,Boolean>()
    private val timeout=Runnable {
        if(setting!=null) {
            stop()
            status.text="Falta una posición precisa. Comprueba el GPS y vuelve a intentarlo."
        }
    }
    fun render(root:LinearLayout)=with(app) {
        with(root.card()) {
            label("Lugares",19,paper,true,0)
            label("Guarda el punto donde estás. El móvil solo comparte con tu servidor si estás dentro o fuera de casa o del trabajo. Para detectar cambios, mantén la app abierta y el móvil desbloqueado.")
            status=label("Ubicación en pausa",15,mint)
            for((place,title) in listOf("home" to "Casa","work" to "Trabajo")) {
                action("Guardar aquí · $title") {
                    hub.ask("¿Guardar $title aquí?","Se sustituirá la posición anterior y se comunicará al servidor que estás en este lugar.","Guardar") {
                        watch.isChecked=false
                        begin(place)
                    }
                }
            }
            action("Olvidar un lugar") {
                val choices=arrayOf("Casa","Trabajo")
                android.app.AlertDialog.Builder(app).setItems(choices) { _,index ->
                    watch.isChecked=false
                    stop()
                    val place=if(index==0) "home" else "work"
                    hub.anchor(place,null) { states.remove(place); status.text="Punto eliminado." }
                }.setNegativeButton("Cancelar",null).show()
            }
            watch=option("Detectar entradas y salidas con la app abierta")
            watch.setOnCheckedChangeListener { _,yes -> if(yes) begin(null) else stop() }
            action("Cancelar ubicación") { watch.isChecked=false; stop() }
            label("Activa esta opción de nuevo si sales de Mi Còdol. No se registra una ruta.",13)
        }
    }
    fun stop() {
        setting=null
        states.clear()
        anchors=emptyMap()
        app.handler.removeCallbacks(timeout)
        runCatching { manager?.removeUpdates(this) }
        if(::status.isInitialized) status.text="Ubicación en pausa"
    }
    @SuppressLint("MissingPermission")
    private fun begin(place:String?) {
        stop()
        if(!hub.awake()) return
        if(app.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)!=PackageManager.PERMISSION_GRANTED) {
            watch.isChecked=false
            app.requestPermissions(arrayOf(Manifest.permission.ACCESS_COARSE_LOCATION,Manifest.permission.ACCESS_FINE_LOCATION),192)
            return
        }
        runCatching {
            val service=requireNotNull(manager)
            setting=place
            if(place==null) {
                anchors=HubStore03.anchors(app)
                if(anchors.isEmpty()) { watch.isChecked=false; app.say("Primero guarda casa o trabajo."); return }
            }
            val sources=listOf(LocationManager.NETWORK_PROVIDER,LocationManager.GPS_PROVIDER).filter {
                service.isProviderEnabled(it)
            }
            check(sources.isNotEmpty())
            for(source in sources) {
                service.requestLocationUpdates(source,if(place==null) 60_000L else 2000L,0f,this)
            }
            status.text="Esperando una posición precisa…"
            if(place!=null) app.handler.postDelayed(timeout,45_000)
        }.onFailure { watch.isChecked=false; stop(); app.say("Comprueba los permisos y activa la ubicación.") }
    }
    override fun onLocationChanged(p:Location) {
        if(!hub.awake() || !p.hasAccuracy()) return
        val age=(SystemClock.elapsedRealtimeNanos()-p.elapsedRealtimeNanos)/1_000_000_000L
        val marker=setting
        if(marker!=null) {
            if(age !in 0..15 || p.accuracy !in 1f..50f) return
            val point=p.latitude to p.longitude
            stop()
            hub.anchor(marker,point) {
                status.text="Lugar guardado. Activa la detección para recibir avisos."
                send(marker,true) { status.text="Punto guardado. Activa la detección para recibir avisos." }
            }
        } else if(watch.isChecked) {
            for((place,anchor) in anchors) {
                val result=FloatArray(1)
                Location.distanceBetween(p.latitude,p.longitude,anchor.first,anchor.second,result)
                val inside=HubProtocol03.classify(result[0],p.accuracy,age) ?: continue
                if(states[place]!=inside) {
                    send(place,inside) {
                        if(watch.isChecked && anchors[place]==anchor) {
                            states[place]=inside
                            status.text=states.entries.joinToString(" · ") {
                                (if(it.key=="home") "Casa" else "Trabajo") + if(it.value) " ✓" else " · fuera"
                            }
                        }
                    }
                    break
                }
            }
        }
    }
    private fun send(place:String,inside:Boolean,done:()->Unit) {
        hub.request("location",JSONObject().put("place",place).put("inside",inside)) {
            check(it.getBoolean("ok"))
            done()
        }
    }
    override fun onProviderEnabled(provider:String) {}
    override fun onProviderDisabled(provider:String) {}
    @Deprecated("Compatibility with pre-30 location providers")
    override fun onStatusChanged(provider:String?,status:Int,extras:Bundle?) {}
}
