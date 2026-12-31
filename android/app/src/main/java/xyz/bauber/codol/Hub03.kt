package xyz.bauber.codol

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.app.KeyguardManager
import android.content.Intent
import android.os.Build
import android.text.InputFilter
import android.text.InputType
import android.view.View
import android.view.WindowManager
import android.widget.*
import java.text.DateFormat
import java.util.Date
import java.util.concurrent.Executors
import org.json.JSONObject

/** Recreate the private screens on each resume. Reject late callbacks after a switch or lock. */
internal class Hub03(val app:MainActivity) {
    private val worker=Executors.newSingleThreadExecutor()
    private var dialog:AlertDialog?=null
    private var deferred:(()->Unit)?=null
    private var epoch=0
    private var busy=false
    private var account:HubAccount03?=null
    private lateinit var status:TextView
    private lateinit var controls:LinearLayout
    private lateinit var feed:LinearLayout
    private lateinit var reply:TextView
    private lateinit var forward:CheckBox
    private var profileChoices:List<CheckBox> = emptyList()
    private var washerSession=-1
    private val geo=Places03(this)
    private var sentWasher:String?=null
    private val refresh=object:Runnable {
        override fun run() {
            if(!awake() || !forward.isChecked) return
            if(!app.os3 || app.session!=washerSession) { disconnected(); return }
            if(!busy && dialog?.isShowing!=true) events(true)
            app.handler.postDelayed(this,60_000)
        }
    }

    fun awake()=app.resumed && !app.isFinishing && !app.isDestroyed &&
        app.getSystemService(KeyguardManager::class.java)?.isDeviceLocked==false

