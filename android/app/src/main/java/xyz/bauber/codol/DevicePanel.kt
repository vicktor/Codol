package xyz.bauber.codol

import android.Manifest
import android.app.AlertDialog
import android.app.DatePickerDialog
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.text.InputFilter
import android.text.InputType
import android.view.View
import android.view.WindowManager
import android.widget.*
import java.io.ByteArrayOutputStream
import java.time.ZoneId
import java.util.Locale

/** Draft preferences are edited locally. The verified board requests a physical press to apply them. */
internal class DevicePanel(private val app: MainActivity) {
    private val saved = app.getSharedPreferences("os02",Context.MODE_PRIVATE)
    private var preset = runCatching { Preset.decode(saved.getString("draft","").orEmpty(),false) }
        .getOrDefault(Preset(Profile(),emptyList()))
    private var profile = preset.profile
    private val poses = preset.poses.toMutableList()
    private lateinit var fields: LinearLayout
    private lateinit var summary: TextView
    private lateinit var metrics: TextView
    private lateinit var coaching: TextView
    private lateinit var sequence: TextView
    private lateinit var media: CheckBox
    private lateinit var suggestions: CheckBox
    private var editing = false
    private var network: AlertDialog? = null
    private var firstSample: Metrics? = null
    private var seriesStarted = false
    private var lastEvent: Metrics? = null
    private var readPending = false

    private fun send(key: Int, value: Int = 0) = app.sendOs(listOf(OsWire.action(key,value)))

    private fun ask(title: String, hint: String, label: String = "Continuar", accept: () -> Unit) {
        val session = app.session
        AlertDialog.Builder(app).setTitle(title).setMessage(hint).setNegativeButton("Cancelar",null)
            .setPositiveButton(label) { _,_ ->
                if (session==app.session && app.resumed) accept()
                else app.say("La sesión ha cambiado. Revisa la placa.")
            }.show()
    }

    private fun choose(title: String, names: List<String>, current: Int = -1, onSelected: (Int) -> Unit) {
        AlertDialog.Builder(app).setTitle(title)
            .setSingleChoiceItems(names.toTypedArray(),current) { dialog,index ->
                dialog.dismiss()
                onSelected(index)
            }.setNegativeButton("Cancelar",null).show()
    }

