package xyz.bauber.codol

import android.Manifest
import android.annotation.SuppressLint
import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.os.*
import android.util.AtomicFile
import android.view.*
import android.widget.*
import java.io.File
import java.time.ZonedDateTime
import java.util.UUID
import java.util.concurrent.Executors
import xyz.bauber.codol.SimNative as S
import xyz.bauber.codol.SimVoice.Route

/** The virtual board has no BLE, GPIO or network service of its own.
 * Its only outbound requests are explicit foreground voice sessions. */
class SimulatorActivity:Activity(), SensorEventListener {
    private val main=Handler(Looper.getMainLooper())
    private val net=Executors.newSingleThreadExecutor()
    private val audio by lazy { SimAudio(this,main) }
    private val sensors by lazy { getSystemService(SensorManager::class.java) }
    private val bank by lazy { AtomicFile(File(noBackupFilesDir,"virtual-voice-03.bin")) }
    private val preferences by lazy { getSharedPreferences("os03",MODE_PRIVATE) }
    private lateinit var screen:SimPanel
    private lateinit var message:TextView
    private lateinit var indicator:TextView
    private lateinit var statistics:TextView
    private lateinit var power:Button
    private lateinit var speak:Button
    private lateinit var wake:Button
    private lateinit var online:Button
    private lateinit var flip:Button
    private lateinit var motion:Button
    private lateinit var review:Button
    private lateinit var scroll:ScrollView
    private var dialog:AlertDialog?=null
    private val state=IntArray(25)
    private var profile=Profile()
    private var active=false
    private var usb=true
    private var battery=85
    private var mode=S.READY
    private var since=0
    private var touched=0
    private var renderAt=0
    private var updateAt=0
    private var allowWake=false
    private var sense=false
    private var weatherTicket=0
    private var trace=-1
    private var beganTrace=0
    private var traceMs=0
    private var ignoreTouch=false
    private var waitingPermission:(()->Unit)?=null
    private var granted=false
    private var request:SimVoice?=null
    private var account:HubAccount03?=null
    private var session:String?=null
    private var mask=0
    private var memory=false
    private var route=Route.QUESTION
    private var utterance:ShortArray?=null
    private var continueAfter=false
    private var follow=false
    private var retryAt=0
    private var pending=false
    private var turns=0
    private var skipMicUntil=0
    private val idle get()=mode==S.READY || mode==S.REST
    private val muted get()=state[3]!=0
    private fun now()=SystemClock.uptimeMillis().toInt()
    private fun epoch()=(System.currentTimeMillis()/1000).toInt()
    private fun read() {
        val warmth=state[21]
        val birthday=state[22]
        S.status(state)
        if(active && (warmth!=state[21] || birthday!=state[22])) {
            preferences.edit().putInt("simWarmth",state[21]).putInt("simBirthday",state[22]).apply()
        }
    }
    private fun input(command:Int,a:Int=0,b:Int=0,c:Int=0,t:Int=now()):Int {
        val event=S.input(command,a,b,c,t)
        read()
        return event
    }
    private fun enter(next:Int) {
        mode=next
        since=now()
        touched=since
        renderAt=since
        updateAt=since
    }
    private fun say(text:String) { message.text=text; updateAt=now() }
    private fun top() { scroll.smoothScrollTo(0,0) }
    private fun hub() {
        stopTurn()
        startActivity(Intent(this,MainActivity::class.java).putExtra("hub03",true)
            .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP))
    }
    private fun stopTurn() {
        weatherTicket++
        request?.cancel()
        request=null
        audio.stop()
        utterance?.fill(0)
        utterance=null
        session=null
        mask=0
        memory=false
        follow=false
        turns=0
        if(mode==S.LEARNING) restore()
        input(S.RESET_AUDIO)
        skipMicUntil=now()+420
        enter(if(usb || mode!=S.REST) S.READY else S.REST)
    }
    private fun finishTurn(text:String) {
        stopTurn()
        say(text)
    }
    private fun reset() {
        stopTurn()
        input(S.HOME)
        enter(S.READY)
        top()
    }
    private fun feedFrame(frame:ShortArray) {
        if(!active || muted || dialog!=null || (mode==S.READY && state[15]!=0)) return
        val event=S.sample(frame,mode,now())
        read()
        when(event) {
            50 -> begin(Route.QUESTION,passive=true)
            51 -> say((if(state[20]!=0) "Tono de voz distinto" else "Sin coincidencia") + " · " + state[5] + " %")
            52 -> S.take()?.let { pcm ->
                audio.stop()
                if(account==null) play(pcm,false) else submit(pcm)
            }
            53,55 -> {
                audio.stop()
                val count=state[8]+1
                say(if(event==55) "Prueba de nuevo en silencio · toma $count de 3" else "Repite la misma frase · toma $count de 3")
                enter(S.LEARNING)
                retryAt=since+650
            }
            54 -> {
                val encoded=S.exportProfile()
                val ok=encoded!=null && runCatching {
                    val out=bank.startWrite()
                    try { out.write(encoded); bank.finishWrite(out) }
                    catch(e:Exception) { bank.failWrite(out); throw e }
                }.isSuccess
                encoded?.fill(0)
                if(ok) { enter(S.READY); allowWake=usb }
                finishTurn(if(ok) "Tres tomas guardadas · di tu frase en modo USB" else "No se pudo guardar. Se mantiene la frase anterior.")
            }
            56 -> finishTurn("Pregunta demasiado corta. Vuelve a tocar la pantalla.")
        }
    }
    private fun listen() {
        if(audio.recording || !active || muted || dialog!=null) return
        if(checkSelfPermission(Manifest.permission.RECORD_AUDIO)!=PackageManager.PERMISSION_GRANTED) {
            allowWake=false
            finishTurn("Falta permiso para el micrófono")
            return
        }
        audio.listen(::feedFrame) {
            allowWake=false
            finishTurn("Micrófono interrumpido. Comprueba el permiso y vuelve a probar.")
        }
    }

    private fun begin(which:Route, passive:Boolean=false, personal:Int=0, remember:Boolean=false) {
        if(!active || muted || dialog!=null) return
        if(which!=Route.QUESTION && account==null) {
            say("Activa la IA con tu servidor de Empremta")
            return
        }
        if(which!=Route.SUMMARY && checkSelfPermission(Manifest.permission.RECORD_AUDIO)!=PackageManager.PERMISSION_GRANTED) {
            if(!passive) permit { begin(which,false,personal,remember) }
            return
        }
        reset()
        route=which
        mask=if(passive) 0 else personal
        memory=remember && mask>0
        if(which==Route.SUMMARY) {
            submit(ShortArray(0))
            return
        }
        if(account!=null && usb && profile.conversation && mask==0 && which==Route.QUESTION)
            session=UUID.randomUUID().toString().replace("-","")
        enter(S.LISTENING)
        retryAt=since
        if(passive) {
            audio.beep(state[1])
            retryAt+=160
        }
        say(when {
            which==Route.NOTE -> "Dicta tu nota · se quedará en el simulador"
            account==null -> "Te escucho · oirás tu voz en la prueba local"
            mask!=0 -> "Consulta privada · una sola pregunta"
            else -> "Te escucho · pregunta a Pelusa"
        })
    }

    private fun submit(samples:ShortArray) {
        val destination=account ?: run { samples.fill(0); return }
        val call=SimVoice()
        request=call
        val preset=profile.copy(personal=mask)
        val currentMask=mask
        val useMemory=memory
        val path=route
        val context=session
        val persona=preferences.getString("persona","pelusa").orEmpty()
        turns++
        enter(S.THINKING)
        say("Consultando · toca para cancelar")
        net.execute {
            val result=runCatching {
                call.request(destination,preset,persona,currentMask,useMemory,path,samples,context)
            }
            samples.fill(0)
            main.post {
                if(!active || request!==call) {
                    result.getOrNull()?.samples?.fill(0)
                    result.getOrNull()?.dictated?.fill(0)
                    return@post
                }
                request=null
                val reply=result.getOrElse {
                    val code=(it as? SimVoice.Refused)?.status
                    finishTurn(when(code) {
                        401 -> "Vincula de nuevo el servidor en Empremta"
                        403 -> "El servidor no permite esta voz o fuente de datos"
                        429 -> "Límite de consultas alcanzado. Prueba más tarde."
                        else -> "Sin respuesta válida del servidor" + (code?.let { n -> " · HTTP $n" } ?: "")
                    })
                    return@post
                }
                if(reply.dictated!=null) {
                    S.note(reply.dictated,now())
                    reply.dictated.fill(0)
                    finishTurn("Nota visible en el simulador")
                } else {
                    if(reply.pending) { pending=true; allowWake=false }
                    play(checkNotNull(reply.samples),!reply.pending && !reply.end && session!=null && turns<8)
                }
            }
        }
    }

    private fun play(pcm:ShortArray,again:Boolean) {
        utterance=pcm
        continueAfter=again
        if(!audio.play(pcm,state[1]) { finishTurn("Reproducción interrumpida") }) {
            finishTurn("No se pudo abrir la salida de audio")
            return
        }
        enter(S.SPEAKING)
        say(when {
            pending -> "Acción pendiente · revisa la solicitud en Empremta"
            account==null -> "Eco local · boca sincronizada con tu voz"
            else -> "Pelusa habla · toca para terminar"
        })
    }
    private fun played() {
        audio.stop()
        utterance?.fill(0)
        utterance=null
        if(continueAfter && usb && !muted && account!=null) {
            follow=true
            enter(S.LISTENING)
            retryAt=since+350
            say("Puedes seguir hablando · 15 s para continuar")
        } else finishTurn(if(pending) "Falta tu confirmación en Empremta" else "Listo · toca para otra pregunta")
    }

    private fun permit(block:()->Unit) {
        if(checkSelfPermission(Manifest.permission.RECORD_AUDIO)==PackageManager.PERMISSION_GRANTED) block()
        else {
            waitingPermission=block
            requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO),303)
        }
    }
    override fun onRequestPermissionsResult(code:Int,permissions:Array<out String>,results:IntArray) {
        super.onRequestPermissionsResult(code,permissions,results)
        if(code!=303) return
        granted=results.firstOrNull()==PackageManager.PERMISSION_GRANTED
        if(!granted) {
            waitingPermission=null
            say("Activa el permiso del micrófono en Ajustes para probar la voz")
        } else if(active) resumePermission()
    }
    private fun resumePermission() {
        val next=waitingPermission
        if(granted && next!=null) { waitingPermission=null; granted=false; next() }
    }
    private fun restore() {
        val bytes=runCatching { bank.readFully() }.getOrNull()
        val ok=S.profile(bytes)
        bytes?.fill(0)
        read()
        if(!ok) say("Vuelve a entrenar tu frase")
    }
    private fun train() {
        if(muted) { say("Activa el micro antes de entrenar"); return }
        val byPitch=CheckBox(this).apply {
            text="Preferir mi tono de voz · experimental"
            isChecked=state[19]!=0
        }
        show(AlertDialog.Builder(this).setTitle("Entrena tu frase")
            .setMessage("Di «Hola Còdol» tres veces, dejando silencio entre tomas. Las huellas acústicas se guardan en este móvil y sustituyen a las anteriores al completar la prueba. No identifican a una persona.")
            .setView(byPitch).setNegativeButton("Cancelar",null)
            .setPositiveButton("Empezar") { _,_ -> afterDialog {
                permit {
                    reset()
                    S.profile(null)
                    input(S.PITCH,if(byPitch.isChecked) 1 else 0)
                    enter(S.LEARNING)
                    retryAt=since+300
                    say("Di tu frase · toma 1 de 3")
                }
            } })
    }
    private fun erase() {
        ask("¿Borrar la frase local?","Volverás al detector general de la placa.","Borrar") {
            bank.delete()
            restore()
            say(if(state[8]==0) "Detector general activo" else "No se pudo borrar la frase")
        }
    }
    private fun toggleOnline() {
        stopTurn()
        if(account!=null) {
            account=null
            input(S.ONLINE)
            say("Prueba local · tu voz se reproduce sin enviarla")
            return
        }
        online.isEnabled=false
        net.execute {
            val paired=HubStore03.read(applicationContext)
            main.post {
                online.isEnabled=true
                if(!active || dialog!=null) return@post
                if(paired==null) {
                    ask("Vincula tu servidor","Escanea primero el QR de Empremta en Mi Còdol. El modo local sigue disponible.","Abrir Empremta",::hub)
                } else ask("¿Activar la IA en esta sesión?",
                    "Desde ahora las preguntas tras tocar, activar por voz o continuar una conversación se envían a "+paired.base+
                    " y a su proveedor de IA. Puede generar costes. La activación se detecta en el móvil. Las acciones pendientes se revisan en Empremta.",
                    "Activar IA") {
                    permit {
                        account=paired
                        input(S.ONLINE,1)
                        top()
                        say("IA activa · toca y pregunta a Pelusa")
                    }
                }
            }
        }
    }

    private fun privateTurn(summary:Boolean) {
        if(account==null) { say("Primero activa la IA de Empremta"); top(); return }
        if(muted) { say("Activa el micro para continuar"); top(); return }
        val choices=mutableListOf("Calendario","Correo")
        if(!summary) choices.add("Recuerdos de Empremta")
        val enabled=BooleanArray(choices.size)
        val picker=AlertDialog.Builder(this)
            .setTitle("Autorizar solo esta consulta")
            .setMultiChoiceItems(choices.toTypedArray(),enabled) { _,which,on -> enabled[which]=on }
            .setNegativeButton("Cancelar",null)
            .setPositiveButton(if(summary) "Escuchar resumen" else "Preguntar") { _,_ ->
                val selected=HubProtocol03.personal(enabled[0],enabled[1])
                if(selected==0) {
                    top()
                    say("Selecciona calendario o correo para la consulta privada")
                } else afterDialog { begin(if(summary) Route.SUMMARY else Route.QUESTION,
                    personal=selected,remember=!summary && enabled[2]) }
            }
        show(picker)
    }
    private fun afterDialog(block:()->Unit) {
        dialog?.dismiss()
        dialog=null
        if(active) block()
    }
    private fun show(builder:AlertDialog.Builder) {
        if(!active || dialog!=null) return
        stopTurn()
        val open=builder.create()
        dialog=open
        open.setOnDismissListener { if(dialog===open) { dialog=null; touched=now(); skipMicUntil=touched+350 } }
        open.show()
    }
    private fun ask(title:String,body:String,accept:String,block:()->Unit) {
        show(AlertDialog.Builder(this).setTitle(title).setMessage(body)
            .setNegativeButton("Cancelar",null).setPositiveButton(accept) { _,_ -> afterDialog(block) })
    }
    private fun select(title:String,items:List<String>,block:(Int)->Unit) {
        show(AlertDialog.Builder(this).setTitle(title).setItems(items.toTypedArray()) { _,i ->
            afterDialog { block(i) }
        })
    }

    private fun powerMode() {
        stopTurn()
        usb=!usb
        input(S.POWER,if(usb) 1 else 0,battery)
        input(S.ONLINE,if(account!=null) 1 else 0)
        enter(if(usb) S.READY else S.REST)
        say(if(usb) "USB · Pelusa visible" else "Batería · toca la pantalla para escuchar")
        top()
    }
    private fun localSky() {
        if(!usb || state[11]!=0) { top(); say("Activa USB y pon el móvil boca arriba"); return }
        val city=EditText(this).apply {
            setSingleLine()
            hint="Barcelona, ES"
            setText(getSharedPreferences("MainActivity",MODE_PRIVATE).getString("city","Barcelona, ES"))
        }
        show(AlertDialog.Builder(this).setTitle("Tiempo actual")
            .setMessage("Se enviará la ciudad a Open-Meteo. No se usa el GPS.")
            .setView(city).setNegativeButton("Cancelar",null)
            .setPositiveButton("Consultar") { _,_ -> afterDialog {
                reset()
                val ticket=weatherTicket
                val name=city.text.toString().trim()
                say("Consultando el tiempo en $name")
                net.execute {
                    val result=runCatching { Weather.fetch(name) }
                    main.post {
                        if(ticket!=weatherTicket || !active || !idle || !usb || dialog!=null) return@post
                        val conditions=result.getOrNull()
                        val shown=conditions!=null && runCatching {
                            S.delivery(Wire.sky(conditions,true),now())
                        }.getOrDefault(false)
                        if(shown) {
                            enter(S.READY)
                            say(conditions.place+" · "+conditions.temp+" °C · "+conditions.description+" · Open-Meteo")
                        } else say("No se pudo mostrar el tiempo. Revisa la ciudad y la conexión.")
                    }
                }
            } })
    }

    private fun testNotice() {
        reset()
        val data=Wire.notice("DEMO","LAVADORA","El ciclo ha acabado. Ya puedes sacar la ropa.")
            .fold(ByteArray(0)) { all,packet -> all+packet }
        val ok=S.delivery(data,now())
        say(if(ok) "Aviso simulado · toca para abrir la bandeja" else "Activa USB y pon el móvil boca arriba")
    }

    private fun trigger() {
        if(!usb) { say("En batería se activa con un toque"); return }
        if(muted) { say("Activa el micro para escuchar"); return }
        if(allowWake) {
            allowWake=false
            finishTurn("Activación por voz desactivada")
        } else permit {
            reset()
            allowWake=true
            say(if(state[8]==3) "Di tu frase y espera el tono" else "Di «Hola Còdol» y espera el tono")
        }
    }
    private fun handle(event:Int) {
        if(event==0 || !active) return
        if(event!=44 && (dialog!=null || state[11]!=0)) return
        when(event) {
            1 -> if(idle) {
                if(muted) say("Micrófono apagado") else begin(Route.QUESTION)
            }
            2 -> say("Pelusa ha notado tu caricia")
            3 -> say("Tiempo de muestra · toca para cambiar de escena")
            4,8 -> say("Ajustes aplicados en el simulador")
            5 -> {
                if(muted) allowWake=false
                finishTurn(if(muted) "Micrófono apagado" else "Micrófono disponible")
            }
            6,7 -> say("Conexión física · usa la placa para probarla")
            9 -> { enter(S.READY); audio.beep(state[1]); say("Aviso de Còdol") }
            10 -> privateTurn(true)
            in 11..14,16,18 -> say("Acción de la placa física · no se envía en el simulador")
            15 -> train()
            17 -> begin(Route.NOTE)
            40 -> erase()
            41 -> { enter(S.READY); say("Inicio") }
            42 -> { stopTurn(); enter(S.REST); say("Suspendido · toca para despertar") }
            43 -> say(Choices.poses.getOrNull(state[4]-1).orEmpty())
            44 -> {
                dialog?.dismiss()
                finishTurn("Boca abajo · micrófono apagado")
                if(!usb) enter(S.REST)
            }
            45 -> if(idle) { enter(S.READY); say("Al levantar · pantalla activa") }
            46 -> if(idle && !usb) enter(S.REST)
            58 -> if(idle) say("Pelusa ha notado la sacudida")
            59 -> if(idle) say("Boca arriba")
        }
    }
    private fun contact(action:Int,x:Int,y:Int) {
        if(!active || dialog!=null) return
        touched=now()
        if(action==MotionEvent.ACTION_DOWN) {
            weatherTicket++
            ignoreTouch=!idle
            if(ignoreTouch) { finishTurn("Turno cancelado"); return }
            if(mode==S.REST) enter(S.READY)
        }
        if(ignoreTouch) return
        if(action==MotionEvent.ACTION_CANCEL) { input(S.RESET_AUDIO); return }
        if(action==MotionEvent.ACTION_UP) handle(input(S.TOUCH,1,x,y))
        handle(input(S.TOUCH,if(action==MotionEvent.ACTION_UP) 0 else 1,x,y))
    }
    private fun key(down:Boolean,pwr:Boolean) {
        if(!active || dialog!=null) return
        if(!idle) { finishTurn("Turno cancelado"); return }
        if(down && mode==S.REST) enter(S.READY)
        touched=now()
        handle(input(S.BUTTON,if(down && pwr) 1 else 0,if(down && !pwr) 1 else 0))
    }
    private fun useMotion(enable:Boolean) {
        sensors.unregisterListener(this)
        input(S.RESET_MOTION)
        trace=-1
        val sensor=sensors.getDefaultSensor(Sensor.TYPE_ACCELEROMETER)
        sense=enable && sensor!=null && sensors.registerListener(this,sensor,10000)
        if(enable) say(if(sense) "Inclina el móvil para mover a Pelusa" else "Acelerómetro no disponible")
        updateAt=now()
    }
    override fun onSensorChanged(e:SensorEvent) {
        if(!active || !sense) return
        fun mg(i:Int)=(e.values[i]*1000/SensorManager.GRAVITY_EARTH).toInt()
        handle(input(S.MOTION,mg(0),-mg(1),mg(2),(e.timestamp/1000000).toInt()))
    }
    override fun onAccuracyChanged(sensor:Sensor?,accuracy:Int)=Unit
    private fun simulate() {
        val actions=listOf("Levantar","Inclinar a la izquierda","Inclinar a la derecha","Sacudir",
            "Boca abajo","Dejar en la mesa","Doble golpe","Boca arriba")
        select("Simular movimiento",actions) { i ->
            useMotion(false)
            input(S.HOME)
            input(S.START_TRACE,i)
            beganTrace=now()
            traceMs=0
            trace=i
            if(i!=0 && i!=5) enter(S.READY)
            say(actions[i])
            top()
        }
    }

    private fun refresh() {
        fun TextView.label(s:String) { if(text.toString()!=s) text=s }
        val microphone=when {
            muted -> "Silencio"
            !audio.recording -> "Micro en pausa"
            mode==S.READY -> "Escucha local"
            else -> "Grabando"
        }
        indicator.label((if(usb) "USB" else "Batería $battery %")+"   ·   "+microphone+"   ·   "+if(account==null) "Eco" else "IA")
        power.label(if(usb) "A batería" else "A USB")
        speak.label(if(!idle) "Parar" else if(muted) "Silencio" else "Hablar")
        wake.label(if(allowWake && usb) "Parar escucha" else "Hola Còdol")
        wake.isEnabled=usb && !muted
        online.label(if(account==null) "Activar IA" else "Quitar IA")
        flip.label(if(muted) "Activar micro" else "Silenciar")
        motion.label(if(sense) "Parar sensor" else "Usar sensor")
        review.visibility=if(pending) View.VISIBLE else View.GONE
        val voice=when {
            state[8]!=3 -> "Detector general"
            state[19]==2 -> "Frase y tono"
            state[19]==1 -> "Frase · repite para captar el tono"
            else -> "Tu frase"
        }
        statistics.label("$voice  ·  "+state[6]+" de "+(state[6]+state[7])+" activaciones  ·  "+state[5]+" %\n"+
            "Ajuste "+state[14]+"  ·  nivel "+state[9]+"  ·  "+(if(mode==S.REST) 0 else state[12]/10)+" fps del simulador")
    }
    private val loop=object:Runnable {
        override fun run() {
            if(!active) return
            val t=now()
            if(dialog==null) {
                while(trace>=0 && traceMs<=t-beganTrace) {
                    handle(input(S.TRACE,trace,traceMs,0,beganTrace+traceMs))
                    traceMs+=10
                    if(traceMs>1800) trace=-1
                }
                handle(input(S.TICK,epoch(),when(mode) { S.READY -> 1; S.REST -> 2; else -> 0 }))
                val elapsed=t-since
                when(mode) {
                    S.READY -> {
                        if(!usb && t-touched>9000 && state[15]==0) enter(S.REST)
                        val arm=allowWake && usb && !muted && state[0]==0 && state[4]==0 &&
                            state[13]==0 && state[15]==0 && t-skipMicUntil>=0
                        if(arm && !audio.recording) listen()
                        if(!arm && audio.recording) { audio.stop(); input(S.CLEAR_PCM) }
                    }
                    S.LISTENING,S.LEARNING -> {
                        if(elapsed>if(follow) (if(state[10]!=0) 23000 else 15000) else 11000)
                            finishTurn(if(follow) "Fin de la conversación" else "No he oído la frase completa")
                        else if(t-retryAt>=0) listen()
                    }
                    S.SPEAKING -> {
                        val count=utterance?.size ?: 0
                        if(audio.position>=count) played()
                        else if(elapsed>count/16+2000) finishTurn("Reproducción detenida")
                    }
                    S.THINKING -> if(elapsed>50000) finishTurn("El servidor tarda demasiado")
                }
                if(t-renderAt>=0) {
                    screen.frame(t,mode,(t-since).coerceAtLeast(0),utterance,audio.position,audio.recording,state[2])
                    renderAt=t+when {
                        mode==S.REST -> 3600000
                        state[11]!=0 -> 250
                        else -> 33
                    }
                }
            }
            if(t-updateAt>=0) { refresh(); updateAt=t+220 }
            main.postDelayed(this,when {
                dialog!=null -> 120L
                trace>=0 -> 10L
                mode==S.REST -> 180L
                else -> (renderAt-now()).coerceIn(2,34).toLong()
            })
        }
    }

    private val mint=0xff83e5cd.toInt()
    private val paper=0xfff5f8ff.toInt()
    private val secondary=0xffb5c7d7.toInt()
    private val background=0xff101622.toInt()
    private val surface=0xff1a2636.toInt()
    private fun dp(value:Int)=(value*resources.displayMetrics.density+.5f).toInt()
    private fun line(value:String,size:Int=14,color:Int=secondary,strong:Boolean=false)=TextView(this).apply {
        text=value; textSize=size.toFloat(); setTextColor(color)
        if(strong) setTypeface(typeface,Typeface.BOLD)
        gravity=Gravity.CENTER
        setPadding(dp(4),dp(6),dp(4),dp(6))
    }
    private fun pill(text:String,primary:Boolean=false,doIt:()->Unit)=Button(this).apply {
        this.text=text
        textSize=14f
        isAllCaps=false
        setTextColor(if(primary) this@SimulatorActivity.background else paper)
        val shape=GradientDrawable().apply {
            cornerRadius=dp(16).toFloat()
            setColor(if(primary) mint else 0xff2b3a4c.toInt())
        }
        background=android.graphics.drawable.RippleDrawable(
            android.content.res.ColorStateList.valueOf(0x33ffffff),shape,null)
        minHeight=dp(48); minWidth=0
        setPadding(dp(4),dp(5),dp(4),dp(5))
        setOnClickListener { doIt() }
    }
    private fun row(vararg views:View)=LinearLayout(this).apply {
        gravity=Gravity.CENTER
        for(view in views) addView(view,LinearLayout.LayoutParams(0,-2,1f).apply {
            setMargins(dp(3),dp(3),dp(3),dp(3))
        })
    }
    @SuppressLint("ClickableViewAccessibility")
    private fun physical(pwr:Boolean)=pill(if(pwr) "PWR" else "BOOT") {
        key(true,pwr)
        main.postDelayed({ key(false,pwr) },80L)
    }.apply {
        setOnTouchListener { view,event ->
            when(event.actionMasked) {
                MotionEvent.ACTION_DOWN -> { view.isPressed=true; view.parent.requestDisallowInterceptTouchEvent(true); key(true,pwr) }
                MotionEvent.ACTION_UP -> { view.isPressed=false; key(false,pwr) }
                MotionEvent.ACTION_CANCEL -> { view.isPressed=false; if(active) input(S.RESET_AUDIO) }
            }
            true
        }
    }
    private fun section(title:String,content:LinearLayout.()->Unit)=LinearLayout(this).apply {
        orientation=LinearLayout.VERTICAL
        background=GradientDrawable().apply { setColor(surface); cornerRadius=dp(22).toFloat() }
        setPadding(dp(10),dp(8),dp(10),dp(10))
        layoutParams=LinearLayout.LayoutParams(-1,-2).apply { topMargin=dp(12) }
        addView(line(title,17,paper,true))
        content()
    }

    @Suppress("DEPRECATION")
    private fun createUi() {
        val body=LinearLayout(this).apply {
            orientation=LinearLayout.VERTICAL
            gravity=Gravity.CENTER_HORIZONTAL
            setPadding(dp(16),dp(8),dp(16),dp(24))
        }
        scroll=ScrollView(this).apply {
            addView(body,FrameLayout.LayoutParams(-1,-2))
            setOnApplyWindowInsetsListener { _,bars ->
                if(Build.VERSION.SDK_INT>=30) {
                    val safe=bars.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout())
                    setPadding(safe.left,safe.top,safe.right,safe.bottom)
                } else setPadding(0,bars.systemWindowInsetTop,0,bars.systemWindowInsetBottom)
                bars
            }
        }
        indicator=line("",14,mint,true)
        message=line("Toca para hablar · desliza hacia arriba para abrir el menú",15,paper)
        message.minLines=2
        screen=SimPanel(this,::contact)
        power=pill("") { powerMode() }
        speak=pill("Hablar",true) { if(!idle) finishTurn("Turno cancelado") else begin(Route.QUESTION) }
        wake=pill("") { trigger() }
        online=pill("") { toggleOnline() }
        flip=pill("") {
            if(state[11]!=0) say("Pon el dispositivo boca arriba") else handle(input(S.MUTE))
        }
        review=pill("Revisar acción en Empremta",true,::hub).apply { visibility=View.GONE }
        statistics=line("")
        motion=pill("") { useMotion(!sense) }
        fun feedback(hit:Boolean) {
            val good=input(S.FEEDBACK,if(hit) 1 else 0)==1
            if(!hit && !idle) stopTurn()
            say(if(good) "Sensibilidad ajustada para esta sesión" else "Solo puedes corregir un error reciente con puntuación suficiente")
            top()
        }
        with(body) {
            addView(LinearLayout(this@SimulatorActivity).apply {
                gravity=Gravity.CENTER_VERTICAL
                addView(line("Còdol OS 0.3",21,paper,true),LinearLayout.LayoutParams(0,-2,1f))
                addView(pill("Cerrar") { finish() },LinearLayout.LayoutParams(dp(82),-2))
            })
            addView(indicator)
            addView(screen)
            addView(message)
            addView(review)
            addView(row(physical(true),power,physical(false)))
            addView(row(speak,wake,online))
            addView(row(pill("Probar aviso de lavadora",false,::testNotice),pill("Tiempo actual",false,::localSky)))
            addView(section("Conversación") {
                addView(line("Activa «Hola Còdol» por USB y espera el tono antes de preguntar. En batería, toca para despertar y hablar. Sin IA se reproduce tu voz en local."))
                addView(row(flip,pill("Empremta",false,::hub)))
                addView(row(pill("Consulta privada") { privateTurn(false) },pill("Resumen") { privateTurn(true) }))
                addView(line("Prueba «Enciende la luz del salón», «¿Ha acabado la lavadora?» o «Recuérdame la lavadora en diez minutos». Para «¿Qué tengo hoy en la agenda?» o «Lee mi último correo», usa Consulta privada."))
            })
            addView(section("Tu frase de activación") {
                addView(statistics)
                addView(row(pill("Sí era mi frase") { feedback(true) },pill("Falso aviso") { feedback(false) }))
                addView(row(pill("Entrenar",false,::train),pill("Borrar frase",false,::erase)))
                addView(line("Corrige el último intento en 15 s. El ajuste dura hasta salir. Las tres tomas se guardan como rasgos acústicos locales."))
            })
            addView(section("Probar el dispositivo") {
                addView(row(pill("30 animaciones") {
                    select("Pelusa",Choices.poses) { i -> reset(); input(S.POSE,i+1); say(Choices.poses[i]) }
                },pill("Clima de prueba") { reset(); handle(input(S.WEATHER)) }))
                addView(row(motion,pill("Simular gesto",false,::simulate)))
                addView(row(pill("Diagnóstico") { reset(); input(S.DIAG) },pill("Inicio") { reset(); say("Inicio") }))
                addView(pill("Nivel de batería virtual") {
                    val levels=listOf(100,85,50,20,10,5)
                    select("Batería simulada",levels.map { "$it %" }) { i ->
                        battery=levels[i]
                        input(S.POWER,if(usb) 1 else 0,battery)
                        top()
                        say("Batería simulada · $battery %")
                    }
                })
                addView(line("Desliza arriba para el menú, abajo para los controles y a la izquierda para el tiempo. Acaricia a Pelusa o mantén pulsado para entrenarla."))
                addView(line("PWR vuelve a inicio. Dos pulsaciones silencian el micro. BOOT escucha, dos pulsaciones piden el resumen y una pulsación de 1,2 s abre la galería."))
                addView(line("Simulador 1.75C · 466 × 466. El clima de prueba usa escenas de muestra. La velocidad y el consumo dependen del teléfono."))
            })
        }
        refresh()
        setContentView(scroll)
    }

    override fun onCreate(savedInstanceState:Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        createUi()
    }
    override fun onResume() {
        super.onResume()
        profile=runCatching {
            Preset.decode(getSharedPreferences("os02",MODE_PRIVATE).getString("draft","").orEmpty(),false).profile
        }.getOrDefault(Profile())
        val zone=ZonedDateTime.now().offset.totalSeconds/900
        val ready=runCatching {
            S.init(OsWire.settings(profile),zone,now(),epoch(),
                preferences.getInt("kind",0),preferences.getInt("fur",0),preferences.getInt("accent",0))
        }.getOrDefault(false)
        if(!ready) {
            Toast.makeText(this,"Falta el motor compatible del simulador",Toast.LENGTH_LONG).show()
            finish()
            return
        }
        input(S.LIFE_STATE,preferences.getInt("simWarmth",0),preferences.getInt("simBirthday",0))
        active=true
        input(S.POWER,if(usb) 1 else 0,battery)
        restore()
        enter(if(usb) S.READY else S.REST)
        skipMicUntil=now()
        resumePermission()
        main.post(loop)
    }
    override fun onPause() {
        if(active) {
            active=false
            dialog?.dismiss()
            dialog=null
            main.removeCallbacks(loop)
            useMotion(false)
            stopTurn()
            allowWake=false
            account=null
            input(S.DISPOSE)
            say("Pausa · vuelve a activar la IA y la escucha si quieres usarlas")
        }
        super.onPause()
    }
    override fun onDestroy() {
        audio.close()
        net.shutdownNow()
        super.onDestroy()
    }
}