    fun render(page:LinearLayout)=with(app) {
        val head=page.card()
        head.label("Empremta",22,paper,true,0)
        status=head.label("Accede a tu cuenta desde el móvil.",15,mint)
        controls=box()
        page.put(controls)
    }
    fun resume() {
        val expected=epoch
        worker.execute {
            val current=HubStore03.read(app)
            app.handler.post {
                if(epoch==expected && awake()) {
                    account=current
                    redraw()
                    val task=deferred
                    deferred=null
                    task?.invoke()
                }
            }
        }
    }
    fun pause() {
        epoch++
        disconnected()
        geo.stop()
        dialog?.dismiss()
        dialog=null
        account=null
        if(::reply.isInitialized) reply.text=""
        if(::feed.isInitialized) feed.removeAllViews()
        controls.removeAllViews()
        status.text=""
    }
    fun disconnected() {
        app.handler.removeCallbacks(refresh)
        washerSession=-1
        if(::forward.isInitialized) forward.isChecked=false
        profileChoices.forEach { it.isChecked=false }
    }
    fun destroy() { worker.shutdownNow() }
    private fun afterResume(task:()->Unit) {
        if(awake() && controls.childCount>0) task() else deferred=task
    }
    fun permission(code:Int):Boolean {
        when(code) {
            192 -> afterResume { app.say("Vuelve a elegir el lugar para usar la ubicación.") }
            193 -> afterResume { if(account!=null) enableAlerts() }
            else -> return false
        }
        return true
    }
    fun result(requestCode:Int,resultCode:Int,data:Intent?):Boolean {
        if(requestCode!=190 && requestCode!=191) return false
        if(resultCode!=Activity.RESULT_OK || data==null) return true
        if(requestCode==190) afterResume { pair(data.getStringExtra("invite").orEmpty()) }
        else data.data?.takeIf { it.scheme=="content" }?.let { uri ->
            afterResume {
                run("Validando el archivo…",true,task={
                    val image=requireNotNull(app.contentResolver.openInputStream(uri)).use {
                        HubProtocol03.read(it,HubProtocol03.maxImage)
                    }
                    val version=HubProtocol03.version(image)
                    version to image
                }) { (version,image) ->
                    val pin=secret("PIN de seis cifras",6,true)
                    ask("Actualizar a la versión $version",
                        "Usa una red Wi-Fi de confianza. El PIN viaja por HTTP a codol.local. Conecta el USB y abre mantenimiento en tu Còdol. La placa comprobará la firma antes de pedir BOOT.",
                        "Transferir",pin) {
                        val code=pin.text.toString()
                        pin.text.clear()
                        if(!code.matches(Regex("[0-9]{6}"))) app.say("Escribe seis cifras.")
                        else run("Transfiriendo por Wi-Fi…",true,task={ HubHttp03.upload(code,image) }) {
                            app.say("Comprueba la versión en Còdol y pulsa BOOT para instalarla.")
                        }
                    }
                }
            }
        }
        return true
    }
    private fun headline() { status.text=account?.base ?: "Sin vincular · El simulador funciona sin cuenta." }
    private fun redraw()=with(app) {
        controls.removeAllViews()
        headline()
        if(account==null) onboarding() else {
            assistant()
            household()
            accountPanel()
        }
        wardrobe()
        if(account!=null) geo.render(controls)
        with(controls.card()) {
            label("Actualización por Wi-Fi",19,paper,true,0)
            label("Para la 1.75C por USB. Elige un paquete .codol firmado por el propietario.")
            action("Elegir archivo firmado") {
                val intent=Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                runCatching { startActivityForResult(intent,191) }.onFailure { say("No hay selector de documentos.") }
            }
        }
    }
    private fun <T> run(label:String,ota:Boolean=false,quiet:Boolean=false,task:()->T,done:(T)->Unit) {
        if(!awake() || busy) { app.say("Espera a que termine la operación."); return }
        busy=true
        status.text=label
        val expected=epoch
        worker.execute {
            val result=runCatching { task() }
            app.handler.post {
                busy=false
                if(epoch==expected && awake()) {
                    headline()
                    result.mapCatching(done).onFailure {
                        if(quiet) status.text="No se han podido consultar los avisos."
                        else app.say(HubHttp03.failure(it,ota))
                    }
                }
            }
        }
    }
    fun request(path:String,data:JSONObject=JSONObject(),quiet:Boolean=false,done:(JSONObject)->Unit) {
        val user=account ?: return
        run("Consultando Empremta…",quiet=quiet,task={ HubHttp03.post(user,path,data) },done=done)
    }
    fun anchor(place:String,pair:Pair<Double,Double>?,done:()->Unit) {
        val user=account ?: return
        run("Guardando lugar…",task={ HubStore03.anchor(app,user,place,pair) }) { done() }
    }
    fun ask(title:String,message:String,positive:String,view:View?=null,accept:()->Unit) {
        if(!awake() || busy) return
        dialog?.dismiss()
        val builder=AlertDialog.Builder(app).setTitle(title).setMessage(message)
            .setNegativeButton("Cancelar",null)
            .setPositiveButton(positive) { _,_ -> if(awake() && !busy) accept() }
        if(view!=null) builder.setView(view)
        dialog=builder.create().apply {
            window?.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
            show()
        }
    }
    private fun secret(label:String,max:Int,number:Boolean=false)=app.input(label).apply {
        inputType=if(number) InputType.TYPE_CLASS_NUMBER or InputType.TYPE_NUMBER_VARIATION_PASSWORD
            else InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
        importantForAutofill=View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS
        filters=arrayOf(InputFilter.LengthFilter(max))
    }
    private fun onboarding()=with(app) {
        with(controls.card()) {
            label("Vincula este teléfono",19,paper,true,0)
            label("Usa el QR temporal de tu servidor de Còdol. Se leerá en el móvil y podrás comprobar la dirección antes de conectar.")
            action("Escanear QR",true) { startActivityForResult(Intent(app,Qr03Activity::class.java),190) }
            action("Pegar enlace de invitación") {
                val field=secret("codol://pair?…",769)
                ask("Invitación de un solo uso","Pega el enlace completo.","Revisar",field) {
                    pair(field.text.toString()); field.text.clear()
                }
            }
            action("Acceso manual al servidor") {
                val panel=box()
                val base=input("https://tu-servidor")
                val token=secret("Token de Còdol",129)
                panel.put(base); panel.put(token,12)
                ask("Acceso avanzado","Usa el token del relay de Còdol. Evita las claves de OpenAI, Gemini y Empremta.","Revisar",panel) {
                    val user=runCatching { HubAccount03(base.text.toString(),token.text.toString()) }.getOrNull()
                    token.text.clear()
                    if(user==null) say("Revisa la URL HTTPS y el token del relay.")
                    else confirmAccount(user.base) { user }
                }
            }
        }
    }
    private fun pair(uri:String) {
        val invite=runCatching { HubProtocol03.invite(uri) }.getOrNull()
        if(invite==null) app.say("Invitación incorrecta. Genera otro código.")
        else confirmAccount(invite.base,paired=true) { HubHttp03.pair(invite,"Mi Còdol · "+Build.MODEL) }
    }
    private fun confirmAccount(server:String,paired:Boolean=false,obtain:()->HubAccount03) {
        ask("¿Es tu servidor?","$server\n\nSolo continúa si reconoces la dirección. El simulador usará esta cuenta cuando elijas hablar con el servidor.","Vincular") {
            run("Vinculando…",task={
                val user=obtain()
                if(!paired) {
                    val info=HubHttp03.post(user,"account")
                    check(info.getString("id")=="master" || HubProtocol03.id.matches(info.getString("id")))
                }
                HouseJob03.stop(app)
                HubStore03.write(app,user)
                user
            }) { user ->
                account=user
                sentWasher=null
                redraw()
                app.say("Vinculado. Elige el servidor en el simulador para hablar.")
            }
        }
    }
    private fun forget() {
        disconnected()
        geo.stop()
        run("Desvinculando…",task={ HouseJob03.stop(app); HubStore03.clear(app) }) {
            account=null
            sentWasher=null
            redraw()
        }
    }
    private fun accountPanel()=with(app) {
        with(controls.card()) {
            label("Cuenta y dispositivos",19,paper,true,0)
            val detail=box()
            action("Consultar plan y accesos") {
                request("account") { info ->
                    detail.removeAllViews()
                    val own=info.getString("id")
                    val name=HubProtocol03.visible(info.getString("name"),64)
                    val plan=HubProtocol03.visible(info.getString("plan"),40)
                    val active=if(info.optBoolean("active",true)) "Activo" else "Inactivo"
                    val until=info.optLong("expires",0).let { if(it>0) "\nHasta "+date(it) else "" }
                    detail.label("$name\n$plan · $active$until",16,mint,true)
                    if(own=="master") detail.action("Vincular otro dispositivo por QR") {
                        request("pair-code") { invitation ->
                            val uri=invitation.getString("uri")
                            require(HubProtocol03.invite(uri).base==account?.base)
                            val end=invitation.getLong("expires")
                            require(end>now())
                            val view=ImageView(app).apply { setImageBitmap(Qr03Activity.qr(uri)); adjustViewBounds=true }
                            ask("Código de un solo uso","Válido hasta "+date(end)+". No compartas el código.","Cerrar",view) {}
                            val shown=dialog
                            handler.postDelayed({ shown?.dismiss() },minOf(end-now(),600)*1000)
                        }
                    }
                    val devices=info.getJSONArray("devices")
                    for(i in 0 until minOf(devices.length(),64)) {
                        val d=devices.getJSONObject(i)
                        if(d.getString("id")=="master") continue
                        val id=HubProtocol03.actionId(d)
                        val title=HubProtocol03.visible(d.getString("name"),60)
                        val isOn=d.getBoolean("active")
                        val state=if(!isOn) "Revocado" else if(own==id) "Este móvil" else "Activo"
                        detail.label("$title · $state")
                        if(isOn && (own=="master" || own==id)) detail.action("Revocar acceso") {
                            ask("¿Revocar $title?","Tendrá que vincularse con otra invitación.","Revocar") {
                                request("device-revoke",JSONObject().put("id",id)) { result ->
                                    check(result.getBoolean("ok"))
                                    if(id==own) forget() else { detail.removeAllViews(); say("Acceso revocado.") }
                                }
                            }
                        }
                    }
                }
            }
            put(detail)
            action("Olvidar cuenta en este móvil") {
                ask("¿Borrar la vinculación local?","Se eliminarán el token y tus lugares y se cancelarán los avisos periódicos. Para invalidar el acceso también en el servidor, usa Revocar acceso.","Olvidar") { forget() }
            }
        }
    }
    private fun now()=System.currentTimeMillis()/1000
    private fun date(seconds:Long)=DateFormat.getDateTimeInstance(DateFormat.SHORT,DateFormat.SHORT).format(Date(seconds*1000))
    private fun assistant()=with(app) {
        with(controls.card()) {
            label("Habla con Pelusa",19,paper,true,0)
            label("Prueba «Recuérdame comprar leche cuando salga del trabajo» o «Enciende la luz del salón».")
            val prompt=input("¿Qué necesitas?").apply {
                inputType=InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_CAP_SENTENCES or InputType.TYPE_TEXT_FLAG_MULTI_LINE
                filters=arrayOf(InputFilter.LengthFilter(256))
            }
            put(prompt,12)
            label("Permisos para esta consulta",14,mint,true)
            val calendar=option("Agenda de Empremta")
            val mail=option("Correo de Empremta")
            val notes=option("Buscar en la memoria de Empremta")
            action("Consultar",true) {
                val text=prompt.text.toString().trim()
                if(text.isEmpty()) { say("Escribe tu pregunta."); return@action }
                val mask=HubProtocol03.personal(calendar.isChecked,mail.isChecked)
                val memory=notes.isChecked
                listOf(calendar,mail,notes).forEach { it.isChecked=false }
                query(text,mask,memory)
            }
            reply=label("",16,paper)
            label("Activa solo el permiso que necesites. La cuenta y los recordatorios del servidor pueden compartirse con otros dispositivos.",13)
        }
    }
    private fun query(text:String,mask:Int=0,memory:Boolean=false) {
        val body=JSONObject().put("text",text).put("personal",mask).put("memory",memory)
        request("assistant",body) { result ->
            reply.text=HubProtocol03.visible(result.getString("text"),2048)
            val action=result.optJSONObject("action")
            if(action!=null) review(action)
            else if(mask==0 && !memory) app.say("Respuesta disponible en Pelusa.")
        }
    }
    private fun review(action:JSONObject) {
        val id=HubProtocol03.actionId(action)
        val kind=action.getString("kind")
        val end=action.getLong("expires")
        val preview=action.getString("preview")
        require(preview.isNotBlank() && preview==HubProtocol03.visible(preview,1024))
        val draft=kind=="draft"
        val title=when(kind) {
            "draft" -> "Revisar borrador"
            "memory" -> "Memoria de Còdol"
            "reminder" -> "Recordatorio"
            "forget","cancel" -> "Eliminar"
            "light" -> "Iluminación"
            "cover" -> "Persianas"
            "climate" -> "Termostato"
            else -> return app.say("Acción sin soporte en esta versión.")
        }
        val notice=if(draft) NotificationRelay.latest(app)?.takeIf { it.canReply } else null
        val destination=if(!draft) "" else if(notice!=null) "\n\nPara "+notice.title+" · "+notice.app+
            "\nSe abrirá el editor. Revisa la conversación antes de enviar." else "\n\nFalta una notificación a la que puedas responder."
        fun submit(accept:Boolean) {
            if(!awake() || now()>=end) return app.say("Acción caducada. Vuelve a pedirla.")
            if(accept && draft && (notice==null || NotificationRelay.latest(app)!==notice))
                return app.say("La conversación ha cambiado. Revisa tus avisos.")
            request("confirm",JSONObject().put("id",id).put("accept",accept)) { result ->
                reply.text=HubProtocol03.visible(result.getString("text"),512)
                app.say(reply.text.toString())
                feed.removeAllViews()
                if(accept && draft && notice!=null) {
                    if(NotificationRelay.latest(app)===notice) app.compose(preview)
                    else app.say("La conversación ha cambiado. No se ha enviado nada.")
                }
            }
        }
        if(end<=now()) return app.say("Propuesta caducada.")
        val builder=AlertDialog.Builder(app).setTitle(title).setMessage(preview+destination+"\n\nCaduca a las "+date(end))
            .setNegativeButton("Descartar") { _,_ -> submit(false) }
            .setNeutralButton("Más tarde",null)
        if(!draft || notice!=null) builder.setPositiveButton(if(draft) "Abrir editor" else "Confirmar") { _,_ -> submit(true) }
        dialog?.dismiss()
        val shown=builder.create()
        dialog=shown
        shown.window?.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        shown.show()
        app.handler.postDelayed({ shown.dismiss() },minOf(120,end-now())*1000)
    }
    private lateinit var alertsButton:Button
    private fun enableAlerts() {
        if(HouseJob03.start(app)) {
            alertsButton.text="Desactivar avisos periódicos"
            app.say("Android comprobará si hay novedades cuando la batería y la red lo permitan.")
        } else app.say("Revisa los permisos y el canal de notificaciones.")
    }
    private fun household()=with(app) {
        with(controls.card()) {
            label("Mi casa",19,paper,true,0)
            label("Home Assistant · Solo los dispositivos que haya autorizado el administrador.")
            val details=box()
            action("Consultar casa y lavadora") {
                request("home") { data -> showHome(details,data) }
            }
            put(details)
        }
        with(controls.card()) {
            label("Avisos y tareas",19,paper,true,0)
            label("Comprueba los recordatorios, la lavadora y las acciones que pidieron confirmación en el simulador.")
            action("Revisar pendientes",true) { events(false) }
            feed=box()
            put(feed)
            val off="Activar avisos periódicos"
            alertsButton=action(if(HouseJob03.active(app)) "Desactivar avisos periódicos" else off) {
                when {
                    HouseJob03.active(app) -> { HouseJob03.stop(app); alertsButton.text=off }
                    Build.VERSION.SDK_INT>=33 && !HouseJob03.allowed(app) ->
                        requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS),193)
                    else -> enableAlerts()
                }
            }
            label("Android revisará tus avisos aproximadamente cada 15 minutos. Reactívalos después de reiniciar el móvil.",13)
            forward=option("Avisar a Còdol cuando termine la lavadora")
            label("Con la app abierta, USB conectado y Bluetooth activo en OS 0.3. Activa Sugerencias de Pelusa en la placa. Se comprueba cada minuto y solo se envía la señal de fin.",13)
            forward.setOnCheckedChangeListener { _,yes ->
                handler.removeCallbacks(refresh)
                if(yes && os3) { washerSession=session; handler.post(refresh) }
                else if(yes) { forward.isChecked=false; say("Primero conecta tu Còdol con OS 0.3.") }
            }
        }
    }
    private fun showHome(out:LinearLayout,data:JSONObject)=with(app) {
        out.removeAllViews()
        val phase=when(data.optString("washer")) {
            "running" -> "En marcha"
            "finished" -> "Ha terminado"
            "idle" -> "En reposo"
            else -> "Sin datos"
        }
        fun unit(item:JSONObject,key:String,unit:String)=item.optDouble(key).let { if(it.isFinite()) " · $it $unit" else "" }
        out.label("Lavadora · $phase"+unit(data,"power","W"),16,mint,true)
        for(group in listOf("lights","covers","climates")) {
            val rows=data.optJSONArray(group) ?: continue
            for(i in 0 until minOf(rows.length(),16)) {
                val row=rows.getJSONObject(i)
                val name=HubProtocol03.visible(row.getString("name"),64)
                val state=when(row.optString("state")) {
                    "on" -> "Encendida"
                    "off" -> "Apagada"
                    "open" -> "Subida"
                    "closed" -> "Bajada"
                    "opening","closing" -> "En movimiento"
                    else -> "Sin datos"
                }
                when(group) {
                    "lights" -> {
                        out.label("Luz · $name · $state",15,paper,true,16)
                        if(state!="Encendida") out.action("Encender") { query("Enciende la luz del $name") }
                        if(state!="Apagada") out.action("Apagar") { query("Apaga la luz del $name") }
                    }
                    "covers" -> {
                        out.label("Persiana · $name · $state",15,paper,true,16)
                        out.action("Subir") { query("Sube la persiana del $name") }
                        out.action("Bajar") { query("Baja la persiana del $name") }
                    }
                    "climates" -> {
                        out.label("Termostato · $name"+unit(row,"current","°C")+unit(row,"target","°C fijados"),15,paper,true,16)
                        out.action("Cambiar temperatura") {
                            val value=input("18 a 26 °C").apply { inputType=InputType.TYPE_CLASS_NUMBER }
                            ask("Temperatura de $name","Elige la temperatura que quieres mantener.","Revisar",value) {
                                val degrees=value.text.toString().toIntOrNull()
                                if(degrees!=null && degrees in 18..26) query("Pon el termostato del $name a $degrees grados")
                                else say("Indica entre 18 y 26 grados.")
                            }
                        }
                    }
                }
            }
        }
    }
    private fun events(automatic:Boolean):Unit=with(app) {
        val payload=JSONObject()
        if(automatic) payload.put("personal",0)
        request("events",payload,quiet=automatic) { data ->
            val list=data.getJSONArray("events")
            val actions=data.getJSONArray("actions")
            if(!automatic) {
                feed.removeAllViews()
                for(i in 0 until minOf(actions.length(),32)) {
                    val item=actions.getJSONObject(i)
                    if(item.getLong("expires")<=now()) continue
                    feed.label(HubProtocol03.visible(item.getString("preview"),256),15,paper)
                    feed.action("Revisar acción") { runCatching { review(item) }.onFailure { say("Acción no válida.") } }
                }
            }
            var newest:Pair<String,Long>?=null
            for(i in 0 until minOf(list.length(),128)) {
                val event=list.getJSONObject(i)
                val id=HubProtocol03.actionId(event)
                val washer=event.getString("kind")=="washer"
                val at=event.getLong("at")
                if(washer && now()-at in 0..300 && at>(newest?.second ?: 0)) newest=id to at
                if(!automatic) {
                    feed.label(date(at),13,mint,true,16)
                    feed.label(HubProtocol03.visible(event.getString("text"),512),16,paper)
                    feed.action("Marcar como leído en la cuenta") {
                        request("ack",JSONObject().put("id",id)) { ok ->
                            check(ok.getBoolean("ok"))
                            events(false)
                        }
                    }
                }
            }
            newest?.first?.let { id ->
                if(forward.isChecked && os3 && washerSession==session && id!=sentWasher &&
                    sendOs(listOf(HubProtocol03.washer()))) sentWasher=id
            }
            if(!automatic && feed.childCount==0) feed.label("Al día · Sin pendientes",15,mint)
        }
    }
    private fun wardrobe()=with(app) {
        val prefs=getSharedPreferences("os03",0)
        var fur=prefs.getInt("fur",0xfff0d7)
        var accent=prefs.getInt("accent",0xf99142)
        var kind=prefs.getInt("kind",0)
        var name=prefs.getString("petName","Pelusa").orEmpty()
        var persona=prefs.getString("persona","pelusa").orEmpty()
        with(controls.card()) {
            label("Pelusa y compañía",19,paper,true,0)
            val summary=label("",16,mint,true)
            val swatch=label("",16,paper)
            swatch.gravity=android.view.Gravity.CENTER
            fun update() {
                summary.text="$name · "+persona.replaceFirstChar { c -> c.uppercase() }
                swatch.text=if(kind==0) "●" else if(kind==1) "◆" else "★"
                swatch.setTextColor(accent or 0xff000000.toInt())
                swatch.background=shape(fur or 0xff000000.toInt(),14)
            }
            update()
            fun save() {
                prefs.edit().putString("petName",name).putInt("kind",kind).putInt("accent",accent).putInt("fur",fur)
                    .putString("persona",persona).putInt("personaIndex",HubProtocol03.personas.indexOf(persona)).apply()
                update()
                say("Guardado en el móvil. Abre el simulador para ver los cambios.")
            }
            val catalog=box()
            if(account!=null) action("Descargar catálogo") {
                request("catalog") { data ->
                    catalog.removeAllViews()
                    val pets=data.getJSONArray("pets")
                    val voices=data.getJSONArray("personas")
                    catalog.label("Aspecto",16,paper,true)
                    for(i in 0 until minOf(pets.length(),16)) {
                        val item=pets.getJSONObject(i)
                        val coat=HubProtocol03.color(item.getString("fur"))
                        val tone=HubProtocol03.color(item.getString("accent"))
                        val type=item.getInt("kind")
                        val title=HubProtocol03.visible(item.getString("name"),30)
                        require(type in 0..2 && title.isNotEmpty())
                        catalog.action(title) {
                            kind=type; fur=coat; accent=tone; name=title
                            save()
                        }.apply {
                            background=shape(coat or 0xff000000.toInt(),14)
                            setTextColor(if(android.graphics.Color.luminance(coat or 0xff000000.toInt())>.35) night else paper)
                        }
                    }
                    catalog.label("Personalidad",16,paper,true,16)
                    for(i in 0 until minOf(voices.length(),8)) {
                        val item=voices.getJSONObject(i)
                        val slug=item.getString("id")
                        if(slug !in HubProtocol03.personas) continue
                        catalog.label(HubProtocol03.visible(item.getString("description"),128))
                        catalog.action(HubProtocol03.visible(item.getString("name"),30)) {
                            persona=slug
                            save()
                        }
                    }
                    catalog.action("Cerrar catálogo") { catalog.removeAllViews() }
                }
            } else label("Vincula la cuenta para descargar más aspectos y personalidades.")
            put(catalog)
            label("Perfil para la placa",16,paper,true,18)
            label("Cada envío reemplaza las preferencias anteriores. La placa utiliza la cuenta de su propio servidor de voz. Comprueba esa cuenta antes de autorizar.")
            val assistant=option("Activar acciones del asistente")
            val memory=option("Permitir consultas a memoria de Empremta")
            memory.active(false)
            assistant.setOnCheckedChangeListener { _,yes ->
                memory.active(yes)
                if(!yes) memory.isChecked=false
            }
            val trained=option("Preferir mi voz entrenada · experimental")
            profileChoices=listOf(assistant,memory,trained)
            label("Filtro local de activación. Se aprende durante el entrenamiento. No identifica al propietario ni autoriza acciones.",13)
            action("Revisar envío a Còdol") {
                if(!os3) { say("Conecta Còdol OS 0.3 por Bluetooth y mantén el USB conectado."); return@action }
                val frame=HubProtocol03.coat(kind,fur,accent,persona,assistant.isChecked,memory.isChecked,trained.isChecked)
                val details=listOf(assistant,memory,trained).joinToString("\n") { (if(it.isChecked) "✓ " else "– ")+it.text }
                val sessionNow=session
                ask("$name · $persona","$details\n\nPulsa BOOT en la placa para aplicar estos cambios.","Enviar") {
                    if(sessionNow!=session || !os3) say("El enlace ha cambiado. Revisa el perfil.")
                    else if(sendOs(listOf(frame))) {
                        assistant.isChecked=false
                        trained.isChecked=false
                        say("Perfil enviado por Bluetooth. Revisa Còdol.")
                    }
                }
            }
        }
    }
}