    fun home(root: LinearLayout) = with(app) {
        with(root.card()) {
            label("Estado de la placa", 20, paper, true, 0)
            summary = label("Conecta la placa para ver la batería y el modo de escritorio.",16,mint)
            action("Sincronizar fecha y hora") {
                timeFrame()?.let { frame ->
                    if (sendOs(listOf(frame))) say("Se ha enviado la hora de ${ZoneId.systemDefault().id}.")
                }
            }
            media = option("Permitir controles de música y buscar móvil")
            label("Solo para este enlace. Còdol puede cambiar de pista o hacer sonar el tono hasta 8 s, también con el móvil bloqueado. Respeta el volumen actual.",13)
            media.setOnCheckedChangeListener { _, on ->
                if (!editing) {
                    if (!on) Desk.configure(app,media=false)
                    else if (Build.VERSION.SDK_INT>=33 && app.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)!=PackageManager.PERMISSION_GRANTED)
                        app.requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS),177)
                    else enableMedia()
                }
            }
        }
        with(root.card()) {
            label("Primer encendido",20,paper,true,0)
            label("1. Prueba la pantalla y los sensores desde Sistema.\n2. En Pelusa, elige el escritorio y la voz.\n3. Sincroniza el tiempo y prueba un aviso ficticio.")
            label("Alimentada por batería, la placa cierra el enlace. El asistente sigue disponible al tocar la pantalla.",14,peach)
        }
    }

    fun enableMedia() {
        if (!Desk.configure(app,media=true)) app.say("Activa las notificaciones de Mi Còdol para mantener los controles.")
        update()
    }

    fun pelusa(root: LinearLayout) = with(app) {
        with(root.card()) {
            label("Preferencias de Pelusa",22,paper,true,0)
            label("Edita un borrador local o lee primero el perfil de la placa para conservar sus opciones.")
            action("Leer ajustes de Còdol") {
                readPending = sendOs(listOf(OsWire.readSettings()))
            }
            fields = box()
            put(fields)
            renderProfile()
            action("Aplicar y confirmar en la placa",true) {
                val p = profile
                val access = listOfNotNull("calendario".takeIf { p.personal and 1 != 0 },
                    "correo".takeIf { p.personal and 2 != 0 }).joinToString(" y ").ifEmpty { "desactivado" }
                ask("Aplicar el perfil completo",
                    "Escritorio ${Choices.desks[p.desk]} · brillo ${p.brightness} % · volumen ${p.volume} %.\n" +
                    "${Choices.providers[p.provider]} · ${Choices.voices[p.provider][p.voice]} · ${Choices.tones[p.style]}.\n" +
                    "Empremta · $access.\n\nRevisa la pantalla de Còdol y pulsa BOOT para guardar. El envío sustituye el perfil anterior.",
                    "Enviar a la placa") {
                    if (sendOs(listOf(OsWire.settings(p)))) say("Pulsa BOOT para aplicar. Después puedes leer los ajustes.")
                }
            }
            action("Guardar borrador en Android") { remember() }
        }
        with(root.card()) {
            label("Gestos y animaciones",20,paper,true,0)
            action("Ver un gesto o una boca") {
                choose("Galería",Choices.poses) { send(10,it+1) }
            }
            sequence = label("",16,mint)
            showSequence()
            action("Añadir un gesto") {
                if (poses.size>=8) say("La secuencia admite ocho gestos.")
                else choose("Nuevo paso", Choices.poses.take(21)) {
                    poses.add(it+1)
                    showSequence()
                }
            }
            action("Quitar el último paso") {
                if (poses.isNotEmpty()) poses.removeAt(poses.lastIndex)
                showSequence()
            }
            action("Reproducir en Còdol", true) {
                if (poses.isEmpty()) say("Elige primero un gesto.")
                else sendOs(listOf(OsWire.sequence(poses)))
            }
            label("Usa Guardar borrador para conservar esta secuencia en Android.",13)
        }
    }

    private fun showSequence() {
        sequence.text = if (poses.isEmpty()) "Combina hasta ocho gestos de Pelusa."
            else poses.joinToString("  ·  ") { Choices.poses[it-1] }
    }

    private fun remember() {
        saved.edit().putString("draft",Preset(profile,poses.toList()).encode(false)).apply()
        app.say("Borrador guardado en este móvil.")
    }

    private fun renderProfile(): Unit = with(app) {
        fields.removeAllViews()
        with(fields) {
            fun slider(name: String, min: Int, current: Int, changed: (Int) -> Unit) {
                val label = label("$name   $current %",15,mint,true,15)
                val slider = SeekBar(context)
                slider.min = min
                slider.max = 100
                slider.progress = current
                slider.isSaveEnabled = false
                slider.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                    override fun onProgressChanged(view: SeekBar, value: Int, fromUser: Boolean) {
                        if (fromUser) {
                            changed(value)
                            label.text = "$name   $value %"
                        }
                    }
                    override fun onStartTrackingTouch(view: SeekBar) {}
                    override fun onStopTrackingTouch(view: SeekBar) {}
                })
                put(slider,6)
            }
            fun toggle(name: String, current: Boolean, changed: (Boolean) -> Unit) {
                option(name).apply {
                    isChecked = current
                    setOnCheckedChangeListener { _,yes -> changed(yes) }
                }
            }
            fun select(name: String, values: List<String>, index: Int, changed: (Int) -> Unit) {
                action("$name   ·   ${values[index]}") {
                    choose(name,values,index) {
                        changed(it)
                        renderProfile()
                    }
                }
            }
            slider("Brillo",5,profile.brightness) { profile = profile.copy(brightness=it) }
            slider("Volumen",0,profile.volume) { profile = profile.copy(volume=it) }
            select("Escritorio",Choices.desks,profile.desk) { profile=profile.copy(desk=it) }
            select("Esfera",Choices.faces,profile.face) { profile=profile.copy(face=it) }
            select("Segundo reloj",(-48..56).map(OsWire::zone),profile.quarters+48) {
                profile=profile.copy(quarters=it-48)
            }
            toggle("Despertar al levantar",profile.lift) { profile=profile.copy(lift=it) }
            toggle("Gestos de Pelusa",profile.gestures) { profile=profile.copy(gestures=it) }
            label("Conversación",18,paper,true,15)
            select("Proveedor",Choices.providers,profile.provider) {
                if (profile.provider!=it) profile=profile.copy(provider=it,voice=0)
            }
            if (profile.provider!=0) select("Voz",Choices.voices[profile.provider],profile.voice) {
                profile=profile.copy(voice=it)
            }
            select("Personalidad",Choices.tones,profile.style) { profile=profile.copy(style=it) }
            select("Activación",Choices.sensitivities,profile.sensitivity) { profile=profile.copy(sensitivity=it) }
            toggle("Conversación continua con USB",profile.conversation) { profile=profile.copy(conversation=it) }
            label("Mientras veas TE ESCUCHO puedes continuar sin repetir la frase. Hay 15 s para empezar y cada turno de voz se envía al proveedor configurado. Toca para terminar.",13)
            label("El servidor debe admitir el proveedor y la voz. Las claves de IA se quedan en el servidor.",13)
            label("Empremta",18,paper,true,15)
            label("Autoriza solo los datos que estés dispuesto a oír en voz alta. Requiere un servidor vinculado y confirmación física.",13,peach)
            for ((bit,name) in listOf(1 to "Calendario",2 to "Correo")) {
                toggle(name,profile.personal and bit != 0) {
                    profile=profile.copy(personal=if (it) profile.personal or bit else profile.personal and bit.inv())
                }
            }
            toggle("Sugerencias de Pelusa",profile.proactive) { profile=profile.copy(proactive=it) }
            val hours=(0..23).map { "%02d:00".format(Locale.ROOT,it) }
            select("Silencio desde",hours,profile.quietStart) { profile=profile.copy(quietStart=it) }
            select("Hasta",hours,profile.quietEnd) { profile=profile.copy(quietEnd=it) }
            label("Elige la misma hora para desactivar este intervalo.",13)
            val date=if (profile.month==0) "Sin fecha" else "%02d/%02d".format(Locale.ROOT,profile.day,profile.month)
            action("Cumpleaños   ·   $date") {
                DatePickerDialog(app,{ _,_,month,day ->
                    profile=profile.copy(month=month+1,day=day)
                    renderProfile()
                },2000,(profile.month-1).coerceAtLeast(0),profile.day.coerceAtLeast(1)).show()
            }
            if (profile.month!=0) action("Quitar cumpleaños") {
                profile=profile.copy(month=0,day=0)
                renderProfile()
            }
        }
    }

    fun received(p: Profile) {
        if (!readPending) return
        readPending = false
        ask("Ajustes de la placa","Escritorio ${Choices.desks[p.desk]}, brillo ${p.brightness} %, volumen ${p.volume} %. ¿Quieres reemplazar el borrador en pantalla?","Cargar") {
            profile = p
            renderProfile()
        }
    }

    fun system(root: LinearLayout) = with(app) {
        with(root.card()) {
            label("Diagnóstico",22,paper,true,0)
            metrics = label("",15,mint)
            action("Abrir pruebas en la placa") { send(7) }
            label("Solo se solicitan mediciones durante un enlace USB activo. Un cero puede significar que aún no hay muestras.",13)
        }
        with(root.card()) {
            label("Entrenar «Hola Còdol»",20,paper,true,0)
            label("Elige una frase y repítela tras cada tono. En un ensayo, di solo esa frase y deja pausas. Los descartes también cuentan otros sonidos.")
            action("Entrenar en la placa") {
                ask("Nuevo perfil","Sigue las instrucciones de Còdol. Completar las tomas reemplaza tu perfil personal.") { send(6) }
            }
            coaching = label("",15,mint)
            action("Iniciar recuento desde cero") {
                firstSample = Desk.metrics
                seriesStarted = firstSample!=null
                if (!seriesStarted) say("Conecta la placa y espera la primera lectura.")
                else onMetrics(firstSample!!)
            }
            action("Sí era mi frase") { correct(true) }
            action("Se activó por error") { correct(false) }
            label("Corrige solo el último intento durante los 15 s siguientes. La placa descarta la corrección si ya cambió la muestra.",13,peach)
        }
        with(root.card()) {
            label("Momentos de Pelusa",20,paper,true,0)
            suggestions = option("Permitir sugerencias en este enlace")
            suggestions.setOnCheckedChangeListener { _, yes -> if (!editing) Desk.events=yes && os2 }
            label("Requiere activar Sugerencias en Pelusa. Puede avisar de lluvia al actualizar, de una reunión que has consultado o de un correo permitido. Respeta el silencio de la placa.",13)
            action("Probar una sugerencia") {
                choose("Señal de prueba",listOf("Cerrar","Buenos días","Reunión","Correo","Cumpleaños","Paraguas")) {
                    sendOs(listOf(OsWire.event(it)))
                }
            }
        }
        with(root.card()) {
            label("Red y actualizaciones",20,paper,true,0)
            action("Configurar Wi-Fi en Còdol") { wifi() }
            action("Restaurar red del instalador") {
                ask("Restaurar red","Confirma con BOOT en Còdol para retirar la configuración Wi-Fi de Android.") { send(11) }
            }
            action("Activar mantenimiento en Còdol") {
                ask("Mantenimiento por USB","Se cerrará Bluetooth. Espera al PIN de mantenimiento y abre el panel en la misma red.") { send(8) }
            }
            action("Abrir codol.local · OTA firmada") {
                runCatching { startActivity(Intent(Intent.ACTION_VIEW,Uri.parse("http://codol.local/"))) }
                    .onFailure { say("Abre el panel en un navegador de la misma red.") }
            }
            label("Elige el archivo .codol firmado por el propietario y confirma en la placa. Usa una red local de confianza. También puedes abrir mantenimiento con BOOT durante 3 s.",13)
        }
        with(root.card()) {
            label("Copia del perfil",20,paper,true,0)
            label("Incluye el borrador de ajustes y la secuencia de gestos. Omite Wi-Fi, cumpleaños, permisos personales, avisos y notas. Al importar se desactivan las sugerencias.")
            action("Exportar JSON") { documentPicker(true) }
            action("Restaurar borrador desde JSON") { documentPicker(false) }
        }
    }

    fun onMetrics(data: Metrics) {
        val battery = data.battery?.let { "$it %" } ?: "sin lectura"
        val charge = if (data.flag(0)) " · cargando" else ""
        summary.text = "Batería $battery$charge\n${Choices.desks[data.desk]} · brillo ${data.brightness} % · volumen ${data.volume} %"
        metrics.text = listOf("Batería $battery$charge", "Sondeos en reposo  ${data.wakes}",
            "Pantalla  ${data.fps} fps", "Latencia de voz  ${data.latency} ms",
            "Micrófono  "+(if (data.flag(1)) "silenciado" else "${data.level} %"),
            if (data.flag(4)) "IA configurada" else "Eco local").joinToString("\n")
        val base = if (seriesStarted) firstSample else null
        val good = (data.accepted-(base?.accepted ?: 0)) and 65535
        val bad = (data.rejected-(base?.rejected ?: 0)) and 65535
        coaching.text = "Aceptadas $good  ·  Descartadas $bad\nÚltima puntuación ${data.score} %"
        lastEvent=data
    }

    private fun correct(missed: Boolean) {
        val sample = lastEvent ?: return app.say("Espera la primera lectura del detector.")
        app.sendOs(listOf(OsWire.feedback(missed,sample)))
    }

    fun update() = with(app) {
        editing=true
        media.isChecked=Desk.controls
        media.active(os2)
        suggestions.isChecked=Desk.events
        suggestions.active(os2)
        editing=false
        val sample = Desk.metrics
        if (sample!=null && os2) onMetrics(sample)
        else {
            summary.text = "Conecta la placa para ver el estado de Còdol OS 0.2."
            metrics.text = "Esperando datos de Còdol."
            coaching.text = "Esperando una muestra."
        }
    }

    private fun wifi() = with(app) {
        if (!os2) { say("Conecta Còdol OS 0.2 antes de configurar la red."); return@with }
        val controls=box().apply { setPadding(dp(20),dp(8),dp(20),dp(10)) }
        val name = input("Nombre exacto de la red").apply { setSingleLine() }
        val key = input("Contraseña").apply {
            setSingleLine()
            inputType=InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
            importantForAutofill=View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS
            filters=arrayOf(InputFilter.LengthFilter(63))
        }
        val epoch=session
        controls.put(name); controls.put(key,12)
        val popup=AlertDialog.Builder(app).setTitle("Red Wi-Fi de 2,4 GHz")
            .setMessage("Envío por el enlace Bluetooth verificado. La placa guarda la clave sin cifrar en la memoria flash. Confirma presencialmente con BOOT.")
            .setView(controls).setPositiveButton("Enviar",null).setNegativeButton("Cancelar",null).create()
        popup.window?.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        popup.setOnDismissListener { key.text.clear(); name.text.clear(); network=null }
        network=popup
        popup.show()
        popup.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener {
            if (epoch!=session) { popup.dismiss(); return@setOnClickListener }
            val bytes=runCatching { OsWire.wifi(name.text.toString(),key.text) }.getOrNull()
            if (bytes==null) say("Usa de 1 a 32 bytes de red y de 8 a 63 bytes de contraseña.")
            else try {
                if (sendOs(bytes)) { say("Confirma el cambio en Còdol."); popup.dismiss() }
            } finally { bytes.forEach { it.fill(0) } }
        }
    }

    private fun documentPicker(export: Boolean) {
        val picker = Intent(if (export) Intent.ACTION_CREATE_DOCUMENT else Intent.ACTION_OPEN_DOCUMENT)
            .setType("application/json").addCategory(Intent.CATEGORY_OPENABLE)
        if (export) picker.putExtra(Intent.EXTRA_TITLE,"Codol-OS-02.json")
        @Suppress("DEPRECATION")
        runCatching { app.startActivityForResult(picker,if (export) 180 else 181) }
            .onFailure { app.say("No se pudo abrir el selector de archivos.") }
    }

    fun document(code: Int, uri: Uri) = with(app) {
        if (uri.scheme != "content") return@with
        val export = Preset(profile,poses.toList()).encode(true)
        worker.execute {
            val result = runCatching {
                if (code==180) {
                    requireNotNull(contentResolver.openOutputStream(uri,"wt")).use { it.write(export.toByteArray()) }
                    null
                } else requireNotNull(contentResolver.openInputStream(uri)).use { input ->
                    val bytes = ByteArrayOutputStream()
                    val buffer = ByteArray(512)
                    while(true) {
                        val count = input.read(buffer)
                        if (count<0) break
                        require(count>0 && bytes.size()+count<=2048)
                        bytes.write(buffer,0,count)
                    }
                    Preset.decode(bytes.toString("UTF-8"),true)
                }
            }
            runOnUiThread {
                if (!isDestroyed && !isFinishing) result.onSuccess { next ->
                    if (next==null) say("Copia guardada.")
                    else ask("Restaurar borrador","La copia sustituirá el borrador en pantalla. Elige Aplicar para enviarlo a la placa.","Restaurar") {
                        profile=next.profile
                        poses.clear()
                        poses.addAll(next.poses)
                        renderProfile()
                        showSequence()
                        remember()
                    }
                }.onFailure { say("Archivo incompatible o no accesible.") }
            }
        }
    }

    fun disconnected() {
        stopped()
        lastEvent=null
        firstSample=null
        readPending=false
        seriesStarted=false
    }
    fun stopped() { network?.dismiss() }
}
